# Viva Preparation Guide & File Cheat Sheet ? awaisos (Group 7)

**Student:** Muhammad Awais Khan | **Roll No:** 232398 | **Group:** 7 | **Kernel:** `6.12.90-G7-awaisos`

---

## Part A: File-by-File Cheat Sheet (Every File Changed or Added)

### Kernel Source Edits (`~/os_project/kernel/linux-6.12.90/`)
1. `init/main.c` ? Added 3 `printk(KERN_INFO ...)` banner lines in `start_kernel()` after `linux_banner` printing `awaisos`, `G=7`, `232398`.
2. `include/uapi/linux/awaisos_info.h` ? Shared UAPI header defining `struct awaisos_proc_info`, `struct awaisos_group_info`, and Group 7 constants (`7`, `232398`, `200`, `80`, `4`, `"awaisos"`, `"/dev/group7"`).
3. `kernel/awaisos_syscalls.c` ? Implements `SYSCALL_DEFINE1(awaisos_procinfo)`, `SYSCALL_DEFINE1(awaisos_groupinfo)`, and `SYSCALL_DEFINE2(awaisos_pidinfo)` with `rcu_read_lock()`, `get_task_struct()`, `put_task_struct()`, and `copy_to_user()`.
4. `kernel/Makefile` ? Added `obj-y += awaisos_syscalls.o` so the syscall object compiles into `vmlinux`.
5. `include/linux/syscalls.h` ? Declared `sys_awaisos_procinfo`, `sys_awaisos_groupinfo`, and `sys_awaisos_pidinfo` prototypes.
6. `arch/x86/entry/syscalls/syscall_64.tbl` ? Registered syscalls `463`, `464`, `465` (`common`).
7. `include/linux/sched/rt.h` ? Changed `RR_TIMESLICE` from `(100 * HZ / 1000)` to `(200 * HZ / 1000)`.
8. `.config` ? Set `CONFIG_LOCALVERSION="-G7-awaisos"`, disabled `CONFIG_LOCALVERSION_AUTO`, cleared `SYSTEM_TRUSTED_KEYS` / `SYSTEM_REVOCATION_KEYS`, enabled `DEBUG_INFO_NONE`.

### Loadable Modules & Tests (`~/os_project/repo/`)
9. `modules/schedinfo/schedinfo.c` & `Makefile` ? `/proc/schedinfo_g7` (`proc_ops`, `seq_file`, `for_each_process`, `0644` sysfs filter params `filter_policy`, `nice_min`, `nice_max`).
10. `modules/memstat/memstat.c` & `Makefile` ? `/proc/memstat_g7` (`si_meminfo`, `get_task_mm`/`mmput`, `mmap_read_lock`, `VMA_ITERATOR`/`for_each_vma`, `delayed_work` 80 MB threshold warning + dedup cache, `threshold_mb` param).
11. `modules/group_dev/group_dev.c`, `group_dev_ioctl.h`, `Makefile` ? `/dev/group7` (4 KB ring FIFO, `mutex_lock_interruptible`, `wait_event_interruptible`, `O_NONBLOCK`, `_IO`/`_IOR` ioctls, `/proc/group7_stats`).
12. `tests/{syscall_test.c, awaisos_info.h, schedtest.c, memtest.c, devtest.c, group_dev_ioctl.h}` ? User-space verification suites.

---

## Part B: "Modify and Rebuild" Drills (Exact Fast Commands)

### Drill 1: Change `/dev/group7` buffer size (4 KB -> 8 KB) ? *Module rebuild only*
```bash
# 1. Edit GROUP7_BUF_SIZE from 4096U to 8192U in:
#    ~/os_project/repo/modules/group_dev/group_dev_ioctl.h (and tests/group_dev_ioctl.h)
cd ~/os_project/repo/modules/group_dev
make -C /lib/modules/$(uname -r)/build M=$PWD modules
gcc -Wall -Wextra -Werror ~/os_project/repo/tests/devtest.c -o /tmp/devtest
sudo rmmod group_dev 2>/dev/null || true
sudo insmod ./group_dev.ko
sudo /tmp/devtest
```

### Drill 2: Change memory warning threshold (`80 MB` -> `100 MB`) ? *Runtime OR module rebuild*
```bash
# Instant runtime change (no rebuild):
echo 100 | sudo tee /sys/module/memstat/parameters/threshold_mb

# Permanent default change: edit DEFAULT_THRESH_MB in modules/memstat/memstat.c, then:
cd ~/os_project/repo/modules/memstat
make -C /lib/modules/$(uname -r)/build M=$PWD modules
sudo rmmod memstat 2>/dev/null || true
sudo insmod ./memstat.ko
```

