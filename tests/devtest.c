/*
 * devtest.c - Verification test suite for /dev/group7 and /proc/group7_stats
 *
 * How it works:
 *   Exercises every feature of group_dev.ko:
 *     1. Clear buffer & verify byte count == 0 via ioctl.
 *     2. Non-blocking read on empty buffer -> verifies -EAGAIN.
 *     3. Concurrent two-writer test: forks two child processes that write
 *        tagged fixed-format lines ("W1:<seq>\n", "W2:<seq>\n") simultaneously
 *        to /dev/group7, then parent reads back all bytes and verifies zero
 *        interleaving/corruption and exact sequence counts.
 *     4. Partial read, buffer-full (4096 B -> partial write + -ENOSPC), and
 *        EFAULT error checks.
 *     5. Blocking read test: child blocks in read(), parent sleeps 300 ms then
 *        writes wakeup payload, verifying child unblocks and receives exact msg.
 *     6. Prints /proc/group7_stats at the end.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "group_dev_ioctl.h"

#define DEV_PATH	"/dev/group7"
#define STATS_PATH	"/proc/group7_stats"

static int test_ioctl_and_nonblock(int fd)
{
	int count = -1;
	char tmp[32];
	int nb_fd;
	ssize_t n;

	if (ioctl(fd, GROUP7_IOC_CLEAR) != 0) {
		perror("ioctl CLEAR");
		return 1;
	}
	if (ioctl(fd, GROUP7_IOC_GET_COUNT, &count) != 0) {
		perror("ioctl GET_COUNT");
		return 1;
	}
	printf("[PASS] IOCTL CLEAR + GET_COUNT -> count=%d\n", count);
	if (count != 0)
		return 1;

	nb_fd = open(DEV_PATH, O_RDONLY | O_NONBLOCK);
	if (nb_fd < 0) {
		perror("open O_NONBLOCK");
		return 1;
	}
	errno = 0;
	n = read(nb_fd, tmp, sizeof(tmp));
	if (n == -1 && errno == EAGAIN) {
		printf("[PASS] O_NONBLOCK read on empty buffer -> EAGAIN\n");
	} else {
		printf("[FAIL] O_NONBLOCK read returned %zd errno=%d\n", n, errno);
		close(nb_fd);
		return 1;
	}
	close(nb_fd);
	return 0;
}

static int test_concurrent_writers(int fd)
{
	const int lines_per_writer = 40;
	int start_pipe[2];
	pid_t p1, p2;
	char buf[GROUP7_BUF_SIZE + 1];
	int count = 0;
	ssize_t total_read = 0;
	int w1_seen = 0, w2_seen = 0, bad_lines = 0;
	char *saveptr = NULL, *line;

	if (ioctl(fd, GROUP7_IOC_CLEAR) != 0 || pipe(start_pipe) != 0) {
		perror("setup concurrent");
		return 1;
	}

	for (int w = 1; w <= 2; w++) {
		pid_t pid = fork();

		if (pid == 0) {
			int wfd = open(DEV_PATH, O_WRONLY);
			char go;

			close(start_pipe[1]);
			if (wfd < 0) {
				perror("child open");
				_exit(1);
			}
			if (read(start_pipe[0], &go, 1) != 1)
				_exit(1);

			for (int i = 0; i < lines_per_writer; i++) {
				char msg[32];
				int len = snprintf(msg, sizeof(msg),
						   "W%d:MSG_%03d_G7\n", w, i);
				ssize_t written = write(wfd, msg, (size_t)len);

				if (written != len) {
					fprintf(stderr, "W%d short/fail write=%zd errno=%d\n",
						w, written, errno);
					close(wfd);
					_exit(2);
				}
			}
			close(wfd);
			_exit(0);
		}
		if (w == 1)
			p1 = pid;
		else
			p2 = pid;
	}

	close(start_pipe[0]);
	usleep(100000);
	if (write(start_pipe[1], "GG", 2) != 2)
		perror("write start_pipe");
	close(start_pipe[1]);

	{
		int st1 = 0, st2 = 0;

		waitpid(p1, &st1, 0);
		waitpid(p2, &st2, 0);
		if (!WIFEXITED(st1) || WEXITSTATUS(st1) != 0 ||
		    !WIFEXITED(st2) || WEXITSTATUS(st2) != 0) {
			printf("[FAIL] Concurrent writer child failed\n");
			return 1;
		}
	}

	if (ioctl(fd, GROUP7_IOC_GET_COUNT, &count) != 0) {
		perror("ioctl GET_COUNT");
		return 1;
	}

	while (total_read < count) {
		ssize_t n = read(fd, buf + total_read,
				 (size_t)(count - total_read));
		if (n <= 0) {
			perror("parent read");
			return 1;
		}
		total_read += n;
	}
	buf[total_read] = '\0';

	line = strtok_r(buf, "\n", &saveptr);
	while (line) {
		int wnum = 0, seq = -1;

		if (sscanf(line, "W%d:MSG_%d_G7", &wnum, &seq) == 2 &&
		    strlen(line) == 13) {
			if (wnum == 1 && seq == w1_seen)
				w1_seen++;
			else if (wnum == 2 && seq == w2_seen)
				w2_seen++;
			else
				bad_lines++;
		} else {
			bad_lines++;
		}
		line = strtok_r(NULL, "\n", &saveptr);
	}

	if (w1_seen == lines_per_writer && w2_seen == lines_per_writer &&
	    bad_lines == 0) {
		printf("[PASS] Concurrent 2-writer test: %d bytes read, W1=%d/%d, W2=%d/%d, 0 corruptions\n",
		       (int)total_read, w1_seen, lines_per_writer,
		       w2_seen, lines_per_writer);
		return 0;
	}
	printf("[FAIL] Concurrent 2-writer: W1=%d W2=%d bad=%d\n",
	       w1_seen, w2_seen, bad_lines);
	return 1;
}

static int test_partial_and_full(int fd)
{
	char big[GROUP7_BUF_SIZE];
	char chunk[16];
	ssize_t n1, n2, nr1, nr2;
	int count = 0;

	if (ioctl(fd, GROUP7_IOC_CLEAR) != 0)
		return 1;

	memset(big, 'A', sizeof(big));
	/* Fill 4000 bytes, then try writing 200 more -> partial write of 96 bytes */
	n1 = write(fd, big, 4000);
	n2 = write(fd, big, 200);
	if (n1 != 4000 || n2 != 96) {
		printf("[FAIL] Partial write expected (4000, 96), got (%zd, %zd)\n",
		       n1, n2);
		return 1;
	}
	printf("[PASS] Partial write on near-full buffer: wrote 4000 + %zd = 4096 bytes\n", n2);

	/* Writing when full -> -ENOSPC */
	errno = 0;
	n1 = write(fd, "X", 1);
	if (n1 == -1 && errno == ENOSPC) {
		printf("[PASS] Write on full 4096-byte buffer -> ENOSPC\n");
	} else {
		printf("[FAIL] Full buffer write returned %zd errno=%d\n", n1, errno);
		return 1;
	}

	/* Partial read */
	nr1 = read(fd, chunk, 10);
	nr2 = read(fd, chunk, 6);
	ioctl(fd, GROUP7_IOC_GET_COUNT, &count);
	if (nr1 == 10 && nr2 == 6 && count == 4080) {
		printf("[PASS] Partial reads (10 + 6 bytes) left %d bytes in buffer\n", count);
	} else {
		printf("[FAIL] Partial read count mismatch: nr1=%zd nr2=%zd count=%d\n",
		       nr1, nr2, count);
		return 1;
	}

	/* EFAULT check */
	ioctl(fd, GROUP7_IOC_CLEAR);
	errno = 0;
	const void * volatile bad_ptr = NULL;
	if (write(fd, bad_ptr, 8) == -1 && errno == EFAULT) {
		printf("[PASS] write(NULL) -> EFAULT\n");
	} else {
		printf("[FAIL] write(NULL) errno=%d\n", errno);
		return 1;
	}

	return 0;
}

