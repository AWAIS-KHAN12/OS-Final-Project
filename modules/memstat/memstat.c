// SPDX-License-Identifier: GPL-2.0
/*
 * memstat.c - Loadable kernel module exposing /proc/memstat_g7
 *
 * How it works:
 *   Creates /proc/memstat_g7 using proc_ops and seq_file. Reading shows global
 *   system RAM statistics (si_meminfo) and, if a PID has been written to the
 *   file, detailed per-process memory metrics (virtual size, RSS, map_count,
 *   min_flt, maj_flt) plus every VMA's address range and rwxp permissions using
 *   Linux 6.12's VMA_ITERATOR / for_each_vma() maple-tree API under
 *   mmap_read_lock(). A periodic delayed_work scanner (plus on-query checks)
 *   issues a rate-limited once-per-process KERN_WARNING if RSS exceeds
 *   threshold_mb (default 80 MB for Group 7, tunable via sysfs).
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/mmap_lock.h>
#include <linux/sched.h>
#include <linux/sched/mm.h>
#include <linux/sched/signal.h>
#include <linux/sched/task.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/sysinfo.h>
#include <linux/uaccess.h>
#include <linux/jiffies.h>

#define PROC_NAME		"memstat_g7"
#define GROUP_NUM		7
#define ROLL_NUM		232398
#define OS_NAME			"awaisos"
#define DEFAULT_THRESH_MB	80U
#define SCAN_INTERVAL_JIFFIES	(2 * HZ)
#define MAX_WARNED_SLOTS	64

static unsigned int threshold_mb = DEFAULT_THRESH_MB;
module_param(threshold_mb, uint, 0644);
MODULE_PARM_DESC(threshold_mb,
		 "Per-process RSS warning threshold in MB (default 80)");

static struct proc_dir_entry *memstat_entry;
static DEFINE_MUTEX(pid_sel_lock);
static pid_t selected_pid = -1;

struct warned_entry {
	pid_t pid;
	u64 start_time;
	unsigned int thresh_mb;
};

static DEFINE_SPINLOCK(warn_lock);
static struct warned_entry warned_cache[MAX_WARNED_SLOTS];
static unsigned int warned_cursor;

static struct delayed_work mem_scan_work;

static void maybe_warn_rss(pid_t pid, u64 start_time, const char *comm,
			   unsigned long rss_pages)
{
	unsigned int cur_thresh = READ_ONCE(threshold_mb);
	u64 rss_bytes = (u64)rss_pages << PAGE_SHIFT;
	u64 thresh_bytes = (u64)cur_thresh * 1024ULL * 1024ULL;
	unsigned long flags;
	bool already_warned = false;
	int i;

	if (cur_thresh == 0 || rss_bytes <= thresh_bytes)
		return;

	spin_lock_irqsave(&warn_lock, flags);
	for (i = 0; i < MAX_WARNED_SLOTS; i++) {
		if (warned_cache[i].pid == pid &&
		    warned_cache[i].start_time == start_time &&
		    warned_cache[i].thresh_mb == cur_thresh) {
			already_warned = true;
			break;
		}
	}
	if (!already_warned) {
		warned_cache[warned_cursor].pid = pid;
		warned_cache[warned_cursor].start_time = start_time;
		warned_cache[warned_cursor].thresh_mb = cur_thresh;
		warned_cursor = (warned_cursor + 1) % MAX_WARNED_SLOTS;
	}
	spin_unlock_irqrestore(&warn_lock, flags);

	if (!already_warned) {
		pr_warn("awaisos_memstat: WARNING PID %d (%s) RSS=%llu MB (%llu KB) exceeds threshold %u MB [G=%d, Roll=%d]\n",
			pid, comm,
			rss_bytes >> 20,
			rss_bytes >> 10,
			cur_thresh, GROUP_NUM, ROLL_NUM);
	}
}

static void mem_scan_handler(struct work_struct *work)
{
	struct task_struct *task;

	rcu_read_lock();
	for_each_process(task) {
		unsigned long rss_pages = 0;
		pid_t pid;
		u64 stime;
		char comm[TASK_COMM_LEN];

		task_lock(task);
		if (task->mm)
			rss_pages = get_mm_rss(task->mm);
		task_unlock(task);

		if (rss_pages == 0)
			continue;

		pid = task_tgid_vnr(task);
		stime = task->start_time;
		strscpy(comm, task->comm, sizeof(comm));
		maybe_warn_rss(pid, stime, comm, rss_pages);
	}
	rcu_read_unlock();

	schedule_delayed_work(&mem_scan_work, SCAN_INTERVAL_JIFFIES);
}

static int memstat_show(struct seq_file *m, void *v)
{
	struct sysinfo si;
	u64 total_bytes, free_bytes, avail_bytes;
	pid_t target_pid;
	struct pid *pid_struct;
	struct task_struct *task;
	struct mm_struct *mm;
	struct vm_area_struct *vma;
	unsigned long rss_pages, total_vm_pages;
	u64 rss_kb, vsize_kb;
	unsigned int cur_thresh = READ_ONCE(threshold_mb);

	si_meminfo(&si);
	total_bytes = (u64)si.totalram * si.mem_unit;
	free_bytes = (u64)si.freeram * si.mem_unit;
	avail_bytes = (u64)si_mem_available() * si.mem_unit;

	seq_printf(m, "=== %s Memory Monitor (G=%d, Roll=%d) ===\n",
		   OS_NAME, GROUP_NUM, ROLL_NUM);
	seq_printf(m, "Warning Threshold : %u MB\n", cur_thresh);
	seq_printf(m, "System Total RAM  : %llu MB (%llu KB)\n",
		   total_bytes >> 20, total_bytes >> 10);
	seq_printf(m, "System Free RAM   : %llu MB (%llu KB)\n",
		   free_bytes >> 20, free_bytes >> 10);
	seq_printf(m, "System Avail RAM  : %llu MB (%llu KB)\n",
		   avail_bytes >> 20, avail_bytes >> 10);

	mutex_lock(&pid_sel_lock);
	target_pid = selected_pid;
	mutex_unlock(&pid_sel_lock);

	if (target_pid <= 0) {
		seq_puts(m, "\nNo PID selected. Write a PID to /proc/memstat_g7 (e.g. echo $$ > /proc/memstat_g7).\n");
		return 0;
	}

	pid_struct = find_get_pid(target_pid);
	if (!pid_struct) {
		seq_printf(m, "\nSelected PID %d: process not found (nonexistent or exited).\n",
			   target_pid);
		return 0;
	}

	task = get_pid_task(pid_struct, PIDTYPE_PID);
	put_pid(pid_struct);
	if (!task) {
		seq_printf(m, "\nSelected PID %d: task not found.\n", target_pid);
		return 0;
	}

	seq_printf(m, "\n--- Process Memory Info: PID=%d (%s) ---\n",
		   target_pid, task->comm);
	seq_printf(m, "Minor Faults      : %lu\n", READ_ONCE(task->min_flt));
	seq_printf(m, "Major Faults      : %lu\n", READ_ONCE(task->maj_flt));

	mm = get_task_mm(task);
	if (!mm) {
		seq_puts(m, "Address Space     : None (kernel thread or exiting task)\n");
		put_task_struct(task);
		return 0;
	}

	mmap_read_lock(mm);
	total_vm_pages = mm->total_vm;
	rss_pages = get_mm_rss(mm);
	vsize_kb = ((u64)total_vm_pages << PAGE_SHIFT) >> 10;
	rss_kb = ((u64)rss_pages << PAGE_SHIFT) >> 10;

	seq_printf(m, "Virtual Size      : %llu KB (%llu MB, %lu pages)\n",
		   vsize_kb, vsize_kb >> 10, total_vm_pages);
	seq_printf(m, "Resident Set (RSS): %llu KB (%llu MB, %lu pages)\n",
		   rss_kb, rss_kb >> 10, rss_pages);
	seq_printf(m, "Memory Areas (VMA): %d\n", mm->map_count);

	maybe_warn_rss(target_pid, task->start_time, task->comm, rss_pages);

	seq_puts(m, "\n--- Virtual Memory Areas (VMA List via 6.12 VMA_ITERATOR) ---\n");
	seq_printf(m, "%-18s %-18s %-10s %-5s\n",
		   "Start", "End", "Size(KB)", "Perms");
	seq_puts(m, "-------------------------------------------------------\n");
	{
		VMA_ITERATOR(vmi, mm, 0);
		for_each_vma(vmi, vma) {
			unsigned long size_kb = (vma->vm_end - vma->vm_start) >> 10;
			char perms[5];

			perms[0] = (vma->vm_flags & VM_READ) ? 'r' : '-';
			perms[1] = (vma->vm_flags & VM_WRITE) ? 'w' : '-';
			perms[2] = (vma->vm_flags & VM_EXEC) ? 'x' : '-';
			perms[3] = (vma->vm_flags & VM_MAYSHARE) ? 's' : 'p';
			perms[4] = '\0';

			seq_printf(m, "0x%016lx 0x%016lx %-10lu %s\n",
				   vma->vm_start, vma->vm_end, size_kb, perms);
		}
	}

	mmap_read_unlock(mm);
	mmput(mm);
	put_task_struct(task);
	return 0;
}

static int memstat_open(struct inode *inode, struct file *file)
{
	return single_open(file, memstat_show, NULL);
}

static ssize_t memstat_write(struct file *file, const char __user *ubuf,
			     size_t count, loff_t *ppos)
{
	int pid_val;
	int ret;

	if (count == 0 || count > 32)
		return -EINVAL;

	ret = kstrtoint_from_user(ubuf, count, 10, &pid_val);
	if (ret)
		return ret;

	if (pid_val <= 0)
		return -EINVAL;

	mutex_lock(&pid_sel_lock);
	selected_pid = (pid_t)pid_val;
	mutex_unlock(&pid_sel_lock);

	return count;
}

static const struct proc_ops memstat_proc_ops = {
	.proc_open	= memstat_open,
	.proc_read	= seq_read,
	.proc_write	= memstat_write,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static int __init memstat_init(void)
{
	memstat_entry = proc_create(PROC_NAME, 0666, NULL, &memstat_proc_ops);
	if (!memstat_entry) {
		pr_err("awaisos_memstat: failed to create /proc/%s\n", PROC_NAME);
		return -ENOMEM;
	}

	INIT_DELAYED_WORK(&mem_scan_work, mem_scan_handler);
	schedule_delayed_work(&mem_scan_work, SCAN_INTERVAL_JIFFIES);

	pr_info("awaisos_memstat: loaded /proc/%s (threshold=%u MB, G=%d, Roll=%d, OS=%s)\n",
		PROC_NAME, threshold_mb, GROUP_NUM, ROLL_NUM, OS_NAME);
	return 0;
}

static void __exit memstat_exit(void)
{
	cancel_delayed_work_sync(&mem_scan_work);
	proc_remove(memstat_entry);
	pr_info("awaisos_memstat: unloaded /proc/%s\n", PROC_NAME);
}

module_init(memstat_init);
module_exit(memstat_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Muhammad Awais Khan (Roll 232398)");
MODULE_DESCRIPTION("Group 7 (awaisos) memory statistics and threshold monitor");
MODULE_VERSION("1.0");
