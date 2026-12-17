// SPDX-License-Identifier: GPL-2.0
/*
 * schedinfo.c - Loadable kernel module exposing /proc/schedinfo_g7
 *
 * How it works:
 *   Registers /proc/schedinfo_g7 using proc_ops and seq_file. On read,
 *   acquires rcu_read_lock(), iterates every task via for_each_process(),
 *   translates task->policy into a human-readable scheduler policy string,
 *   applies optional module-parameter filters (filter_policy, nice_min,
 *   nice_max ? adjustable at insmod time or via /sys/module/schedinfo/
 *   parameters/), and prints PID, comm, nice, policy, and context-switch
 *   counts (nvcsw, nivcsw) for Group 7 (awaisos, Roll No: 232398).
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/rcupdate.h>
#include <linux/string.h>
#include <uapi/linux/sched.h>

#define PROC_NAME	"schedinfo_g7"
#define GROUP_NUM	7
#define ROLL_NUM	232398
#define OS_NAME		"awaisos"

static char filter_policy[16] = "ALL";
module_param_string(filter_policy, filter_policy, sizeof(filter_policy), 0644);
MODULE_PARM_DESC(filter_policy,
		 "Policy filter: ALL, NORMAL, FIFO, RR, BATCH, IDLE, DEADLINE, EXT");

static int nice_min = -20;
module_param(nice_min, int, 0644);
MODULE_PARM_DESC(nice_min, "Minimum nice value to display (default -20)");

static int nice_max = 19;
module_param(nice_max, int, 0644);
MODULE_PARM_DESC(nice_max, "Maximum nice value to display (default 19)");

static struct proc_dir_entry *schedinfo_entry;

static const char *policy_to_str(unsigned int policy)
{
	switch (policy) {
	case SCHED_NORMAL:
		return "NORMAL";
	case SCHED_FIFO:
		return "FIFO";
	case SCHED_RR:
		return "RR";
	case SCHED_BATCH:
		return "BATCH";
	case SCHED_IDLE:
		return "IDLE";
	case SCHED_DEADLINE:
		return "DEADLINE";
#ifdef SCHED_EXT
	case SCHED_EXT:
		return "EXT";
#endif
	default:
		return "UNKNOWN";
	}
}

static bool policy_matches_filter(const char *pol_str)
{
	char clean[16];
	size_t len;

	strscpy(clean, filter_policy, sizeof(clean));
	len = strlen(clean);
	while (len > 0 && (clean[len - 1] == '\n' || clean[len - 1] == ' ' ||
			   clean[len - 1] == '\t')) {
		clean[--len] = '\0';
	}

	if (len == 0 || strcasecmp(clean, "ALL") == 0)
		return true;

	return strcasecmp(clean, pol_str) == 0;
}

static int schedinfo_show(struct seq_file *m, void *v)
{
	struct task_struct *task;
	unsigned long total = 0, shown = 0;
	char clean_pol[16];
	size_t plen;

	strscpy(clean_pol, filter_policy, sizeof(clean_pol));
	plen = strlen(clean_pol);
	while (plen > 0 && (clean_pol[plen - 1] == '\n' ||
			    clean_pol[plen - 1] == ' ' ||
			    clean_pol[plen - 1] == '\t'))
		clean_pol[--plen] = '\0';

	seq_printf(m, "=== %s Scheduler Process Table (G=%d, Roll=%d) ===\n",
		   OS_NAME, GROUP_NUM, ROLL_NUM);
	seq_printf(m, "Filters: policy=%s | nice_range=[%d, %d]\n\n",
		   clean_pol[0] ? clean_pol : "ALL", nice_min, nice_max);
	seq_printf(m, "%-7s %-16s %-5s %-10s %-12s %-12s\n",
		   "PID", "COMM", "NICE", "POLICY", "NVCSW", "NIVCSW");
	seq_puts(m, "----------------------------------------------------------------------\n");

	rcu_read_lock();
	for_each_process(task) {
		int nice_val = task_nice(task);
		const char *pol_str = policy_to_str(READ_ONCE(task->policy));

		total++;
		if (nice_val < nice_min || nice_val > nice_max)
			continue;
		if (!policy_matches_filter(pol_str))
			continue;

		seq_printf(m, "%-7d %-16s %-5d %-10s %-12lu %-12lu\n",
			   task_tgid_vnr(task),
			   task->comm,
			   nice_val,
			   pol_str,
			   READ_ONCE(task->nvcsw),
			   READ_ONCE(task->nivcsw));
		shown++;
	}
	rcu_read_unlock();

	seq_puts(m, "----------------------------------------------------------------------\n");
	seq_printf(m, "Shown: %lu / Total processes: %lu\n", shown, total);
	return 0;
}

static int schedinfo_open(struct inode *inode, struct file *file)
{
	return single_open(file, schedinfo_show, NULL);
}

static const struct proc_ops schedinfo_proc_ops = {
	.proc_open	= schedinfo_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static int __init schedinfo_init(void)
{
	schedinfo_entry = proc_create(PROC_NAME, 0444, NULL, &schedinfo_proc_ops);
	if (!schedinfo_entry) {
		pr_err("awaisos_schedinfo: failed to create /proc/%s\n", PROC_NAME);
		return -ENOMEM;
	}
	pr_info("awaisos_schedinfo: loaded /proc/%s (G=%d, Roll=%d, OS=%s)\n",
		PROC_NAME, GROUP_NUM, ROLL_NUM, OS_NAME);
	return 0;
}

static void __exit schedinfo_exit(void)
{
	proc_remove(schedinfo_entry);
	pr_info("awaisos_schedinfo: unloaded /proc/%s\n", PROC_NAME);
}

module_init(schedinfo_init);
module_exit(schedinfo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Muhammad Awais Khan (Roll 232398)");
MODULE_DESCRIPTION("Group 7 (awaisos) scheduler info procfs module");
MODULE_VERSION("1.0");
