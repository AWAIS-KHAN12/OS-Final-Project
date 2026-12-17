# Member 4 Documentation: Character Device Driver `/dev/group7` & `/proc/group7_stats`

## 1. Purpose
This module implements a thread-safe character device driver exposing **`/dev/group7`** with a **`4 KB` (`4096`-byte)** internal circular FIFO buffer (`((7 mod 4) + 1) KB = 4 KB`) for Group 7 (`awaisos`, Roll No: `232398`). It supports `open`, `release`, `read`, `write`, `ioctl` (`GROUP7_IOC_CLEAR`, `GROUP7_IOC_GET_COUNT`), blocking reads via a wait queue (`O_NONBLOCK` returning `-EAGAIN`), mutex synchronization (`mutex_lock_interruptible`), and a `/proc/group7_stats` procfs telemetry interface.

## 2. Line-by-Line Walkthrough of Key Functions (`modules/group_dev/group_dev.c`)

### `group_dev_init()` & `group_dev_exit()`
1. Allocates the 4096-byte `ring_buf` with `kzalloc(GROUP7_BUF_SIZE, GFP_KERNEL)`.
2. Calls `alloc_chrdev_region(&dev_num, 0, 1, "group7")` to dynamically allocate a major/minor number pair.
3. Initializes and registers `group_cdev` with `cdev_init()` + `cdev_add()`.
4. Creates the sysfs class using Linux `6.12`'s single-argument **`class_create("group7")`** (the `THIS_MODULE` first parameter was removed in Linux `6.4`), then creates `/dev/group7` via `device_create()`.
5. Creates `/proc/group7_stats` (`0444`) with `proc_create()` and `struct proc_ops`.
6. On `rmmod`, `group_dev_exit()` tears everything down in exact reverse order (`proc_remove` -> `device_destroy` -> `class_destroy` -> `cdev_del` -> `unregister_chrdev_region` -> `kfree`) so no leaks or dangling nodes remain.

### `group_read()`
1. Handles `count == 0` -> `0` and `!ubuf` -> `-EFAULT`.
2. Acquires `dev_mutex` via `mutex_lock_interruptible(&dev_mutex)`.
3. If `data_len == 0` (buffer empty): unlocks `dev_mutex`. If `O_NONBLOCK` is set in `file->f_flags`, returns `-EAGAIN`. Otherwise sleeps in `wait_event_interruptible(read_wq, READ_ONCE(data_len) > 0)` until a writer adds data or a signal arrives (`-ERESTARTSYS`), then re-acquires `dev_mutex`.
4. Computes `to_read = min(count, data_len)` (supporting partial reads). Copies wrap-around ring slices into a temporary `kmalloc` staging buffer and invokes `copy_to_user(ubuf, kbuf, to_read)` **before** mutating `buf_head`/`data_len` so an invalid user buffer leaves the FIFO untouched (`-EFAULT`).
5. Advances `buf_head`, decrements `data_len`, updates `stat_bytes_read` and `*ppos`, and unlocks `dev_mutex`.

### `group_write()`
1. Handles `count == 0` -> `0` and `!ubuf` -> `-EFAULT`.
2. Acquires `dev_mutex` via `mutex_lock_interruptible(&dev_mutex)`.
3. Checks `space_avail = GROUP7_BUF_SIZE - data_len`. If `0` (buffer full), unlocks and returns `-ENOSPC`.
4. Computes `to_write = min(count, space_avail)` (supporting partial writes when fewer than `count` bytes remain). Copies user data via `copy_from_user()` into a staging buffer before updating `ring_buf` / `buf_tail` / `data_len` / `stat_bytes_written` / `*ppos`.
5. Unlocks `dev_mutex` and calls `wake_up_interruptible(&read_wq)` to wake any blocked readers.

