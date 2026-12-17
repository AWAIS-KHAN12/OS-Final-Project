# Member 1 Documentation: Kernel Version, Boot Banner, and System Calls

## 1. Purpose
This area establishes the custom kernel identity (`6.12.90-G7-awaisos`), prints a boot-time banner in the kernel ring buffer (`dmesg`) containing the OS name (`awaisos`), group (`G=7`), and roll number (`232398`), and adds three custom `x86_64` system calls:
- **Syscall 463 (`awaisos_procinfo`)**: Returns information about the calling process (`pid`, `ppid`, `uid`, `comm`, `nice`, `num_threads`, `start_time_ns`).
- **Syscall 464 (`awaisos_groupinfo`)**: Returns Group 7 metadata (`G=7`, `awaisos`, `232398`, `200 ms`, `80 MB`, `4 KB`, `/dev/group7`).
- **Syscall 465 (`awaisos_pidinfo` ? Bonus)**: Looks up an arbitrary process by PID with proper RCU/reference-count safety and returns `-EINVAL` on non-positive PIDs, `-ESRCH` if not found, and `-EFAULT` on invalid user pointers.

## 2. Version String Strategy (`CONFIG_LOCALVERSION` vs `EXTRAVERSION`)
I chose **`CONFIG_LOCALVERSION="-G7-awaisos"`** (with `CONFIG_LOCALVERSION_AUTO` disabled) instead of editing `EXTRAVERSION` in the top-level `Makefile`.
- **Why**: `scripts/setlocalversion` concatenates `${KERNELVERSION}${file_localversion}${config_localversion}${LOCALVERSION}${scm_version}`. Because the source tree was extracted from a kernel.org tarball (not a git repo), `scm_version` does not append a git hash or `-dirty`, and keeping `CONFIG_LOCALVERSION_AUTO` off avoids appending `+` when `LOCALVERSION` is unset. Using `.config` keeps `Makefile` clean and matches Ubuntu/Debian kernel packaging conventions.

## 3. Line-by-Line Walkthrough of Key Functions

### A. Boot Banner (`init/main.c` in `start_kernel()`)
Right after `pr_notice("%s", linux_banner);`, three `printk(KERN_INFO ...)` lines emit the `awaisos` banner, including `OS=awaisos | Group G=7 | Roll No=232398 | Student=Muhammad Awais Khan`. Placing it immediately after `linux_banner` guarantees it is recorded in `dmesg` on every boot before user space starts.

### B. `fill_awaisos_proc_info()` (`kernel/awaisos_syscalls.c`)
1. `memset(kinfo, 0, sizeof(*kinfo));` ? zeroes all padding and fields so no uninitialized kernel stack bytes leak to user space.
2. `get_task_comm(kinfo->comm, task);` ? copies `task->comm` safely (internally acquires `task_lock(task)`, zero-pads to `TASK_COMM_LEN = 16`).
3. `rcu_read_lock();` ? enters an RCU read-side critical section before dereferencing `task->real_parent` and reading task credentials/signal pointers.
4. `kinfo->pid = task_tgid_vnr(task);` ? extracts the user-space PID (thread group ID in the current PID namespace).
5. `parent = rcu_dereference(task->real_parent);` and `kinfo->ppid = parent ? task_tgid_vnr(parent) : 0;` ? safely reads parent TGID.
6. `kinfo->uid = from_kuid_munged(current_user_ns(), task_uid(task));` ? converts kernel `kuid_t` to numeric UID in the caller's user namespace.
7. `kinfo->nice = task_nice(task);` ? converts internal static priority to POSIX nice value (`-20` to `+19`).
8. `kinfo->num_threads = task->signal ? get_nr_threads(task) : 0;` ? reads thread count in the thread group.
9. `kinfo->start_time_ns = task->start_time;` ? records monotonic start time in nanoseconds.
10. `rcu_read_unlock();` ? exits RCU read-side critical section before any sleeping operation.

