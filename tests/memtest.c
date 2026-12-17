/*
 * memtest.c - Stepwise memory allocation & page-fault test for Group 7
 *
 * How it works:
 *   Allocates memory in fixed steps (default: 8 MB x 13 steps = 104 MB,
 *   exceeding the 80 MB Group 7 threshold) via mmap(MAP_ANONYMOUS |
 *   MAP_PRIVATE). On each step, writes to every 4096-byte page so the kernel
 *   faults pages into physical RAM (increasing RSS and min_flt), prints its
 *   PID and getrusage() minor/major fault + maxrss counters, optionally writes
 *   its PID to /proc/memstat_g7 and prints the summary, and pauses between
 *   steps so /proc/memstat_g7 and dmesg threshold warnings can be observed.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

static void read_self_statm(unsigned long *vsize_kb, unsigned long *rss_kb)
{
	FILE *fp = fopen("/proc/self/statm", "r");
	unsigned long size_pg = 0, rss_pg = 0;
	long page_kb = sysconf(_SC_PAGESIZE) / 1024;

	*vsize_kb = 0;
	*rss_kb = 0;
	if (!fp)
		return;
	if (fscanf(fp, "%lu %lu", &size_pg, &rss_pg) == 2) {
		*vsize_kb = size_pg * (unsigned long)page_kb;
		*rss_kb = rss_pg * (unsigned long)page_kb;
	}
	fclose(fp);
}

static void register_with_memstat(pid_t pid)
{
	FILE *fp = fopen("/proc/memstat_g7", "w");

	if (!fp)
		return;
	fprintf(fp, "%d\n", (int)pid);
	fclose(fp);
}

int main(int argc, char **argv)
{
	int step_mb = 8;
	int steps = 13;       /* 13 * 8 MB = 104 MB > 80 MB threshold */
	int pause_sec = 1;
	long page_size = sysconf(_SC_PAGESIZE);
	void **blocks;
	size_t step_bytes;
	pid_t pid = getpid();

	if (argc > 1)
		step_mb = atoi(argv[1]);
	if (argc > 2)
		steps = atoi(argv[2]);
	if (argc > 3)
		pause_sec = atoi(argv[3]);

	if (step_mb <= 0 || steps <= 0 || pause_sec < 0) {
		fprintf(stderr, "Usage: %s [step_mb=8] [steps=13] [pause_sec=1]\n",
			argv[0]);
		return EXIT_FAILURE;
	}

	step_bytes = (size_t)step_mb * 1024ULL * 1024ULL;
	blocks = calloc((size_t)steps, sizeof(void *));
	if (!blocks) {
		perror("calloc");
		return EXIT_FAILURE;
	}

	printf("awaisos (G=7) memtest | PID=%d | step=%d MB x %d = %d MB | pause=%ds\n",
	       (int)pid, step_mb, steps, step_mb * steps, pause_sec);
	printf("To query manually: echo %d > /proc/memstat_g7 && cat /proc/memstat_g7\n\n",
	       (int)pid);
	fflush(stdout);

	register_with_memstat(pid);

	printf("%-6s %-10s %-12s %-12s %-10s %-10s\n",
	       "Step", "Alloc(MB)", "VmSize(KB)", "RSS(KB)", "MinFlt", "MajFlt");
	printf("------------------------------------------------------------------\n");

	for (int s = 0; s < steps; s++) {
		unsigned long vsize_kb = 0, rss_kb = 0;
		struct rusage ru;
		char *ptr;

		ptr = mmap(NULL, step_bytes, PROT_READ | PROT_WRITE,
			   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (ptr == MAP_FAILED) {
			perror("mmap");
			break;
		}
		blocks[s] = ptr;

		/* Touch every page so demand-paging faults it into RSS */
		for (size_t off = 0; off < step_bytes; off += (size_t)page_size)
			ptr[off] = (char)((s + 1) & 0xff);

		read_self_statm(&vsize_kb, &rss_kb);
		getrusage(RUSAGE_SELF, &ru);

		printf("%-6d %-10d %-12lu %-12lu %-10ld %-10ld\n",
		       s + 1, (s + 1) * step_mb, vsize_kb, rss_kb,
		       ru.ru_minflt, ru.ru_majflt);
		fflush(stdout);

		if (pause_sec > 0)
			sleep((unsigned int)pause_sec);
	}

	/* Extra pause so delayed_work scanner (2s) is guaranteed to fire while RSS > 80 MB */
	sleep(3);

	{
		FILE *fp = fopen("/proc/memstat_g7", "r");

		if (fp) {
			char line[256];
			int printed = 0;

			printf("\n=== /proc/memstat_g7 snapshot (head) ===\n");
			while (fgets(line, sizeof(line), fp) && printed < 22) {
				fputs(line, stdout);
				printed++;
			}
			fclose(fp);
		}
	}

	for (int s = 0; s < steps; s++) {
		if (blocks[s])
			munmap(blocks[s], step_bytes);
	}
	free(blocks);
	return EXIT_SUCCESS;
}
