# AI Use Log

This document records which parts of the project were generated or assisted by an AI coding agent and why, for academic transparency in the final report.

## Phase 0
- **VM provisioning & workspace scaffolding**: AI agent configured VMware cloud-init seed (`user-data`, `meta-data`), verified derived parameter arithmetic, and generated initial repository skeleton (`PARAMS.md`, `README.md`, `BUILDLOG.md`, `AI_USE_LOG.md`). Reviewed and verified via live VM command outputs.

## Phase 1
- **System calls & boot banner**: AI agent inspected `syscall_64.tbl`, `syscalls.h`, `setlocalversion`, `init/main.c`, and `sched.h` in Linux `6.12.90`, wrote `awaisos_info.h`, `awaisos_syscalls.c`, `tests/syscall_test.c`, and `docs/member1_explained.md`. Reviewed diffs and verified clean compilation with `gcc -Wall -Wextra -Werror`.

## Phase 2
- **Scheduler & procfs module**: AI agent inspected `include/linux/sched/rt.h`, `kernel/sched/rt.c`, `include/linux/proc_fs.h`, and `include/linux/seq_file.h` in Linux `6.12.90`, wrote `modules/schedinfo/schedinfo.c`, `Makefile`, `tests/schedtest.c`, and `docs/member2_explained.md`. Tested `schedinfo.ko` and `schedtest` live on the stock kernel and recorded `logs/baseline_stock_kernel.txt`.

## Phase 3
- **Memory module & test**: AI agent verified Linux 6.12 maple-tree VMA iterator (`VMA_ITERATOR`/`for_each_vma`) and PID/MM symbol exports, wrote `modules/memstat/memstat.c`, `Makefile`, `tests/memtest.c`, and `docs/member3_explained.md`, and tested all paths live on the VM.

## Phase 4
- **Character device driver**: AI agent verified Linux 6.12 `class_create(name)` and `wait.h` APIs, wrote `modules/group_dev/group_dev_ioctl.h`, `group_dev.c`, `Makefile`, `tests/devtest.c`, and `docs/member4_explained.md`, and verified all concurrency, ioctl, blocking-read, and procfs stats paths live on the VM.

## Phases 5?7
- **Kernel build, verification & packaging**: AI agent automated `localmodconfig` + `scripts/config` flags, ran `make -j4`, verified GRUB fallback & boot outputs, executed the Phase 6 test suite + 3? load/unload stability test, generated and dry-run verified `group7.patch`, and merged all 4 feature branches with `--no-ff`. All artifacts and test logs were verified via real command output.

## Phases 8 & 9
- **Final report, demo script & viva prep**: AI agent authored `docs/G7_awaisos_Report.html` -> `G7_awaisos_Report.pdf`, `docs/DEMO_SCRIPT.md`, and `docs/VIVA_PREP.md` directly from verified project source code and `logs/test_log.txt`. Reviewed and verified by Muhammad Awais Khan.
