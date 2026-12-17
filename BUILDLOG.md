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

## Phase 1: Kernel Version, Boot Banner & System Calls (`member1-syscalls`)
1. **Kernel Source Edits**:
   - Added `include/uapi/linux/awaisos_info.h` (shared UAPI header).
   - Added `kernel/awaisos_syscalls.c` (`awaisos_procinfo`=463, `awaisos_groupinfo`=464, `awaisos_pidinfo`=465).
   - Registered syscalls in `arch/x86/entry/syscalls/syscall_64.tbl`, `include/linux/syscalls.h`, and `kernel/Makefile`.
   - Added `awaisos` boot banner (`OS=awaisos`, `G=7`, `232398`) to `init/main.c` in `start_kernel()`.
2. **Test Compilation**:
   - Command: `gcc -Wall -Wextra -Werror tests/syscall_test.c -o /tmp/syscall_test`
   - Result: Compiled with zero warnings/errors. (Live syscall tests run in Phase 6 after booting `6.12.90-G7-awaisos`.)

## Phase 2: Scheduler Modification & `/proc/schedinfo_g7` (`member2-scheduler`)
1. **Kernel Scheduler Edit**:
   - Modified `include/linux/sched/rt.h`: `RR_TIMESLICE` changed from `(100 * HZ / 1000)` to `(200 * HZ / 1000)`.
   - Saved diff to `kernel_changes/member2_scheduler.patch`.
2. **Kernel Module (`modules/schedinfo/schedinfo.c`)**:
   - Built against stock `6.8.0-155-generic` headers cleanly; verified `/proc/schedinfo_g7`, runtime `filter_policy=RR`, and `nice_min=0` via `/sys/module/schedinfo/parameters/`.
   - *Fix applied*: Trimmed trailing `\n` from `filter_policy` when echoed via `tee` to sysfs.
3. **Scheduler Benchmark (`tests/schedtest.c`)**:
   - *Issue*: Initially, when parent shared CPU 0 with `SCHED_RR` children, the first child preempted the parent before the second child received its start message.
   - *Fix*: Pinned parent to CPU 1 while workers contended on CPU 0 with a shared `CLOCK_MONOTONIC` deadline.
   - Recorded stock-kernel baseline (`100 ms` RR slice: `AvgBurstMs` ~91-94 ms, `NIVCSW` = 12 per worker in 2.4s) to `~/os_project/logs/baseline_stock_kernel.txt`.

## Phase 3: Memory Monitor Module `/proc/memstat_g7` (`member3-memory`)
1. **Header & Export Checks**:
   - Verified `VMA_ITERATOR` / `for_each_vma` in `include/linux/mm.h` & `mm_types.h`, `mmap_read_lock` in `mmap_lock.h`, and `EXPORT_SYMBOL_GPL` for `find_get_pid`/`get_pid_task`/`get_task_mm`/`mmput`.
2. **Module & Test Build**:
   - Built `modules/memstat/memstat.ko` cleanly against stock headers and `tests/memtest.c` with `gcc -Wall -Wextra -Werror`.
3. **Verification**:
   - Verified `/proc/memstat_g7` with empty selection, kernel thread (`PID=2 kthreadd`), nonexistent PID (`999999`), invalid PID (`-5` -> `EINVAL`), `memtest` crossing `80 MB` (`RSS=97 MB`, `24661` minor faults, 23 VMAs listed), once-per-process `KERN_WARNING` in `dmesg`, and runtime `threshold_mb` tuning (`80` -> `64`).

## Phase 4: Character Device Driver `/dev/group7` (`member4-device`)
1. **Header Verification**:
   - Confirmed one-argument `class_create(const char *name)` in `include/linux/device/class.h` and `wait_event_interruptible()` in `include/linux/wait.h`.
2. **Module & Test Build**:
   - Built `modules/group_dev/group_dev.ko` cleanly against stock headers.
   - *Fix applied*: Wrapped `NULL` pointer in `const void * volatile bad_ptr = NULL;` in `tests/devtest.c` to satisfy `-Werror=nonnull` while still exercising kernel `-EFAULT`.
