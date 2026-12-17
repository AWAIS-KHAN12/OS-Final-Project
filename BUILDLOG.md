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

## Phase 4: Character Device Driver `/dev/group7` (`member4-device`)
1. **Header Verification**:
   - Confirmed one-argument `class_create(const char *name)` in `include/linux/device/class.h` and `wait_event_interruptible()` in `include/linux/wait.h`.
2. **Module & Test Build**:
   - Built `modules/group_dev/group_dev.ko` cleanly against stock headers.
   - *Fix applied*: Wrapped `NULL` pointer in `const void * volatile bad_ptr = NULL;` in `tests/devtest.c` to satisfy `-Werror=nonnull` while still exercising kernel `-EFAULT`.
3. **Verification**:
   - Loaded `group_dev.ko` (`insmod`) -> verified `/dev/group7` (`240, 0`) and `/proc/group7_stats`.
   - `sudo /tmp/devtest`: 0 failures across `IOCTL CLEAR/GET_COUNT`, `O_NONBLOCK` (`EAGAIN`), concurrent 2-writer test (`W1=40/40`, `W2=40/40`, 1120 bytes, 0 corruptions), partial write/read, full-buffer (`ENOSPC`), `EFAULT`, and blocking-read wakeup. Unloaded cleanly (`rmmod`).
