/*
 * schedtest.c - Scheduler CPU-share & SCHED_RR timeslice test for Group 7
 *
 * How it works:
 *   Pins the parent and all child workers to CPU 0 so they contend on a single
 *   core, and synchronizes all workers with a shared CLOCK_MONOTONIC deadline:
 *     1. CFS nice-value experiment: 3 SCHED_OTHER workers (nice -5, 0, +10).
 *     2. SCHED_RR priority experiment (sudo): 2 SCHED_RR workers (prio 20 vs 10).
 *     3. SCHED_RR equal-priority quantum experiment (sudo): 2 SCHED_RR workers
 *        at equal priority (20 vs 20) tracking preemption gaps via CLOCK_MONOTONIC
 *        to observe CPU sharing (~50%/50%) and RR quantum (~100 ms vs ~200 ms).
 */

#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

struct worker_result {
	pid_t pid;
	int cpu_id;
	char label[32];
	int policy;
	int param_val;
	double cpu_sec;
	double proc_stat_sec;
	long nvcsw;
	long nivcsw;
	long rr_gaps;
	double avg_burst_ms;
};

static double ts_diff_sec(const struct timespec *a, const struct timespec *b)
{
	return (double)(b->tv_sec - a->tv_sec) +
	       (double)(b->tv_nsec - a->tv_nsec) / 1e9;
}

static int ts_passed(const struct timespec *now, const struct timespec *deadline)
{
	if (now->tv_sec != deadline->tv_sec)
		return now->tv_sec > deadline->tv_sec;
	return now->tv_nsec >= deadline->tv_nsec;
}

static void pin_to_cpu0(void)
{
	cpu_set_t set;

	CPU_ZERO(&set);
	CPU_SET(0, &set);
	if (sched_setaffinity(0, sizeof(set), &set) != 0)
		perror("sched_setaffinity");
}

static double read_proc_stat_cpu_sec(pid_t pid)
{
	char path[64], buf[1024];
	FILE *fp;
	unsigned long utime = 0, stime = 0;
	long clk_tck = sysconf(_SC_CLK_TCK);
	char *rparen, *tok, *saveptr = NULL;
	int field = 2;

	snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
	fp = fopen(path, "r");
	if (!fp)
		return -1.0;
	if (!fgets(buf, sizeof(buf), fp)) {
		fclose(fp);
		return -1.0;
	}
	fclose(fp);

	rparen = strrchr(buf, ')');
	if (!rparen)
		return -1.0;

	tok = strtok_r(rparen + 2, " ", &saveptr);
	while (tok) {
		field++;
		if (field == 14)
			utime = strtoul(tok, NULL, 10);
		else if (field == 15) {
			stime = strtoul(tok, NULL, 10);
			break;
		}
		tok = strtok_r(NULL, " ", &saveptr);
	}
	if (clk_tck <= 0)
		clk_tck = 100;
	return (double)(utime + stime) / (double)clk_tck;
}

static int read_rr_timeslice_ms(void)
{
	FILE *fp = fopen("/proc/sys/kernel/sched_rr_timeslice_ms", "r");
	int val = -1;

	if (fp) {
		if (fscanf(fp, "%d", &val) != 1)
			val = -1;
		fclose(fp);
	}
	return val;
}

static void run_worker(const char *label, int policy, int param_val,
		       int start_fd, int out_fd)
{
	struct timespec deadline, prev, now, cpu_start, cpu_end;
	struct rusage ru;
	struct worker_result res;
	volatile unsigned long spin = 0;
	long gaps = 0, bursts = 0;
	double active_total_ms = 0.0, cur_burst_ms = 0.0;

	memset(&res, 0, sizeof(res));
	res.pid = getpid();
	snprintf(res.label, sizeof(res.label), "%s", label);
	res.policy = policy;
	res.param_val = param_val;

	pin_to_cpu0();

	if (policy == SCHED_RR) {
		struct sched_param sp;

		memset(&sp, 0, sizeof(sp));
		sp.sched_priority = param_val;
		if (sched_setscheduler(0, SCHED_RR, &sp) != 0)
			fprintf(stderr, "Worker %s sched_setscheduler failed: %s\n",
				label, strerror(errno));
	} else {
		errno = 0;
		if (setpriority(PRIO_PROCESS, 0, param_val) != 0)
			fprintf(stderr, "Worker %s setpriority(%d) note: %s\n",
				label, param_val, strerror(errno));
		res.param_val = getpriority(PRIO_PROCESS, 0);
	}

	if (read(start_fd, &deadline, sizeof(deadline)) != sizeof(deadline)) {
		perror("read deadline");
		_exit(1);
	}

	clock_gettime(CLOCK_MONOTONIC, &prev);
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu_start);

	if (!ts_passed(&prev, &deadline)) {
		for (;;) {
			double step_ms;

			for (int i = 0; i < 50000; i++)
				spin += i;

			clock_gettime(CLOCK_MONOTONIC, &now);
			step_ms = ts_diff_sec(&prev, &now) * 1000.0;
			if (step_ms >= 20.0) {
				if (cur_burst_ms > 1.0) {
					active_total_ms += cur_burst_ms;
					bursts++;
				}
				cur_burst_ms = 0.0;
				gaps++;
			} else {
				cur_burst_ms += step_ms;
			}
			prev = now;

			if (ts_passed(&now, &deadline))
				break;
		}
		if (cur_burst_ms > 1.0) {
			active_total_ms += cur_burst_ms;
			bursts++;
		}
	}

	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &cpu_end);
	getrusage(RUSAGE_SELF, &ru);

	res.cpu_id = sched_getcpu();
	res.cpu_sec = ts_diff_sec(&cpu_start, &cpu_end);
	res.proc_stat_sec = read_proc_stat_cpu_sec(res.pid);
	res.nvcsw = ru.ru_nvcsw;
	res.nivcsw = ru.ru_nivcsw;
	res.rr_gaps = gaps;
	res.avg_burst_ms = (bursts > 0) ? (active_total_ms / bursts) : 0.0;

	if (write(out_fd, &res, sizeof(res)) != sizeof(res))
		perror("write out_fd");
	_exit(0);
}

