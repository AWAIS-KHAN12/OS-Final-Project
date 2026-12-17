/* SPDX-License-Identifier: GPL-2.0 */
/*
 * group_dev_ioctl.h - Shared IOCTL definitions for /dev/group7 (awaisos)
 *
 * How it works:
 *   Defines _IO and _IOR ioctl command numbers shared by the kernel driver
 *   (modules/group_dev/group_dev.c) and user-space test (tests/devtest.c) to
 *   clear the 4 KB device buffer and query its current buffered byte count.
 */
#ifndef _GROUP_DEV_IOCTL_H
#define _GROUP_DEV_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define GROUP7_BUF_SIZE		4096U	/* ((7 mod 4) + 1) KB = 4 KB */
#define GROUP7_IOC_MAGIC	'g'

#define GROUP7_IOC_CLEAR	_IO(GROUP7_IOC_MAGIC, 1)
#define GROUP7_IOC_GET_COUNT	_IOR(GROUP7_IOC_MAGIC, 2, int)

#endif /* _GROUP_DEV_IOCTL_H */
