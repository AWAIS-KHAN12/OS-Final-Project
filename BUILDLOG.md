# Build Log

## Phase 0: Environment Check & Setup
1. **Host & VM Provisioning**:
   - Host OS: Windows 10 Pro (7.86 GB RAM, 4 logical processors, 50.51 GB free on `C:\`).
   - Created VMware Workstation VM `ubuntu-awaisos` (`Ubuntu 24.04.5 LTS`, 4 vCPUs, 4096 MB RAM, 4 GB swapfile, 60 GB thin-provisioned VMDK).
   - *Note*: Host has 7.86 GB RAM total, so VM was allocated 4 GB RAM + 4 GB `/swapfile` (warned user).
2. **Dependency Installation**:
   - Command: `sudo apt-get update && sudo apt-get install -y build-essential libncurses-dev bison flex libssl-dev libelf-dev bc dwarves git wget xz-utils fakeroot tmux`
   - Result: Succeeded with no errors.
3. **Kernel Source Verification**:
   - Verified `linux-6.12.90.tar.xz` exists on `cdn.kernel.org` (`sha256sums.asc`).
4. **Git Repository Setup**:
   - Initialized `~/os_project/repo` with `main` and branches `member1-syscalls`, `member2-scheduler`, `member3-memory`, `member4-device`.
   - Verified `linux-6.12.90.tar.xz` SHA-256 against `sha256sums.asc`: `OK`.
   - Extracted working tree `~/os_project/kernel/linux-6.12.90` and read-only pristine tree `~/os_project/kernel/linux-6.12.90-pristine` (`chmod -R a-w`).
5. **Stock Kernel Baseline**:
   - Saved `uname -r` (`6.8.0-155-generic`) and `/proc/sys/kernel/sched_rr_timeslice_ms` (`100`) to `~/os_project/logs/baseline_stock_kernel.txt`.

## Phase 3: Memory Monitor Module `/proc/memstat_g7` (`member3-memory`)
1. **Header & Export Checks**:
   - Verified `VMA_ITERATOR` / `for_each_vma` in `include/linux/mm.h` & `mm_types.h`, `mmap_read_lock` in `mmap_lock.h`, and `EXPORT_SYMBOL_GPL` for `find_get_pid`/`get_pid_task`/`get_task_mm`/`mmput`.
2. **Module & Test Build**:
   - Built `modules/memstat/memstat.ko` cleanly against stock headers and `tests/memtest.c` with `gcc -Wall -Wextra -Werror`.
3. **Verification**:
   - Verified `/proc/memstat_g7` with empty selection, kernel thread (`PID=2 kthreadd`), nonexistent PID (`999999`), invalid PID (`-5` -> `EINVAL`), `memtest` crossing `80 MB` (`RSS=97 MB`, `24661` minor faults, 23 VMAs listed), once-per-process `KERN_WARNING` in `dmesg`, and runtime `threshold_mb` tuning (`80` -> `64`).