### Drill 3: Change `SCHED_RR` time slice (`200 ms` -> `150 ms`) ? *Incremental kernel rebuild*
```bash
# 1. Edit include/linux/sched/rt.h -> #define RR_TIMESLICE (150 * HZ / 1000)
# 2. Do NOT run make clean! Run incremental build (~1-2 minutes):
cd ~/os_project/kernel/linux-6.12.90
make -j$(nproc)
sudo make modules_install && sudo make install && sudo update-grub
sudo reboot
```

### Drill 4: Add a field to `/proc/schedinfo_g7` (e.g., `PPID`) ? *Module rebuild only*
```bash
# 1. Edit schedinfo_show() in modules/schedinfo/schedinfo.c (add task_tgid_vnr(rcu_dereference(task->real_parent)))
cd ~/os_project/repo/modules/schedinfo
make -C /lib/modules/$(uname -r)/build M=$PWD modules
sudo rmmod schedinfo 2>/dev/null || true
sudo insmod ./schedinfo.ko && head -n 15 /proc/schedinfo_g7
```

### Drill 5: Add a field to `struct awaisos_proc_info` (syscall 463/465) ? *Incremental kernel rebuild*
```bash
# 1. Update struct awaisos_proc_info in include/uapi/linux/awaisos_info.h & tests/awaisos_info.h
# 2. Populate the field in fill_awaisos_proc_info() inside kernel/awaisos_syscalls.c
cd ~/os_project/kernel/linux-6.12.90
make -j$(nproc) && sudo make modules_install && sudo make install && sudo update-grub && sudo reboot
# After reboot: recompile tests/syscall_test.c
```

---

## Part C: 40 Viva Questions & Answers (10 per Area)

### Area 1: Kernel Build, Boot Banner & System Calls
1. **Why did you set `CONFIG_LOCALVERSION="-G7-awaisos"` instead of `EXTRAVERSION`?**
   `scripts/setlocalversion` appends `CONFIG_LOCALVERSION` directly after `6.12.90`; with `CONFIG_LOCALVERSION_AUTO` disabled and no `.git` inside the kernel tree, no `+` or `-dirty` suffix is added, and `Makefile` remains untouched.
2. **Where is the boot banner printed and why there?**
   In `init/main.c` inside `start_kernel()` right after `pr_notice("%s", linux_banner);`, ensuring it enters the kernel ring buffer before user space starts.
3. **Why did you pick syscall numbers `463`, `464`, `465`?**
   Inspecting `arch/x86/entry/syscalls/syscall_64.tbl` showed `462` (`mseal`) was the highest `common` syscall before the x32 reserved block (`512?547`).
4. **Why use `SYSCALL_DEFINE1` / `SYSCALL_DEFINE2` instead of a plain C function?**
   On x86_64 (`CONFIG_ARCH_HAS_SYSCALL_WRAPPER=y`), syscalls receive a `struct pt_regs *` and require `SYSCALL_DEFINEx` to generate `__x64_sys_*` wrappers and register-clearing stubs against speculative/CVE leaks.
5. **Why can't the kernel dereference a user pointer directly instead of `copy_to_user()`?**
   SMAP blocks kernel access to user pages, and user pointers can be unmapped, NULL, or swapped out; `copy_to_user()` validates `access_ok()` and catches faults safely via exception fixup tables, returning `-EFAULT`.
6. **Why must `memset(&kinfo, 0, sizeof(kinfo))` run before `copy_to_user()`?**
   To zero struct padding bytes so uninitialized kernel stack memory cannot leak to user space.
7. **Why do you call `get_task_struct(task)` in `awaisos_pidinfo`?**
   `find_task_by_vpid()` is only safe during `rcu_read_lock()`. Taking a reference via `get_task_struct()` keeps the `task_struct` alive after `rcu_read_unlock()`, and `put_task_struct()` releases it after reading fields.
8. **Why does `copy_to_user()` happen outside `rcu_read_lock()`?**
   `copy_to_user()` can page-fault and sleep; sleeping inside an RCU read-side critical section is forbidden.