static int test_blocking_read(int fd)
{
	pid_t pid;
	int status = 0;
	const char *wake_msg = "WAKEUP_G7_232398";

	if (ioctl(fd, GROUP7_IOC_CLEAR) != 0)
		return 1;

	pid = fork();
	if (pid == 0) {
		int rfd = open(DEV_PATH, O_RDONLY);
		char rbuf[64] = {0};
		ssize_t n;

		if (rfd < 0)
			_exit(1);
		n = read(rfd, rbuf, sizeof(rbuf) - 1);
		close(rfd);
		if (n == (ssize_t)strlen(wake_msg) &&
		    strcmp(rbuf, wake_msg) == 0)
			_exit(0);
		_exit(2);
	}

	/* Sleep 300 ms so child enters wait_event_interruptible() */
	usleep(300000);
	if (write(fd, wake_msg, strlen(wake_msg)) != (ssize_t)strlen(wake_msg)) {
		perror("wake write");
		waitpid(pid, &status, 0);
		return 1;
	}
	waitpid(pid, &status, 0);
	if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
		printf("[PASS] Blocking read woke up on write and received \"%s\"\n",
		       wake_msg);
		return 0;
	}
	printf("[FAIL] Blocking read child status=%d\n", status);
	return 1;
}

int main(void)
{
	int fd, failures = 0;
	FILE *sfp;
	char line[256];

	printf("awaisos (G=7) Device Driver Test Suite (%s)\n\n", DEV_PATH);

	fd = open(DEV_PATH, O_RDWR);
	if (fd < 0) {
		perror("open " DEV_PATH);
		return EXIT_FAILURE;
	}

	failures += test_ioctl_and_nonblock(fd);
	failures += test_concurrent_writers(fd);
	failures += test_partial_and_full(fd);
	failures += test_blocking_read(fd);

	close(fd);

	printf("\n=== %s ===\n", STATS_PATH);
	sfp = fopen(STATS_PATH, "r");
	if (sfp) {
		while (fgets(line, sizeof(line), sfp))
			fputs(line, stdout);
		fclose(sfp);
	} else {
		perror("fopen " STATS_PATH);
		failures++;
	}

	printf("\nSummary: %d failure(s)\n", failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
