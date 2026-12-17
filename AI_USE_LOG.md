# AI Use Log

This document records which parts of the project were generated or assisted by an AI coding agent and why, for academic transparency in the final report.

## Phase 0
- **VM provisioning & workspace scaffolding**: AI agent configured VMware cloud-init seed (`user-data`, `meta-data`), verified derived parameter arithmetic, and generated initial repository skeleton (`PARAMS.md`, `README.md`, `BUILDLOG.md`, `AI_USE_LOG.md`). Reviewed and verified via live VM command outputs.

## Phase 1
- **System calls & boot banner**: AI agent inspected `syscall_64.tbl`, `syscalls.h`, `setlocalversion`, `init/main.c`, and `sched.h` in Linux `6.12.90`, wrote `awaisos_info.h`, `awaisos_syscalls.c`, `tests/syscall_test.c`, and `docs/member1_explained.md`. Reviewed diffs and verified clean compilation with `gcc -Wall -Wextra -Werror`.
