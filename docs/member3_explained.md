# Member 3 Documentation: Memory Monitor (`/proc/memstat_g7`) & Threshold Warning

## 1. Purpose
This module implements `/proc/memstat_g7` to report system-wide RAM usage (`si_meminfo`) and per-process virtual memory, resident set size (RSS), VMA count (`map_count`), page faults (`min_flt`, `maj_flt`), and every VMA mapping via Linux `6.12`'s maple-tree `VMA_ITERATOR` API. It enforces Group 7's **`80 MB`** (`64 + 8 * (7 mod 5) = 80 MB`) per-process RSS threshold via a tunable `threshold_mb` module parameter and logs a once-per-process `KERN_WARNING` in `dmesg` without log spam.

## 2. Where and How the Threshold Check Happens
The threshold check (`maybe_warn_rss()`) runs in two places:
1. **On query (`memstat_show`)**: Immediately checks the selected process's RSS while holding `mmap_read_lock(mm)`.
2. **Periodic background scanner (`delayed_work` every `2 * HZ`)**: `mem_scan_handler()` scans all user processes under `rcu_read_lock()` (using `task_lock(task)` to safely read `get_mm_rss(task->mm)` without calling `mmput()` inside RCU), so any process exceeding `threshold_mb` triggers a warning even if `/proc/memstat_g7` is not currently being read.
- **Anti-spam mechanism**: `warned_cache[64]` (protected by `warn_lock` spinlock) records `(pid, start_time, threshold_mb)` tuples so each process instance is warned **once** at a given threshold. Changing `threshold_mb` via `/sys/module/memstat/parameters/threshold_mb` uses the new value immediately.

## 3. Line-by-Line Walkthrough of `modules/memstat/memstat.c`

### `memstat_write()`
1. Rejects empty or oversized inputs (`count == 0 || count > 32`) with `-EINVAL`.
2. Parses the PID safely from user space using `kstrtoint_from_user(ubuf, count, 10, &pid_val)`.
3. Rejects `pid_val <= 0` with `-EINVAL`.
4. Stores `selected_pid` under `pid_sel_lock` mutex.

### `memstat_show()`
1. Calls `si_meminfo(&si)` and `si_mem_available()` to compute total, free, and available RAM in MB/KB.
2. Reads `selected_pid` under `pid_sel_lock`. If `<= 0`, prints usage instructions.
3. Looks up the target task using exported module APIs: `find_get_pid(target_pid)` -> `get_pid_task(pid_struct, PIDTYPE_PID)` -> `put_pid(pid_struct)`. If missing, prints a clean "not found" message instead of failing.
4. Prints `min_flt` and `maj_flt` via `READ_ONCE()`.
5. Acquires `mm = get_task_mm(task)`. If `NULL` (e.g., `kthreadd` or kernel threads), prints `"None (kernel thread or exiting task)"`, calls `put_task_struct(task)`, and returns cleanly.
6. Calls `mmap_read_lock(mm)`, reads `mm->total_vm`, `get_mm_rss(mm)`, and `mm->map_count`, runs `maybe_warn_rss()`, and iterates all VMAs using Linux 6.12's:
   ```c
   VMA_ITERATOR(vmi, mm, 0);
   for_each_vma(vmi, vma) { ... }
   ```
   formatting `vm_start`, `vm_end`, size in KB, and `r`/`w`/`x`/`s|p` flags from `vm_flags`.
7. Releases locks in exact reverse order: `mmap_read_unlock(mm)` -> `mmput(mm)` -> `put_task_struct(task)`.

### `memstat_init()` & `memstat_exit()`
- Registers `/proc/memstat_g7` (`0666`) with `proc_create()` and `struct proc_ops`, and schedules `mem_scan_work`.
- On `rmmod`, calls `cancel_delayed_work_sync(&mem_scan_work)` *before* `proc_remove(memstat_entry)` so no work callback runs after module unload.

## 4. Kernel APIs Used and Why
- `VMA_ITERATOR()` / `for_each_vma()` (`<linux/mm.h>`, `<linux/mm_types.h>`): Linux 6.12 stores VMAs in a Maple Tree (`mm->mm_mt`); the legacy `mm->mmap` / `vm_next` linked list was removed in 6.1+.
- `mmap_read_lock()` / `mmap_read_unlock()` (`<linux/mmap_lock.h>`): Protects `mm->mm_mt`, `total_vm`, and `map_count` against concurrent `mmap`/`munmap` calls.
- `get_task_mm()` / `mmput()`: Safely pins `mm_struct` so it cannot be freed by `exit_mm()` while we inspect it.
- `find_get_pid()` / `get_pid_task()` / `put_pid()`: Exported module-safe PID lookup APIs (`find_task_by_vpid` is not exported to modules).
- `si_meminfo()` / `get_mm_rss()`: Kernel-internal RAM and resident page counters.
- `INIT_DELAYED_WORK()` / `schedule_delayed_work()` / `cancel_delayed_work_sync()`: Periodic background threshold monitoring with safe teardown.

## 5. Five Likely Viva Questions & Answers
1. **Why couldn't we use `vma->vm_next` and `mm->mmap` in Linux 6.12?**
   Starting in Linux 6.1, the per-process VMA linked list (`mmap`/`vm_next`) was replaced by a Maple Tree (`mm_mt`) for O(log N) lockless/RCU-friendly lookup. In 6.12 you must use `VMA_ITERATOR(vmi, mm, 0)` and `for_each_vma(vmi, vma)` while holding `mmap_read_lock(mm)`.
2. **Why do we need both `get_task_mm(task)` and `mmap_read_lock(mm)`?**
   `get_task_mm()` increments `mm->mm_users` so the `mm_struct` itself is not destroyed if the process exits. `mmap_read_lock()` takes the `rw_semaphore` (`mm->mmap_lock`) so concurrent `mmap()`/`munmap()` threads in that process cannot mutate the VMA maple tree while we walk it.
3. **Why does `memtest.c` touch every 4096-byte page after `mmap()`?**
   Linux uses demand paging: `mmap(MAP_ANONYMOUS)` only creates a VMA and raises `VmSize` (virtual memory). Writing one byte per page triggers minor page faults (`min_flt`) that allocate physical frames and raise `RSS`.
4. **Why did `mem_scan_handler()` use `task_lock(task)` instead of calling `get_task_mm()` + `mmput()` inside `rcu_read_lock()`?**
   `mmput()` can drop `mm_users` to zero and sleep while tearing down page tables, which is illegal inside `rcu_read_lock()`. Holding `task_lock(task)` (a spinlock) lets us safely check `task->mm` and read `get_mm_rss(task->mm)` without sleeping.
5. **How would you change the 80 MB threshold and rebuild?**
   - **Temporary/runtime**: `echo 120 | sudo tee /sys/module/memstat/parameters/threshold_mb` (no rebuild required), or `sudo insmod memstat.ko threshold_mb=120`.
   - **Permanent default**: Edit `#define DEFAULT_THRESH_MB 80U` in `modules/memstat/memstat.c`, then rebuild only the module (`make -C /lib/modules/$(uname -r)/build M=$PWD modules`, `sudo rmmod memstat && sudo insmod memstat.ko`). No kernel rebuild is needed.