static void run_group(const char *title, int count, const char **labels,
		      const int *policies, const int *params, double duration_sec)
{
	int start_pipe[2], res_pipe[2];
	struct worker_result results[8];
	struct timespec deadline;
	double total_cpu = 0.0;

	{
		cpu_set_t pset;
		CPU_ZERO(&pset);
		CPU_SET(1, &pset);
		sched_setaffinity(0, sizeof(pset), &pset); /* keep parent off CPU 0 while waking children */
	}
	if (pipe(start_pipe) != 0 || pipe(res_pipe) != 0) {
		perror("pipe");
		return;
	}

	for (int i = 0; i < count; i++) {
		pid_t pid = fork();

		if (pid == 0) {
			close(start_pipe[1]);
			close(res_pipe[0]);
			run_worker(labels[i], policies[i], params[i],
				   start_pipe[0], res_pipe[1]);
		}
	}
	close(start_pipe[0]);
	close(res_pipe[1]);

	usleep(200000);
	clock_gettime(CLOCK_MONOTONIC, &deadline);
	deadline.tv_sec += (time_t)duration_sec;
	deadline.tv_nsec += (long)((duration_sec - (time_t)duration_sec) * 1e9);
	if (deadline.tv_nsec >= 1000000000L) {
		deadline.tv_sec += 1;
		deadline.tv_nsec -= 1000000000L;
	}

	for (int i = 0; i < count; i++) {
		if (write(start_pipe[1], &deadline, sizeof(deadline)) != sizeof(deadline))
			perror("write start_pipe");
	}
	close(start_pipe[1]);

	for (int i = 0; i < count; i++) {
		if (read(res_pipe[0], &results[i], sizeof(results[i])) !=
		    sizeof(results[i])) {
			perror("read res_pipe");
		}
		total_cpu += results[i].cpu_sec;
	}
	close(res_pipe[0]);

	for (int i = 0; i < count; i++)
		wait(NULL);

	printf("\n=== %s (wall=%.1fs, CPU 0 pinned) ===\n", title, duration_sec);
	printf("%-11s %-7s %-4s %-8s %-8s %-8s %-8s %-8s %-7s %-7s %-10s\n",
	       "Worker", "PID", "CPU", "Policy", "Nice/Pri", "CPU(s)",
	       "Stat(s)", "Share%", "NVCSW", "NIVCSW", "AvgBurstMs");
	printf("----------------------------------------------------------------------------------------------------\n");
	for (int i = 0; i < count; i++) {
		double share = (total_cpu > 0.0)
			? (100.0 * results[i].cpu_sec / total_cpu) : 0.0;
		const char *pol = (results[i].policy == SCHED_RR) ? "RR" : "NORMAL";
		char share_buf[16];

		snprintf(share_buf, sizeof(share_buf), "%.1f%%", share);
		printf("%-11s %-7d %-4d %-8s %-8d %-8.3f %-8.3f %-8s %-7ld %-7ld %-10.1f\n",
		       results[i].label,
		       (int)results[i].pid,
		       results[i].cpu_id,
		       pol,
		       results[i].param_val,
		       results[i].cpu_sec,
		       results[i].proc_stat_sec,
		       share_buf,
		       results[i].nvcsw,
		       results[i].nivcsw,
		       results[i].avg_burst_ms);
	}
	printf("Total CPU across workers: %.3f s\n", total_cpu);
}

int main(void)
{
	int rr_ms = read_rr_timeslice_ms();

	printf("awaisos (G=7) Scheduler Benchmark | sched_rr_timeslice_ms = %d ms\n",
	       rr_ms);

	{
		const char *labels[] = {"cfs_high", "cfs_mid", "cfs_low"};
		int policies[] = {SCHED_OTHER, SCHED_OTHER, SCHED_OTHER};
		int params[] = {-5, 0, 10};

		run_group("Test 1: CFS SCHED_OTHER Nice Priorities",
			  3, labels, policies, params, 2.0);
	}

	if (geteuid() == 0) {
		const char *labels[] = {"rr_prio20", "rr_prio10"};
		int policies[] = {SCHED_RR, SCHED_RR};
		int params[] = {20, 10};

		run_group("Test 2: SCHED_RR Strict Priority (20 vs 10)",
			  2, labels, policies, params, 1.5);

		const char *eq_labels[] = {"rr_eq_A", "rr_eq_B"};
		int eq_policies[] = {SCHED_RR, SCHED_RR};
		int eq_params[] = {20, 20};

		run_group("Test 3: SCHED_RR Equal Priority Quantum (20 vs 20)",
			  2, eq_labels, eq_policies, eq_params, 2.4);
	} else {
		printf("\n[NOTE] Skipping SCHED_RR tests (run with sudo for CAP_SYS_NICE)\n");
	}

	return 0;
}
