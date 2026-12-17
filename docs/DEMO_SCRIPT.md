# 3-Minute Demo Recording Script ? awaisos (Group 7)

**Target Duration:** 2 min 55 sec (strictly <= 3:00)  
**Pre-setup before hitting Record:**
1. Open terminal in VM (`awais@awaisos`), ensure `/tmp/g7_tests/{syscall_test,schedtest,memtest,devtest}` are compiled and `~/os_project/build_artifacts/{schedinfo,memstat,group_dev}.ko` exist.
2. Clear `dmesg` or keep a clean terminal font size (14?16 pt) so all output is legible.

---

## Timing Plan (3:00 Max)

| Segment | Time | Duration | What to Show |
|---|---|---|---|
| **0. Intro & Boot Proof** | `0:00 ? 0:30` | 30 s | GRUB / boot banner (`uname -r`, `dmesg \| grep -i awaisos`) |
| **1. Area 1: Custom Syscalls** | `0:30 ? 1:05` | 35 s | Run `syscall_test 1` (syscalls 463, 464, 465 + error paths) |
| **2. Area 2: Scheduler & `/proc/schedinfo_g7`** | `1:05 ? 1:40` | 35 s | Show `200` ms sysctl, run `sudo schedtest`, load `schedinfo.ko` & filter `RR` |
| **3. Area 3: Memory & `/proc/memstat_g7`** | `1:40 ? 2:15` | 35 s | Load `memstat.ko`, run `memtest 8 12 0`, show VMA list & `dmesg` 80 MB warning |
| **4. Area 4: Device `/dev/group7`** | `2:15 ? 2:50` | 35 s | Load `group_dev.ko`, run `sudo devtest` (2 writers, ioctl, blocking read), show `/proc/group7_stats` |
| **5. Outro** | `2:50 ? 3:00` | 10 s | `lsmod` clean unload (`rmmod`) + show `G7_Linux_Project.zip` |

---

## Exact Commands & Narration Prompts

### [0:00 ? 0:30] Intro & Boot Verification (30 s)
> *"Assalam-o-Alaikum, I am Muhammad Awais Khan, Roll Number 232398, Group 7. I built awaisos on Linux 6.12.90 solo across all four project areas."*
```bash
uname -r
sudo dmesg | grep -i -C 1 awaisos
```
Point out `6.12.90-G7-awaisos` and `awaisos: OS=awaisos | Group G=7 | Roll No=232398`.

### [0:30 ? 1:05] Area 1 ? System Calls 463, 464, 465 (35 s)
> *"Area 1 adds three x86_64 syscalls: 463 returns calling process info, 464 returns Group 7 constants, and 465 looks up an arbitrary PID with RCU locking and EINVAL/ESRCH/EFAULT checks."*
```bash
/tmp/g7_tests/syscall_test 1
```
Highlight `Summary: 0 failure(s)`.

### [1:05 ? 1:40] Area 2 ? Scheduler 200 ms RR Slice & `/proc/schedinfo_g7` (35 s)
> *"Area 2 doubles RR_TIMESLICE to 200 ms in rt.h. Here sched_rr_timeslice_ms reads 200, schedtest confirms ~200 ms bursts on equal-priority SCHED_RR workers, and schedinfo.ko filters /proc/schedinfo_g7 live via sysfs."*
```bash
cat /proc/sys/kernel/sched_rr_timeslice_ms
sudo /tmp/g7_tests/schedtest
sudo insmod ~/os_project/build_artifacts/schedinfo.ko
echo RR | sudo tee /sys/module/schedinfo/parameters/filter_policy >/dev/null
cat /proc/schedinfo_g7
sudo rmmod schedinfo
```

### [1:40 ? 2:15] Area 3 ? Memory Monitor `/proc/memstat_g7` & 80 MB Warning (35 s)
> *"Area 3 tracks RAM and process VMAs using Linux 6.12's VMA_ITERATOR maple-tree API. memtest allocates 96 MB in 8 MB steps, triggering our once-per-process 80 MB KERN_WARNING in dmesg."*
```bash
sudo insmod ~/os_project/build_artifacts/memstat.ko
/tmp/g7_tests/memtest 8 12 0
sudo dmesg | grep awaisos_memstat | tail -n 3
sudo rmmod memstat
```

### [2:15 ? 2:50] Area 4 ? `/dev/group7` Char Driver & `/proc/group7_stats` (35 s)
> *"Area 4 provides /dev/group7 with a 4 KB mutex-protected FIFO, ioctl clear/count, blocking reads, and /proc/group7_stats. devtest forks two simultaneous writers and verifies zero corruption."*
```bash
sudo insmod ~/os_project/build_artifacts/group_dev.ko
sudo /tmp/g7_tests/devtest
sudo rmmod group_dev
```

### [2:50 ? 3:00] Closing (10 s)
> *"All modules unloaded cleanly with zero kernel oopses, and all deliverables are packaged in G7_Linux_Project.zip. Thank you."*
```bash
ls -lh ~/os_project/G7_Linux_Project.zip
```
