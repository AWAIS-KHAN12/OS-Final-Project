# AI Use Log

This document records which parts of the project were generated or assisted by an AI coding agent and why, for academic transparency in the final report.

## Phase 0
- **VM provisioning & workspace scaffolding**: AI agent configured VMware cloud-init seed (`user-data`, `meta-data`), verified derived parameter arithmetic, and generated initial repository skeleton (`PARAMS.md`, `README.md`, `BUILDLOG.md`, `AI_USE_LOG.md`). Reviewed and verified via live VM command outputs.

## Phase 4
- **Character device driver**: AI agent verified Linux 6.12 `class_create(name)` and `wait.h` APIs, wrote `modules/group_dev/group_dev_ioctl.h`, `group_dev.c`, `Makefile`, `tests/devtest.c`, and `docs/member4_explained.md`, and verified all concurrency, ioctl, blocking-read, and procfs stats paths live on the VM.
