/*
 * syscall_test.c - User-space test harness for Group 7 (awaisos) system calls
 *
 * How it works:
 *   Invokes syscalls 463 (awaisos_procinfo), 464 (awaisos_groupinfo), and 465
 *   (awaisos_pidinfo) via glibc syscall(), prints the returned structs, and
 *   verifies error-handling paths for EFAULT (NULL pointers), EINVAL (pid <= 0),
 *   and ESRCH (nonexistent PID).
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "awaisos_info.h"

#define __NR_awaisos_procinfo	463
#define __NR_awaisos_groupinfo	464
#define __NR_awaisos_pidinfo	465

static int check_error_case(const char *label, long ret, int saved_errno,
			    int expected_errno)
{
	if (ret == -1 && saved_errno == expected_errno) {
		printf("[PASS] %-38s -> ret=%ld errno=%d (%s)\n",
		       label, ret, saved_errno, strerror(saved_errno));
		return 0;
	}
	printf("[FAIL] %-38s -> ret=%ld errno=%d (%s), expected errno=%d (%s)\n",
	       label, ret, saved_errno, strerror(saved_errno),
	       expected_errno, strerror(expected_errno));
	return 1;
}

static void print_proc_info(const char *title, const struct awaisos_proc_info *p)
{
	printf("=== %s ===\n", title);
	printf("  PID         : %d\n", p->pid);
	printf("  PPID        : %d\n", p->ppid);
	printf("  UID         : %u\n", p->uid);
	printf("  Comm        : %s\n", p->comm);
	printf("  Nice        : %d\n", p->nice);
	printf("  Threads     : %d\n", p->num_threads);
	printf("  Start Time  : %llu ns\n", (unsigned long long)p->start_time_ns);
}

int main(int argc, char **argv)
{
	struct awaisos_proc_info self_info;
	struct awaisos_proc_info pid_info;
	struct awaisos_group_info ginfo;
	pid_t target_pid = 1;
	int failures = 0;
	long ret;

	if (argc > 1)
		target_pid = (pid_t)atoi(argv[1]);

	printf("Testing awaisos (G=7) custom system calls (PID=%d)\n\n",
	       (int)getpid());

	/* 1. Syscall 463: current process info */
	memset(&self_info, 0, sizeof(self_info));
	ret = syscall(__NR_awaisos_procinfo, &self_info);
	if (ret != 0) {
		fprintf(stderr, "[FAIL] awaisos_procinfo failed: ret=%ld errno=%d (%s)\n",
			ret, errno, strerror(errno));
		failures++;
	} else {
		printf("[PASS] awaisos_procinfo succeeded\n");
		print_proc_info("Calling Process (syscall 463)", &self_info);
	}
	printf("\n");

	/* 2. Syscall 464: Group 7 constants */
	memset(&ginfo, 0, sizeof(ginfo));
	ret = syscall(__NR_awaisos_groupinfo, &ginfo);
	if (ret != 0) {
		fprintf(stderr, "[FAIL] awaisos_groupinfo failed: ret=%ld errno=%d (%s)\n",
			ret, errno, strerror(errno));
		failures++;
	} else {
		printf("[PASS] awaisos_groupinfo succeeded\n");
		printf("=== Group 7 Metadata (syscall 464) ===\n");
		printf("  OS Name          : %s\n", ginfo.os_name);
		printf("  Student          : %s\n", ginfo.student_name);
		printf("  Roll Number      : %u\n", ginfo.roll_number);
		printf("  Group Number (G) : %u\n", ginfo.group_number);
		printf("  RR Timeslice     : %u ms\n", ginfo.rr_timeslice_ms);
		printf("  Mem Threshold    : %u MB\n", ginfo.mem_threshold_mb);
		printf("  Device Node      : %s\n", ginfo.device_node);
		printf("  Device Buffer    : %u KB\n", ginfo.dev_buffer_kb);
	}
	printf("\n");

	/* 3. Syscall 465 (BONUS): lookup arbitrary PID */
	memset(&pid_info, 0, sizeof(pid_info));
	ret = syscall(__NR_awaisos_pidinfo, target_pid, &pid_info);
	if (ret != 0) {
		fprintf(stderr, "[FAIL] awaisos_pidinfo(%d) failed: ret=%ld errno=%d (%s)\n",
			(int)target_pid, ret, errno, strerror(errno));
		failures++;
	} else {
		printf("[PASS] awaisos_pidinfo(%d) succeeded\n", (int)target_pid);
		print_proc_info("Target PID (syscall 465)", &pid_info);
	}
	printf("\n");

	/* 4. BONUS Error path verification */
	printf("=== Error Path Checks ===\n");
	errno = 0;
	ret = syscall(__NR_awaisos_procinfo, NULL);
	failures += check_error_case("procinfo(NULL)", ret, errno, EFAULT);

	errno = 0;
	ret = syscall(__NR_awaisos_groupinfo, NULL);
	failures += check_error_case("groupinfo(NULL)", ret, errno, EFAULT);

	errno = 0;
	ret = syscall(__NR_awaisos_pidinfo, (pid_t)1, NULL);
	failures += check_error_case("pidinfo(1, NULL)", ret, errno, EFAULT);

	errno = 0;
	ret = syscall(__NR_awaisos_pidinfo, (pid_t)-5, &pid_info);
	failures += check_error_case("pidinfo(-5, &buf)", ret, errno, EINVAL);

	errno = 0;
	ret = syscall(__NR_awaisos_pidinfo, (pid_t)0, &pid_info);
	failures += check_error_case("pidinfo(0, &buf)", ret, errno, EINVAL);

	errno = 0;
	ret = syscall(__NR_awaisos_pidinfo, (pid_t)999999, &pid_info);
	failures += check_error_case("pidinfo(999999, &buf)", ret, errno, ESRCH);

	printf("\nSummary: %d failure(s)\n", failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