### C. `SYSCALL_DEFINE1(awaisos_procinfo, ...)` & `SYSCALL_DEFINE1(awaisos_groupinfo, ...)`
1. Check `if (!info) return -EFAULT;` for fast rejection of NULL pointers.
2. Populate local kernel struct (`kinfo` or `ginfo` zeroed with `memset`).
3. Copy to user space with `copy_to_user(info, &kinfo, sizeof(kinfo))`; if non-zero bytes remain uncopied, return `-EFAULT`.

### D. `SYSCALL_DEFINE2(awaisos_pidinfo, pid_t, pid, ...)`
1. `if (pid <= 0) return -EINVAL;` ? rejects invalid/non-positive PIDs.
2. `if (!info) return -EFAULT;` ? rejects NULL user pointers before lookup.
3. Under `rcu_read_lock()`, call `find_task_by_vpid(pid)`. If `NULL`, unlock RCU and return `-ESRCH`.
4. Call `get_task_struct(task);` while still inside RCU so the `task_struct` cannot be freed after `rcu_read_unlock()`.
5. Call `fill_awaisos_proc_info(task, &kinfo);` (which acquires `task_lock` inside `get_task_comm()`), then release the reference via `put_task_struct(task);`.
6. Copy `kinfo` to user space with `copy_to_user()` (outside all locks/RCU since `copy_to_user()` may fault/sleep).

## 4. Kernel APIs Used and Why
- `SYSCALL_DEFINEx`: Generates the `x86_64` `pt_regs` syscall wrapper (`__x64_sys_*`) required in Linux 6.12 (`CONFIG_ARCH_HAS_SYSCALL_WRAPPER=y`).
- `copy_to_user()`: Safely copies kernel structs across the user/kernel boundary with SMAP/page-fault handling.
- `rcu_read_lock()` / `rcu_dereference()` / `rcu_read_unlock()`: Required by Linux 6.12 for lockless lookup via `find_task_by_vpid()` and reading `task->real_parent`.
- `get_task_struct()` / `put_task_struct()`: Holds a strong reference on `task_struct` across `get_task_comm()` and prevents use-after-free if the target process exits concurrently.
- `strscpy_pad()`: Safely copies and NUL-pads fixed-size strings without leaking stack bytes.

## 5. Five Likely Viva Questions & Answers
1. **Why do we use `copy_to_user()` instead of `memcpy()`?**
   User pointers may be unmapped, swapped out, or invalid/malicious, and SMAP prevents direct kernel dereference of user addresses. `copy_to_user()` checks access permissions (`access_ok`) and uses exception-table fixups so an invalid address returns `-EFAULT` instead of panicking the kernel.
2. **Why must `copy_to_user()` be called *after* `rcu_read_unlock()`, never inside it?**
   `copy_to_user()` can trigger a page fault and sleep (e.g., to page in memory). Sleeping inside an RCU read-side critical section is illegal in the Linux kernel (`scheduling while atomic` / RCU stall).
3. **Why did you take `get_task_struct(task)` in `awaisos_pidinfo`?**
   `find_task_by_vpid()` only guarantees the `task_struct` stays alive during `rcu_read_lock()`. Calling `get_task_struct()` increments its usage counter so `task` remains valid after `rcu_read_unlock()` while we read its fields, and `put_task_struct()` releases it afterward.
4. **Why is `memset(..., 0, sizeof(...))` needed before `copy_to_user()`?**
   C structs can contain alignment padding bytes between fields. Without zeroing the kernel stack struct first, those padding bytes would leak uninitialized kernel stack data to user space.
5. **How would you add a new field (e.g., voluntary context switches) or change a syscall constant and rebuild?**
   Add the field to `struct awaisos_proc_info` in `include/uapi/linux/awaisos_info.h` (and `tests/awaisos_info.h`), populate it in `fill_awaisos_proc_info()` inside `kernel/awaisos_syscalls.c`, and run an incremental kernel build from `~/os_project/kernel/linux-6.12.90` (`make -j$(nproc)`, `sudo make modules_install`, `sudo make install`, `sudo update-grub`, reboot), then recompile `tests/syscall_test.c`.
