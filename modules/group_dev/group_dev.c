// SPDX-License-Identifier: GPL-2.0
/*
 * group_dev.c - Character device driver for /dev/group7 and /proc/group7_stats
 *
 * How it works:
 *   Registers character device /dev/group7 dynamically via alloc_chrdev_region(),
 *   cdev_add(), Linux 6.12's one-argument class_create("group7"), and
 *   device_create(). Maintains a 4 KB (4096-byte) circular FIFO buffer and
 *   statistics counters protected by a mutex (mutex_lock_interruptible).
 *   Supports partial reads/writes, buffer-full (-ENOSPC), blocking reads via
 *   a wait queue (wake_up_interruptible on write), O_NONBLOCK (-EAGAIN),
 *   ioctl(GROUP7_IOC_CLEAR / GROUP7_IOC_GET_COUNT), and /proc/group7_stats.
 */

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include "group_dev_ioctl.h"

#define DEVICE_NAME	"group7"
#define CLASS_NAME	"group7"
#define PROC_STATS_NAME	"group7_stats"
#define GROUP_NUM	7
#define ROLL_NUM	232398
#define OS_NAME		"awaisos"

static dev_t dev_num;
static struct cdev group_cdev;
static struct class *group_class;
static struct device *group_device;
static struct proc_dir_entry *stats_proc_entry;

static DEFINE_MUTEX(dev_mutex);
static DECLARE_WAIT_QUEUE_HEAD(read_wq);

static char *ring_buf;
static size_t buf_head;
static size_t buf_tail;
static size_t data_len;

static unsigned long stat_opens;
static unsigned long stat_active_opens;
static unsigned long long stat_bytes_read;
static unsigned long long stat_bytes_written;
static unsigned long stat_ioctl_clears;

static int group_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	stat_opens++;
	stat_active_opens++;
	mutex_unlock(&dev_mutex);
	return 0;
}

static int group_release(struct inode *inode, struct file *file)
{
	mutex_lock(&dev_mutex);
	if (stat_active_opens > 0)
		stat_active_opens--;
	mutex_unlock(&dev_mutex);
	return 0;
}

static ssize_t group_read(struct file *file, char __user *ubuf,
			  size_t count, loff_t *ppos)
{
	size_t to_read, first_chunk, second_chunk;
	char *kbuf;

	if (count == 0)
		return 0;

	if (!ubuf)
		return -EFAULT;

	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	while (data_len == 0) {
		mutex_unlock(&dev_mutex);

		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;

		if (wait_event_interruptible(read_wq, READ_ONCE(data_len) > 0))
			return -ERESTARTSYS;

		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
	}

	to_read = min(count, data_len);
	kbuf = kmalloc(to_read, GFP_KERNEL);
	if (!kbuf) {
		mutex_unlock(&dev_mutex);
		return -ENOMEM;
	}

	first_chunk = min(to_read, (size_t)(GROUP7_BUF_SIZE - buf_head));
	memcpy(kbuf, ring_buf + buf_head, first_chunk);
	second_chunk = to_read - first_chunk;
	if (second_chunk > 0)
		memcpy(kbuf + first_chunk, ring_buf, second_chunk);

	if (copy_to_user(ubuf, kbuf, to_read)) {
		kfree(kbuf);
		mutex_unlock(&dev_mutex);
		return -EFAULT;
	}

	kfree(kbuf);
	buf_head = (buf_head + to_read) % GROUP7_BUF_SIZE;
	data_len -= to_read;
	stat_bytes_read += to_read;
	*ppos += to_read;

	mutex_unlock(&dev_mutex);
	return (ssize_t)to_read;
}

static ssize_t group_write(struct file *file, const char __user *ubuf,
			   size_t count, loff_t *ppos)
{
	size_t space_avail, to_write, first_chunk, second_chunk;
	char *kbuf;

	if (count == 0)
		return 0;

	if (!ubuf)
		return -EFAULT;

	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	space_avail = GROUP7_BUF_SIZE - data_len;
	if (space_avail == 0) {
		mutex_unlock(&dev_mutex);
		return -ENOSPC;
	}

	to_write = min(count, space_avail);
	kbuf = kmalloc(to_write, GFP_KERNEL);
	if (!kbuf) {
		mutex_unlock(&dev_mutex);
		return -ENOMEM;
	}

	if (copy_from_user(kbuf, ubuf, to_write)) {
		kfree(kbuf);
		mutex_unlock(&dev_mutex);
		return -EFAULT;
	}

	first_chunk = min(to_write, (size_t)(GROUP7_BUF_SIZE - buf_tail));
	memcpy(ring_buf + buf_tail, kbuf, first_chunk);
	second_chunk = to_write - first_chunk;
	if (second_chunk > 0)
		memcpy(ring_buf, kbuf + first_chunk, second_chunk);

	kfree(kbuf);
	buf_tail = (buf_tail + to_write) % GROUP7_BUF_SIZE;
	data_len += to_write;
	stat_bytes_written += to_write;
	*ppos += to_write;

	mutex_unlock(&dev_mutex);
	wake_up_interruptible(&read_wq);

	return (ssize_t)to_write;
}

