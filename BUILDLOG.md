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