9. **What is the difference between `task->pid` and `task_tgid_vnr(task)`?**
   In Linux kernel terminology, `task->pid` is the thread ID (TID), whereas `task->tgid` (`task_tgid_vnr`) is the POSIX process ID (PID) in the caller's PID namespace.
10. **What do `-EINVAL`, `-ESRCH`, and `-EFAULT` mean in `awaisos_pidinfo`?**
    `-EINVAL` (`22`): `pid <= 0`; `-ESRCH` (`3`): positive PID does not exist; `-EFAULT` (`14`): invalid/NULL user buffer pointer.

### Area 2: Scheduler & `/proc/schedinfo_g7`
11. **What is `RR_TIMESLICE` and why is it `(200 * HZ / 1000)`?**
    It is the `SCHED_RR` quantum in jiffies (`include/linux/sched/rt.h`). With `CONFIG_HZ=1000`, `200 * 1000 / 1000 = 200` jiffies = `200 ms`.
12. **How does `RR_TIMESLICE` connect to `/proc/sys/kernel/sched_rr_timeslice_ms`?**
    `kernel/sched/rt.c` initializes `sched_rr_timeslice = RR_TIMESLICE` and `sysctl_sched_rr_timeslice = (MSEC_PER_SEC * RR_TIMESLICE) / HZ`.
13. **Does changing `RR_TIMESLICE` affect normal desktop/CLI tasks (`SCHED_OTHER`)?**
    No. `RR_TIMESLICE` only governs `SCHED_RR` real-time tasks; normal tasks use CFS/EEVDF (`SCHED_NORMAL`).
14. **Why did `sched_rr_timeslice_ms` change from `100` to `200`, and what did `schedtest` show?**
    Equal-priority `SCHED_RR` workers pinned to CPU 0 saw uninterrupted burst lengths double from `~91?94 ms` (`12` switches) on stock to `~199.7?199.9 ms` (`8?10` switches) on `awaisos`.
15. **Why does `schedtest.c` pin workers to CPU 0 and keep the parent on CPU 1?**
    Pinning workers to CPU 0 forces contention on one core; keeping the parent on CPU 1 stops the first woken `SCHED_RR` worker from preempting the parent before it wakes the second worker.
16. **Why does `schedinfo.c` use `struct proc_ops` instead of `file_operations`?**
    Linux 5.6+ separated procfs handlers into `struct proc_ops` (`proc_open`, `proc_read`, `proc_lseek`, `proc_release`) to slim procfs inode memory.
17. **Why use `seq_file` (`single_open`, `seq_read`) for `/proc/schedinfo_g7`?**
    Process listings exceed one 4 KB page; `seq_file` handles multi-page buffering, partial reads, and seeks automatically.
18. **Why is `for_each_process(task)` wrapped in `rcu_read_lock()`?**
    The kernel's process list is RCU-protected; `rcu_read_lock()` prevents `task_struct` reclamation while traversing it.
19. **Why use `module_param_string` with a fixed char array instead of `charp`?**
    `module_param_string` updates a static buffer in place without `kfree`/`kmalloc` pointer swaps during concurrent `/proc/schedinfo_g7` reads.
20. **What is the difference between `nvcsw` and `nivcsw`?**
    `nvcsw` counts voluntary context switches (task slept/blocked for I/O or wait); `nivcsw` counts involuntary preemptions (time slice expired or higher-priority task preempted it).

### Area 3: Memory Monitor (`/proc/memstat_g7`)
21. **Why couldn't you iterate VMAs with `mm->mmap` and `vma->vm_next`?**
    Linux 6.1+ replaced the linked list of VMAs with a Maple Tree (`mm->mm_mt`); Linux 6.12 uses `VMA_ITERATOR(vmi, mm, 0)` and `for_each_vma(vmi, vma)`.
22. **Why do you call both `get_task_mm(task)` and `mmap_read_lock(mm)`?**
    `get_task_mm()` pins `mm->mm_users` so the `mm_struct` isn't freed; `mmap_read_lock()` takes `mm->mmap_lock` for reading so VMAs aren't modified mid-walk.
23. **Why did you use `find_get_pid()` + `get_pid_task()` instead of `find_task_by_vpid()`?**
    `find_task_by_vpid()` is not `EXPORT_SYMBOL`-exported to loadable modules in Linux 6.12, whereas `find_get_pid()`, `get_pid_task()`, and `put_pid()` are `EXPORT_SYMBOL_GPL`.