static long group_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	int cur_count;

	if (_IOC_TYPE(cmd) != GROUP7_IOC_MAGIC)
		return -ENOTTY;

	switch (cmd) {
	case GROUP7_IOC_CLEAR:
		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		buf_head = 0;
		buf_tail = 0;
		data_len = 0;
		stat_ioctl_clears++;
		mutex_unlock(&dev_mutex);
		return 0;

	case GROUP7_IOC_GET_COUNT:
		if (!arg)
			return -EFAULT;
		if (mutex_lock_interruptible(&dev_mutex))
			return -ERESTARTSYS;
		cur_count = (int)data_len;
		mutex_unlock(&dev_mutex);
		if (copy_to_user((int __user *)arg, &cur_count, sizeof(cur_count)))
			return -EFAULT;
		return 0;

	default:
		return -ENOTTY;
	}
}

static const struct file_operations group_fops = {
	.owner		= THIS_MODULE,
	.open		= group_open,
	.release	= group_release,
	.read		= group_read,
	.write		= group_write,
	.unlocked_ioctl	= group_ioctl,
	.llseek		= noop_llseek,
};

static int stats_proc_show(struct seq_file *m, void *v)
{
	if (mutex_lock_interruptible(&dev_mutex))
		return -ERESTARTSYS;

	seq_printf(m, "=== %s Device Driver Stats (/dev/%s, G=%d, Roll=%d) ===\n",
		   OS_NAME, DEVICE_NAME, GROUP_NUM, ROLL_NUM);
	seq_printf(m, "Major / Minor      : %d / %d\n",
		   MAJOR(dev_num), MINOR(dev_num));
	seq_printf(m, "Buffer Capacity    : %u bytes (%u KB)\n",
		   GROUP7_BUF_SIZE, GROUP7_BUF_SIZE / 1024U);
	seq_printf(m, "Buffered Bytes     : %zu\n", data_len);
	seq_printf(m, "Total Opens        : %lu\n", stat_opens);
	seq_printf(m, "Active Opens       : %lu\n", stat_active_opens);
	seq_printf(m, "Total Bytes Read   : %llu\n", stat_bytes_read);
	seq_printf(m, "Total Bytes Written: %llu\n", stat_bytes_written);
	seq_printf(m, "IOCTL Clear Calls  : %lu\n", stat_ioctl_clears);

	mutex_unlock(&dev_mutex);
	return 0;
}

static int stats_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, stats_proc_show, NULL);
}

static const struct proc_ops stats_proc_ops = {
	.proc_open	= stats_proc_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static int __init group_dev_init(void)
{
	int ret;

	ring_buf = kzalloc(GROUP7_BUF_SIZE, GFP_KERNEL);
	if (!ring_buf)
		return -ENOMEM;

	ret = alloc_chrdev_region(&dev_num, 0, 1, DEVICE_NAME);
	if (ret < 0)
		goto err_buf;

	cdev_init(&group_cdev, &group_fops);
	group_cdev.owner = THIS_MODULE;
	ret = cdev_add(&group_cdev, dev_num, 1);
	if (ret < 0)
		goto err_chrdev;

	/* Linux 6.4+ / 6.12 class_create() takes a single name argument */
	group_class = class_create(CLASS_NAME);
	if (IS_ERR(group_class)) {
		ret = PTR_ERR(group_class);
		goto err_cdev;
	}

	group_device = device_create(group_class, NULL, dev_num, NULL, DEVICE_NAME);
	if (IS_ERR(group_device)) {
		ret = PTR_ERR(group_device);
		goto err_class;
	}

	stats_proc_entry = proc_create(PROC_STATS_NAME, 0444, NULL, &stats_proc_ops);
	if (!stats_proc_entry) {
		ret = -ENOMEM;
		goto err_device;
	}

	pr_info("awaisos_group_dev: loaded /dev/%s (major=%d, buf=%uB) and /proc/%s [G=%d, Roll=%d]\n",
		DEVICE_NAME, MAJOR(dev_num), GROUP7_BUF_SIZE,
		PROC_STATS_NAME, GROUP_NUM, ROLL_NUM);
	return 0;

err_device:
	device_destroy(group_class, dev_num);
err_class:
	class_destroy(group_class);
err_cdev:
	cdev_del(&group_cdev);
err_chrdev:
	unregister_chrdev_region(dev_num, 1);
err_buf:
	kfree(ring_buf);
	return ret;
}

static void __exit group_dev_exit(void)
{
	proc_remove(stats_proc_entry);
	device_destroy(group_class, dev_num);
	class_destroy(group_class);
	cdev_del(&group_cdev);
	unregister_chrdev_region(dev_num, 1);
	kfree(ring_buf);
	pr_info("awaisos_group_dev: unloaded /dev/%s and /proc/%s\n",
		DEVICE_NAME, PROC_STATS_NAME);
}

module_init(group_dev_init);
module_exit(group_dev_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Muhammad Awais Khan (Roll 232398)");
MODULE_DESCRIPTION("Group 7 (awaisos) 4 KB character device driver with ioctl, waitqueue, and stats");
MODULE_VERSION("1.0");
