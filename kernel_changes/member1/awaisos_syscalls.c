// SPDX-License-Identifier: GPL-2.0
/*
 * awaisos_syscalls.c - Group 7 (awaisos) custom system calls
 *
 * How it works:
 *   Implements three x86_64 system calls for OS Lab Group 7 (Muhammad Awais
 *   Khan, Roll No: 232398):
 *     1. sys_awaisos_procinfo(info): populates awaisos_proc_info for `current`
 *        and copies it to user space via copy_to_user().
 *     2. sys_awaisos_groupinfo(info): fills awaisos_group_info with Group 7
 *        constants (G=7, awaisos, 232398, 200 ms, 80 MB, 4 KB) and copies it
 *        to user space safely.
 *     3. sys_awaisos_pidinfo(pid, info): validates pid > 0 (-EINVAL otherwise),
 *        looks up the target task under rcu_read_lock() via find_task_by_vpid(),
 *        takes a reference with get_task_struct() (-ESRCH if missing), gathers
 *        fields safely, drops the reference with put_task_struct(), and copies
 *        the struct to user space (-EFAULT if copy_to_user fails).
 */

#include <linux/kernel.h>
#include <linux/syscalls.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/sched/task.h>
#include <linux/rcupdate.h>
#include <linux/cred.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <linux/errno.h>
#include <uapi/linux/awaisos_info.h>

static void fill_awaisos_proc_info(struct task_struct *task,
				   struct awaisos_proc_info *kinfo)
{
	struct task_struct *parent;

	memset(kinfo, 0, sizeof(*kinfo));
	get_task_comm(kinfo->comm, task);

	rcu_read_lock();
	kinfo->pid = task_tgid_vnr(task);
	parent = rcu_dereference(task->real_parent);
	kinfo->ppid = parent ? task_tgid_vnr(parent) : 0;
	kinfo->uid = from_kuid_munged(current_user_ns(), task_uid(task));
	kinfo->nice = task_nice(task);
	kinfo->num_threads = task->signal ? get_nr_threads(task) : 0;
	kinfo->start_time_ns = task->start_time;
	rcu_read_unlock();
}

SYSCALL_DEFINE1(awaisos_procinfo, struct awaisos_proc_info __user *, info)
{
	struct awaisos_proc_info kinfo;

	if (!info)
		return -EFAULT;

	fill_awaisos_proc_info(current, &kinfo);

	if (copy_to_user(info, &kinfo, sizeof(kinfo)))
		return -EFAULT;

	return 0;
}

SYSCALL_DEFINE1(awaisos_groupinfo, struct awaisos_group_info __user *, info)
{
	struct awaisos_group_info ginfo;

	if (!info)
		return -EFAULT;

	memset(&ginfo, 0, sizeof(ginfo));
	ginfo.group_number = AWAISOS_GROUP_NUMBER;
	ginfo.roll_number = AWAISOS_ROLL_NUMBER;
	ginfo.rr_timeslice_ms = AWAISOS_RR_TIMESLICE_MS;
	ginfo.mem_threshold_mb = AWAISOS_MEM_THRESH_MB;
	ginfo.dev_buffer_kb = AWAISOS_DEV_BUF_KB;
	strscpy_pad(ginfo.os_name, AWAISOS_OS_NAME, sizeof(ginfo.os_name));
	strscpy_pad(ginfo.student_name, AWAISOS_STUDENT_NAME,
		    sizeof(ginfo.student_name));
	strscpy_pad(ginfo.device_node, AWAISOS_DEVICE_NODE,
		    sizeof(ginfo.device_node));

	if (copy_to_user(info, &ginfo, sizeof(ginfo)))
		return -EFAULT;

	return 0;
}

SYSCALL_DEFINE2(awaisos_pidinfo, pid_t, pid,
		struct awaisos_proc_info __user *, info)
{
	struct task_struct *task;
	struct awaisos_proc_info kinfo;

	if (pid <= 0)
		return -EINVAL;

	if (!info)
		return -EFAULT;

	rcu_read_lock();
	task = find_task_by_vpid(pid);
	if (!task) {
		rcu_read_unlock();
		return -ESRCH;
	}
	get_task_struct(task);
	rcu_read_unlock();

	fill_awaisos_proc_info(task, &kinfo);
	put_task_struct(task);

	if (copy_to_user(info, &kinfo, sizeof(kinfo)))
		return -EFAULT;

	return 0;
}
