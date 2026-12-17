# Member 2 Documentation: Scheduler Modification & `/proc/schedinfo_g7`

## 1. Purpose
This module customizes the real-time round-robin (`SCHED_RR`) time slice for Group 7 (`awaisos`, Roll No: `232398`) to **`200 ms`** (`((7 mod 4) + 1) * 50 = 200 ms`), exposes a procfs process-scheduler inspector at `/proc/schedinfo_g7` with runtime sysfs filters (`filter_policy`, `nice_min`, `nice_max`), and provides `tests/schedtest.c` to benchmark CFS nice weights, strict RT priorities, and `SCHED_RR` time-slice preemption.

## 2. How `RR_TIMESLICE` and `/proc/sys/kernel/sched_rr_timeslice_ms` Relate
In `include/linux/sched/rt.h`, `RR_TIMESLICE` is a compile-time macro expressed in **jiffies**:
```c
#define RR_TIMESLICE		(200 * HZ / 1000)
```
In `kernel/sched/rt.c`:
1. `int sched_rr_timeslice = RR_TIMESLICE;` initializes the live jiffies quantum used by `task_tick_rt()` / `get_rr_interval_rt()` when replenishing a `SCHED_RR` task's time slice.
2. `static int sysctl_sched_rr_timeslice = (MSEC_PER_SEC * RR_TIMESLICE) / HZ;` converts `RR_TIMESLICE` back into milliseconds to initialize `/proc/sys/kernel/sched_rr_timeslice_ms`.
Because `200 * HZ / 1000` is an exact integer for standard `HZ` values (`100`, `250`, `300`, `1000`), `/proc/sys/kernel/sched_rr_timeslice_ms` reads `200` on boot. Writing a new integer to that sysctl at runtime updates `sched_rr_timeslice` via `sched_rr_handler()`.

## 3. Line-by-Line Walkthrough of `modules/schedinfo/schedinfo.c`

### Module Parameters (`filter_policy`, `nice_min`, `nice_max`)
- `module_param_string(filter_policy, filter_policy, sizeof(filter_policy), 0644);` exposes `/sys/module/schedinfo/parameters/filter_policy` as a fixed-size char buffer (avoiding `charp` pointer reallocation races on concurrent reads).
- `module_param(nice_min, int, 0644);` and `module_param(nice_max, int, 0644);` expose integer bounds under `/sys/module/schedinfo/parameters/` with mode `0644` (world-readable, root-writable).

### `policy_to_str(unsigned int policy)`
Maps Linux 6.12 scheduling policy constants (`SCHED_NORMAL`, `SCHED_FIFO`, `SCHED_RR`, `SCHED_BATCH`, `SCHED_IDLE`, `SCHED_DEADLINE`, and `SCHED_EXT` guarded by `#ifdef SCHED_EXT` for compatibility across kernels) to readable labels.

### `policy_matches_filter(const char *pol_str)`
Copies `filter_policy` onto a stack buffer, strips trailing `\n`/whitespace (so `echo RR | sudo tee /sys/module/schedinfo/parameters/filter_policy` matches cleanly), treats empty or `"ALL"` as wildcard, and compares case-insensitively with `strcasecmp()`.

### `schedinfo_show(struct seq_file *m, void *v)`
1. Trims `filter_policy` for display and prints the Group 7 header (`awaisos`, `G=7`, `Roll=232398`) and active filters.
2. Acquires `rcu_read_lock()` to protect the kernel's global task list.
3. Iterates every process via `for_each_process(task)`.
4. Reads `task_nice(task)` and `READ_ONCE(task->policy)`, increments `total`, and skips processes outside `[nice_min, nice_max]` or not matching `filter_policy`.
5. Prints `task_tgid_vnr(task)`, `task->comm`, `nice_val`, `pol_str`, `READ_ONCE(task->nvcsw)`, and `READ_ONCE(task->nivcsw)` using `seq_printf()`.
6. Releases `rcu_read_unlock()` and prints the `Shown / Total` footer.

### `schedinfo_init()` and `schedinfo_exit()`
- `proc_create("schedinfo_g7", 0444, NULL, &schedinfo_proc_ops)` creates `/proc/schedinfo_g7` using Linux 6.12's `struct proc_ops` (with `single_open`, `seq_read`, `seq_lseek`, `single_release`).
- `proc_remove(schedinfo_entry)` removes `/proc/schedinfo_g7` safely on `rmmod`.

## 4. Kernel APIs Used and Why
- `struct proc_ops` (`<linux/proc_fs.h>`): Replaces legacy `file_operations` for procfs entries since Linux 5.6+.
- `single_open()` / `seq_read()` / `seq_lseek()` / `single_release()` (`<linux/seq_file.h>`): Handles arbitrarily large process tables without fixed 4 KB `read()` buffer overflow.
- `for_each_process()` + `rcu_read_lock()` / `rcu_read_unlock()`: Safely traverses `init_task` process list without taking `tasklist_lock`.
- `READ_ONCE()` & `task_tgid_vnr()` & `task_nice()`: Avoids compiler tearing on `nvcsw`/`nivcsw`/`policy` and respects PID namespaces.
- `module_param_string()` / `module_param()`: Exposes `0644` runtime tuning knobs in `/sys/module/schedinfo/parameters/`.

## 5. Five Likely Viva Questions & Answers
1. **Why is `RR_TIMESLICE` expressed as `(200 * HZ / 1000)` instead of `200`?**
   Kernel scheduler ticks operate in **jiffies**, not milliseconds, and `HZ` (timer ticks per second, e.g. `250` or `1000`) depends on `.config`. Multiplying by `HZ / 1000` converts milliseconds to jiffies portably.
2. **Why did `proc_ops` replace `file_operations` for `/proc` files?**
   `struct proc_ops` removes unused VFS fields (such as `owner`, `flush`, `fsync`) from procfs entries, saving memory per `/proc` node and preventing dangling module-owner references.
3. **Why does `schedtest.c` pin all workers to CPU 0?**
   On a 4-vCPU VM, 2 or 3 CPU-bound processes would otherwise run in parallel on separate cores and each receive ~100% of one core, hiding nice-value ratios and `SCHED_RR` preemption/time-slicing. Pinning to CPU 0 forces contention on one CPU.
4. **In `schedtest.c`, why did equal-priority `SCHED_RR` workers switch roughly every 100 ms on stock vs 200 ms on `awaisos`?**
   `SCHED_RR` lets the running RT task keep CPU 0 until either it blocks, a higher-priority RT task wakes up, or its `RR_TIMESLICE` jiffies budget expires, at which point `task_tick_rt()` moves it to the back of its priority runqueue and sets `need_resched`.
5. **How would you change the `SCHED_RR` time slice to 300 ms and rebuild?**
   Edit `include/linux/sched/rt.h` to `#define RR_TIMESLICE (300 * HZ / 1000)`. Since `kernel/sched/rt.c` includes `rt.h`, run an incremental kernel build from `~/os_project/kernel/linux-6.12.90` (`make -j$(nproc)`, `sudo make modules_install`, `sudo make install`, `sudo update-grub`, reboot). Out-of-tree modules do not need changes unless kernel version changed (`uname -r`).