24. **How do kernel threads behave when queried in `/proc/memstat_g7`?**
    Kernel threads have `task->mm == NULL`, so `get_task_mm()` returns `NULL`; `memstat_show()` prints `"Address Space: None"` and releases `put_task_struct(task)` safely.
25. **Why does `memtest.c` touch every 4096-byte page after `mmap()`?**
    Demand paging only maps virtual addresses (`VmSize`) on `mmap()`; writing each page triggers minor faults (`min_flt`) that allocate physical frames and raise `RSS`.
26. **What is the difference between a minor fault (`min_flt`) and major fault (`maj_flt`)?**
    A minor fault resolves without disk I/O (e.g., first-touch anonymous page or COW); a major fault requires reading a page from backing storage/swap.
27. **Why do you check the 80 MB threshold both on query and in `delayed_work`?**
    On-query check catches spikes immediately when reading `/proc/memstat_g7`, while the `2*HZ` `delayed_work` scanner catches runaway processes even when nobody reads `/proc/memstat_g7`.
28. **Why didn't `mem_scan_handler()` call `get_task_mm()` + `mmput()` inside `rcu_read_lock()`?**
    `mmput()` can decrement `mm_users` to 0 and sleep tearing down page tables, which is illegal under RCU; `task_lock(task)` (spinlock) safely reads `get_mm_rss(task->mm)`.
29. **How do you prevent `dmesg` spam when a process stays above 80 MB?**
    A spinlock-protected 64-slot cache stores `(pid, start_time, threshold_mb)` so each process is warned once per threshold value.
30. **Why must `cancel_delayed_work_sync()` run before `proc_remove()` in `memstat_exit()`?**
    To ensure no background timer callback is running or re-arming itself after the module's text/data pages are unloaded.

### Area 4: Character Device Driver (`/dev/group7`)
31. **How did `class_create()` change in Linux 6.12?**
    Since Linux 6.4, `class_create()` takes only one argument (`class_create("group7")`); `THIS_MODULE` was removed.
32. **Why use `alloc_chrdev_region()` instead of a hardcoded major number?**
    Dynamic allocation avoids collisions with existing kernel device majors; `udev`/`devtmpfs` creates `/dev/group7` automatically from `device_create()`.
33. **Why use `mutex_lock_interruptible()` instead of `spin_lock()` or `mutex_lock()`?**
    `copy_to_user()`/`copy_from_user()` may sleep (illegal under spinlocks), and `_interruptible` lets blocked processes respond to `Ctrl+C` (`-ERESTARTSYS`).
34. **Why must `dev_mutex` be released before calling `wait_event_interruptible()`?**
    If a reader slept while holding `dev_mutex`, writers could never acquire `dev_mutex` to add data and wake the reader?causing an instant deadlock.
35. **Why copy data through a temporary `kmalloc` staging buffer before updating ring pointers?**
    If `copy_from_user()` or `copy_to_user()` fails with `-EFAULT`, `buf_head`, `buf_tail`, `data_len`, and stats remain completely consistent.
36. **How does `group_read()` handle `O_NONBLOCK` vs blocking mode?**
    When `data_len == 0`, `O_NONBLOCK` returns `-EAGAIN` immediately; blocking mode sleeps in `wait_event_interruptible(read_wq, READ_ONCE(data_len) > 0)` until `group_write()` calls `wake_up_interruptible()`.
37. **What happens when writing to a full 4096-byte buffer or partially full buffer?**
    If some space remains (`0 < avail < count`), `group_write()` writes `avail` bytes (partial write) and returns `avail`; if `avail == 0`, it returns `-ENOSPC`.
38. **How are `GROUP7_IOC_CLEAR` and `GROUP7_IOC_GET_COUNT` encoded?**
    Using `_IO('g', 1)` (no argument) and `_IOR('g', 2, int)` (kernel writes an `int` to user space) in `group_dev_ioctl.h`.
39. **Why is `/dev/group7` kept `0600` (`root:root`) instead of `0666`?**
    Making a kernel IPC buffer world-writable (`0666`) lets unprivileged users inject or drain data; tests run via `sudo` or a scoped `udev` rule restricting `MODE="0660"` to an authorized group.
40. **In what order must `group_dev_exit()` free resources and why?**
    Exact reverse of `init`: `proc_remove` -> `device_destroy` -> `class_destroy` -> `cdev_del` -> `unregister_chrdev_region` -> `kfree(ring_buf)` so no user can open `/dev/group7` after its buffer or `cdev` is freed.