### `group_ioctl()`
- Validates `_IOC_TYPE(cmd) == 'g'` (`-ENOTTY` otherwise).
- `GROUP7_IOC_CLEAR` (`_IO('g', 1)`): under `dev_mutex`, resets `buf_head = buf_tail = data_len = 0` and increments `stat_ioctl_clears`.
- `GROUP7_IOC_GET_COUNT` (`_IOR('g', 2, int)`): reads `data_len` under `dev_mutex` and copies it to user space via `copy_to_user()` (`-EFAULT` on bad pointer).

## 3. Device Permissions (`/dev/group7`)
`device_create()` creates `/dev/group7` with default `root:root` (`0600`) permissions. We intentionally do **not** make `/dev/group7` permanently world-writable (`0666`) in kernel code or `udev` rules, as that would let arbitrary unprivileged users intercept or flood the device.
- For testing, `tests/devtest.c` is run with `sudo /tmp/devtest`.
- If a dedicated non-root group (e.g., `plugdev` or `awais`) needs access without `sudo`, the clean production approach is a scoped `udev` rule in `/etc/udev/rules.d/99-group7.rules`:
  ```text
  KERNEL=="group7", SUBSYSTEM=="group7", GROUP="awais", MODE="0660"
  ```
  followed by `sudo udevadm control --reload-rules && sudo udevadm trigger`.

## 4. Kernel APIs Used and Why
- `alloc_chrdev_region()` / `cdev_add()` / `class_create(name)` / `device_create()`: Dynamically allocates a major number and auto-creates `/dev/group7` via `devtmpfs`/`udev`.
- `mutex_lock_interruptible()`: Serializes access to `ring_buf`, offsets, and statistics counters while remaining responsive to `Ctrl+C` (`-ERESTARTSYS`).
- `DECLARE_WAIT_QUEUE_HEAD()` / `wait_event_interruptible()` / `wake_up_interruptible()`: Blocks empty readers without busy-waiting and wakes them immediately on `write()`.
- `_IO()` / `_IOR()` (`<linux/ioctl.h>`): Standard type-safe ioctl command encoding.
- `proc_create()` + `struct proc_ops` + `single_open()`: Exposes `/proc/group7_stats` in Linux 6.12.

## 5. Five Likely Viva Questions & Answers
1. **What changed in `class_create()` in Linux 6.12 compared to Linux 5.x?**
   In Linux 6.4+, `class_create()` dropped the `struct module *owner` (`THIS_MODULE`) first argument and now takes only `class_create(const char *name)`.
2. **Why use `mutex_lock_interruptible()` instead of `mutex_lock()` or a `spinlock`?**
   `copy_to_user()` and `copy_from_user()` can page-fault and sleep, so a spinlock is illegal here. A mutex allows sleeping while holding the lock, and `mutex_lock_interruptible()` lets a waiting user process be interrupted cleanly by signals (`-ERESTARTSYS`) rather than hanging in `D` state.
3. **Why shouldn't `wait_event_interruptible()` be called while holding `dev_mutex`?**
   If a reader sleeps while holding `dev_mutex`, a writer trying to call `group_write()` would deadlock waiting for `dev_mutex` and could never wake the reader. Always release `dev_mutex` before sleeping.
4. **Why do you copy into a staging `kmalloc` buffer before mutating `ring_buf` and `data_len`?**
   If `copy_from_user()` or `copy_to_user()` faults midway and returns `-EFAULT`, the ring buffer's `buf_head`, `buf_tail`, and `data_len` remain completely intact and consistent.
5. **How would you change the buffer size from 4 KB to 8 KB and rebuild?**
   Update `#define GROUP7_BUF_SIZE 4096U` to `8192U` in `modules/group_dev/group_dev_ioctl.h` (and `tests/group_dev_ioctl.h`), rebuild the module (`make -C /lib/modules/$(uname -r)/build M=$PWD modules`), recompile `tests/devtest.c`, and run `sudo rmmod group_dev && sudo insmod group_dev.ko`. No kernel rebuild is required.
