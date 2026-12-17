# Project Parameters (Group 7 - awaisos)

## Student Information
- **Student**: Muhammad Awais Khan
- **Roll Number**: 232398
- **Group Number (G)**: 7
- **OS Name (`OSNAME`)**: `awaisos`
- **Kernel Version**: `6.12.90` (longterm, from kernel.org)
- **GitHub Username**: `AWAIS-KHAN12`
- **Course**: OS Lab, CLO-2
- **Instructor**: Mustabshera Fatima
- **Team Mode**: Solo (covering all 4 member areas: syscalls, scheduler, memory, device)

## Derived Parameters & Arithmetic Verification
| Parameter | Formula | Calculation | Final Value |
|---|---|---|---|
| Kernel `uname -r` suffix | `-G<G>-<OSNAME>` | `-G7-awaisos` | `6.12.90-G7-awaisos` |
| `SCHED_RR` time slice | `((G mod 4) + 1) * 50` | `((7 mod 4) + 1) * 50 = (3 + 1) * 50` | `200 ms` |
| Memory threshold | `64 + 8 * (G mod 5)` | `64 + 8 * (7 mod 5) = 64 + 8 * 2 = 64 + 16` | `80 MB` per process |
| Device node | `/dev/group<G>` | `/dev/group7` | `/dev/group7` |
| Device buffer size | `((G mod 4) + 1) KB` | `((7 mod 4) + 1) = 3 + 1` | `4 KB` (`4096` bytes) |
| Boot banner (`dmesg`) | OS name, G, roll number | `awaisos`, `G=7`, `232398` | Printed at boot in `init/main.c` |
| Proc files | `/proc/schedinfo_g<G>`, `/proc/memstat_g<G>`, `/proc/group<G>_stats` | `/proc/schedinfo_g7`, `/proc/memstat_g7`, `/proc/group7_stats` | 3 procfs entries |
