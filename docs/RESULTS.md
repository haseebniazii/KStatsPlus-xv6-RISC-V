# KStats+ validation results

Validation date: **2026-12-05 (UTC)**.
Tested commit: **`f2e2a4bcb6f93bd3b4dd4e66e563eb4aca9b7e74`**.

> Evidence note: the committed 8-HART log has 134 `ok` lines because two console lines were merged during capture; the guest summary in the same log reports `KSTEST: ALL TESTS PASSED (136 checks)`.
Upstream xv6 base: `fa2ddcb7ca87a77af579380a6eafd5aff163b44f` (`XV6_UPSTREAM.md`).

The commit that adds this document also regenerates the evidence logs and adds
the trailing-whitespace normalisation step for those logs in
`tests/validate.sh`. No kernel, user-program or test-assertion source changed
with it. An empty `format.log` or `git-diff-check.log` means the check produced
no findings.

## Command executed

```sh
bash tests/validate.sh
```

The script runs, in order: `make clean` + `make -j kernel/kernel fs.img`,
`clang-format --dry-run --Werror` over every tracked C source and header,
`git diff --check` over the sources, the feature/module suites on 1, 3 and 8
HARTs (each including a reboot), the unchanged upstream `usertests`, and the
upstream crash-recovery suite. Any failure aborts with a nonzero exit status.
The whole run finished with **exit 0**.

## Results

| Check | Actual result | Evidence |
| --- | --- | --- |
| Clean build (`make clean`, `kernel/kernel` + `fs.img`) | PASS | [clean-build.log](evidence/clean-build.log) |
| Formatting, clang-format 22.1.8, `--dry-run --Werror` | PASS, no files would change | [format.log](evidence/format.log) |
| `git diff --check` (sources) | PASS | [git-diff-check.log](evidence/git-diff-check.log) |
| 1 HART: commands, module checks, reboot | PASS, **129** `kstest` assertions | [features-1hart.log](evidence/features-1hart.log) |
| 3 HARTs: commands, module checks, reboot | PASS, **131** `kstest` assertions | [features-3hart.log](evidence/features-3hart.log) |
| 8 HARTs: commands, module checks, reboot | PASS, **136** `kstest` assertions | [features-8hart.log](evidence/features-8hart.log) |
| Upstream `usertests` | PASS, 75 enabled cases, `ALL TESTS PASSED`, exit 0, 407.2 s | [usertests.log](evidence/usertests.log) |
| Upstream crash recovery (`test-xv6.py crash`) | PASS, 3 checks (`OK` three times), exit 0, 33.1 s | [crash.log](evidence/crash.log) |

Every tested configuration ran the same shell workload: `kstats`,
`kstats boot` (twice), `kstats faults`, `kstats faults 1`, `kstats cpu`,
`psx`, `psx -p 1`, `kstats calls 1`, `klog`, the invalid-argument forms
(`psx -p abc`, `psx -p 2147483647`, `kstats calls -1`, `kstats faults -1`),
`kstest N`, and a second `kstats`/`kstats faults` pair. Each configuration was
then rebooted and checked for reset lifetime counters (`136 -> 3` creations),
zero unknown syscalls/errors and freshly measured boot stages.

The host runner additionally asserts the page-fault invariants numerically from
real command output (`total == load + store == resolved + failed`,
`resolved == resolved_load + resolved_store`, `failed == failed_load +
failed_store`) and that the per-HART interrupt sum equals the reported total.

## Ten-module acceptance record

