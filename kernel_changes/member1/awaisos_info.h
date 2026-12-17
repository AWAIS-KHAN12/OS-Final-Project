/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
/*
 * awaisos_info.h - Shared kernel/user-space data structures for Group 7 syscalls
 *
 * How it works:
 *   Defines fixed-width UAPI structs (awaisos_proc_info and awaisos_group_info)
 *   shared between kernel/awaisos_syscalls.c and user-space test programs
 *   (tests/syscall_test.c) so both sides agree on exact field sizes and layout.
 */
#ifndef _UAPI_LINUX_AWAISOS_INFO_H
#define _UAPI_LINUX_AWAISOS_INFO_H

#include <linux/types.h>

#define AWAISOS_COMM_LEN	16
#define AWAISOS_OSNAME_LEN	32
#define AWAISOS_STUDENT_LEN	64
#define AWAISOS_DEVNODE_LEN	32

#define AWAISOS_GROUP_NUMBER	7U
#define AWAISOS_ROLL_NUMBER	232398U
#define AWAISOS_RR_TIMESLICE_MS	200U
#define AWAISOS_MEM_THRESH_MB	80U
#define AWAISOS_DEV_BUF_KB	4U
#define AWAISOS_OS_NAME		"awaisos"
#define AWAISOS_STUDENT_NAME	"Muhammad Awais Khan"
#define AWAISOS_DEVICE_NODE	"/dev/group7"

struct awaisos_proc_info {
	__s32 pid;
	__s32 ppid;
	__u32 uid;
	__s32 nice;
	__s32 num_threads;
	__u32 reserved;
	__u64 start_time_ns;
	char comm[AWAISOS_COMM_LEN];
};

struct awaisos_group_info {
	__u32 group_number;
	__u32 roll_number;
	__u32 rr_timeslice_ms;
	__u32 mem_threshold_mb;
	__u32 dev_buffer_kb;
	__u32 reserved;
	char os_name[AWAISOS_OSNAME_LEN];
	char student_name[AWAISOS_STUDENT_LEN];
	char device_node[AWAISOS_DEVNODE_LEN];
};

#endif /* _UAPI_LINUX_AWAISOS_INFO_H */