3. **Verification**:
   - Loaded `group_dev.ko` (`insmod`) -> verified `/dev/group7` (`240, 0`) and `/proc/group7_stats`.
   - `sudo /tmp/devtest`: 0 failures across `IOCTL CLEAR/GET_COUNT`, `O_NONBLOCK` (`EAGAIN`), concurrent 2-writer test (`W1=40/40`, `W2=40/40`, 1120 bytes, 0 corruptions), partial write/read, full-buffer (`ENOSPC`), `EFAULT`, and blocking-read wakeup. Unloaded cleanly (`rmmod`).

## Phase 5: Kernel Build, Installation & Boot Verification
1. **Configuration**:
   - `cp /boot/config-$(uname -r) .config && yes "" | make localmodconfig`
   - Disabled `SYSTEM_TRUSTED_KEYS`, `SYSTEM_REVOCATION_KEYS`, `DEBUG_INFO_BTF`, `DEBUG_INFO_DWARF5` (`DEBUG_INFO_NONE=y`), set `CONFIG_LOCALVERSION="-G7-awaisos"` (`CONFIG_LOCALVERSION_AUTO` disabled), ran `make olddefconfig && make syncconfig`.
   - *Note*: `make kernelrelease` only shows `6.12.90-G7-awaisos` after `make syncconfig` updates `include/config/auto.conf`.
2. **Build & Install**:
   - `make -j4` completed cleanly (`DONE:0`, `bzImage` = 13 MB), logged to `~/os_project/logs/build.log`.
   - Created VMware snapshot `pre-kernel-install`, ran `sudo make modules_install && sudo make install`.
   - Updated `/etc/default/grub` and `/etc/default/grub.d/50-cloudimg-settings.cfg` (`GRUB_TIMEOUT_STYLE=menu`, `GRUB_TIMEOUT=5`) and ran `sudo update-grub`.
3. **Reboot & Module Rebuild**:
   - Verified `uname -r` = `6.12.90-G7-awaisos`, `dmesg` banner (`OS=awaisos | Group G=7 | Roll No=232398`), and `/proc/sys/kernel/sched_rr_timeslice_ms` = `200`.
   - Built `schedinfo.ko`, `memstat.ko`, and `group_dev.ko` against `/lib/modules/6.12.90-G7-awaisos/build`.

## Phase 6: Full System Testing & Stability Cycling
- Compiled all 4 test programs with `gcc -Wall -Wextra -Werror` and executed all required + bonus tests on `6.12.90-G7-awaisos`.
- Verified `SCHED_RR` equal-priority `AvgBurstMs` doubled from `~91-94 ms` (stock `100 ms`) to `~199.7-199.9 ms` (`200 ms`).
- Executed 3? `insmod`/`rmmod` cycles per module (`0 Oops / BUG / Call Trace` in `dmesg`); saved full 359-line output to `~/os_project/logs/test_log.txt`.

## Phase 7: Patch Generation & Artifacts
- Generated clean `group7.patch` (7 kernel source files, 242 lines) and verified `patch -p1 --dry-run` against `linux-6.12.90-pristine`.
- Merged all 4 member branches into `main` with `--no-ff`.

## Phases 8 & 9: Report PDF & Viva/Demo Preparation
- Generated `docs/G7_awaisos_Report.html` and rendered `docs/G7_awaisos_Report.pdf` (505,188 bytes) with inline SVG flow diagrams and all 8 screenshot placeholders.
- Added `docs/G7_awaisos_Report.pdf` into `~/os_project/G7_Linux_Project.zip` (13,396,164 bytes).
- Created `docs/DEMO_SCRIPT.md` (<= 3-minute recording script) and `docs/VIVA_PREP.md` (40 viva Q&As, 5 rebuild drills, and file cheat sheet).