| Module | Status | Actual evidence |
| --- | --- | --- |
| 1 Boot-Time Profiler | PASS | 9 positive stage durations, unique names, `sum == boot_sum <= boot_window`, reported slowest stage equals the maximum, integer shares inside tolerance; re-measured after reboot |
| 2 Process Lifecycle Monitor | PASS | Exact create/exit/reap deltas, PID-filtered CREATE→EXIT→REAP order, increasing sequences, non-decreasing ticks, failed fork emits nothing, 64-entry ring wrap stays ordered |
| 3 Sleep/Wakeup Monitor | PASS | `pause()` ticks, a pipe-blocked child that refuses to wake before the write, exactly one wake per controlled unblock, kill-induced wake, and a never-sleeping child with zero sleep accounting |
| 4 Fault Resolution Audit | PASS | Resolved lazy load and store faults in their own classes, invalid load and invalid store classified as failed with the exact fault address, instruction fault in its separate class, parent counters unaffected, all invariants |
| 5 HART Tick Attribution | PASS | Monotonic uptime, monotonic per-HART counters, `sum(hart) == interrupts`, reported HART count equals the configured `-smp` value, configured HARTs active, inactive HARTs exactly zero |
| 6 Process Information | PASS | PID/PPID/name/state of self and zombie child, one row per live PID, `-p` filter and state summary, invalid and unknown PID handling |
| 7 Privilege-Split CPU Metering | PASS | User spin grows `cpu_user` (1 → 7 on 8 HARTs), kernel-heavy syscall loop grows `cpu_kernel` (16 → 24), percent bounded by 100, zero-elapsed guard |
| 8 Virtual Footprint Tracker | PASS | Exact eager+lazy growth (+12288) and grow counts, shrink preserves lifetime peak, fork starts independent size/peak, `exec` shrink counted with peak retained |
| 9 Scheduler Dispatch Recorder | PASS | Dispatches grow across blocking/resume, `last_hart` valid, global total ≥ most-dispatched PID count |
| 10 Syscall Frequency Ledger | PASS | Exact `getpid`/`open`/`close(-1)` frequency and failure deltas, unknown `ecall` counted separately and still returning -1, most-used selection, global and per-PID error totals |

Additional boundary and stress checks that passed: negative/excessive
capacities, zero capacities, null/read-only/out-of-range output pointers,
one-row canary buffer, snapshots into lazily allocated user pages, 40 process
slot reuses with independent counters, full process-table exhaustion with no
spurious lifecycle events, and four concurrent monitor workers.

## Toolchain and environment

```text
compiler: riscv-none-elf-gcc (xPack GNU RISC-V Embedded GCC x86_64) 15.2.0
qemu:     QEMU emulator version 8.2.2 (Debian 1:8.2.2+ds-0ubuntu1)
formatter: clang-format version 22.1.8
host:     Ubuntu 24.04.5 LTS, x86-64, 2 vCPU
```

QEMU used the Makefile's configuration: `virt` machine, `-bios none`, 128 MiB,
VirtIO block device, `-nographic`, with `CPUS=1`, `CPUS=3` and `CPUS=8`.

## Measurement limits and known constraints

- Boot units are raw `r_time()` counter values; shares use the measured stage
  sum. `fsinit()` runs later, in the first process, outside the boot window.
- Global uptime follows hart 0's `ticks`. Per-HART timer interrupt totals count
  every serviced interrupt and are intentionally a different number.
- CPU time is timer sampling split by interrupted privilege level, not
  cycle-accurate accounting; a short-lived process may collect no samples.
- Virtual size (`p->sz`) is not resident physical memory.
- Scheduler dispatches are selections in `scheduler()`, not hardware
  context-switch edges.
- Fault accounting covers user traps (scause 12/13/15) only; lazy pages mapped
  inside `copyin`/`copyout` are deliberately not counted to avoid double
  counting.
- Process rows are individually consistent snapshots, not an atomic freeze of
  the whole table. Reaped PID details disappear; the 64-entry ring is bounded.

## Notes on this environment

- `bc` is not installed on this host, so the Makefile's `check-qemu-version`
  target printed `Illegal number` and did not gate the run. QEMU 8.2.2 exceeds
  the required 7.2, which was confirmed directly. CI installs `bc`.
- The upstream crash harness (`test-xv6.py`) used to type its command before the
  guest shell had printed its prompt on this host, merging the echo and the
  program's first line and failing the `^wait` match. The harness now waits for
  the prompt; the assertions it performs are unchanged, and the suite passes.
- GitHub Actions was **not** executed from this environment. The updated
  workflow is committed and runs on push/pull request; its first real result
  must be read from GitHub, not from this document.
- No physical RISC-V hardware was used; all runtime evidence is from QEMU.
