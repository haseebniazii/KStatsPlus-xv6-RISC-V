# KStats+ user manual

KStats+ extends the MIT xv6-RISC-V baseline recorded in `XV6_UPSTREAM.md` with
ten kernel monitoring modules. `README.md` is the project specification,
`IMPLEMENTATION.md` documents the accounting and locking, and `RESULTS.md`
records measured evidence.

## Build and boot

On Debian/Ubuntu install `build-essential`, `gcc-riscv64-linux-gnu`,
`binutils-riscv64-linux-gnu`, **`qemu-system-misc`** (this is the package that
provides `qemu-system-riscv64`; there is no `qemu-system-riscv` package), plus
`perl`, `bc` and `python3`. QEMU must be at least 7.2.

```sh
make clean
make -j4 kernel/kernel fs.img
make CPUS=3 qemu
```

`CPUS` may be 1 through 8. Wait for `init: starting sh` and `$`. Exit QEMU with
**Ctrl-a, then x**. `make clean` removes generated binaries and `fs.img`.

Formatting uses **clang-format 22.1.8** (the configuration uses options that
older versions reject):

```sh
make fmt
```

## Commands inside xv6

| Command | Output |
| --- | --- |
| `kstats` | Global totals: boot window, uptime, lifecycle, sleep, faults, interrupts, dispatches, syscalls and the most-dispatched active PID |
| `kstats boot` | Nine stage durations in raw RISC-V time-counter units, each stage's share of the measured total, the slowest stage, the measured total and the separate boot window |
| `kstats faults` | System-wide page faults with the load/store and resolved/failed split, plus the separate instruction-fault class |
| `kstats faults PID` | The same classification for one live or zombie PID, with the last fault address, class and status |
| `kstats cpu` | Global uptime in ticks, total timer interrupts, one line per started HART and the per-HART sum |
| `kstats calls PID` | Per-syscall invocation/failure buckets and the most-used syscall for one PID |
| `psx` | One block per process: PID, PPID, name, state, user and kernel CPU ticks, CPU%, virtual/peak KiB, dispatches, last HART, sleep, fault, growth/shrink and syscall details |
| `psx -p PID` | Only that PID; the state summary covers displayed rows |
| `klog` | Newest 64 lifecycle events, oldest first: sequence, tick, PID, CREATE/EXIT/REAP |
| `kstest` | Self-tests for all ten modules |
| `kstest 3` | Also require timer activity on HARTs 0, 1, 2; pass the configured HART count |

Invalid arguments and unavailable PIDs print an error and exit nonzero.

Example:

```
$ kstats faults
FAULT RESOLUTION AUDIT - user load/store classes
Total faults: 4 (load 2 + store 2)
Resolved: 2 (load 1 + store 1)
Failed:   2 (load 1 + store 1)
Instruction faults (separate, always fatal): 1
```

## Interpret measurements correctly

- **Boot units** are raw `r_time()` values, not ticks and not milliseconds.
  Shares use the sum of the nine measured stages; the boot window additionally
  includes surrounding work such as `userinit()`, and the later `fsinit()` runs
  in the first process, outside the window.
- **Uptime** follows hart 0's upstream `ticks` counter. **Timer interrupts**
  count every serviced timer interrupt on every started HART. These are
  different quantities: the per-HART sum normally exceeds uptime. One tick is
  the interval configured by `w_stimecmp(r_time() + 1000000)`; on the QEMU
  `virt` machine that is about 0.1 s, but no seconds figure is printed as a
  guarantee.
- **Page faults** cover user traps only: `scause` 13 (load), 15 (store) and 12
  (instruction). A load/store fault is *resolved* only when `vmfault()` mapped
  the page so the instruction can be retried; invalid accesses and allocation
  failures are *failed* and the process is killed as upstream xv6 does.
  Instruction faults are always fatal in this design and are counted in their
  own class, so `faults == resolved + failed` and `faults == loads + stores`
  always hold for the load/store classes. Lazy allocation performed inside
  `copyin`/`copyout` is not counted, avoiding double counting.
- **CPU ticks** are timer samples of a running process, split into user and
  kernel mode according to where the interrupted code was executing. The
  percentage is `100 * (user + kernel) / elapsed lifetime ticks`, so it is an
  approximation, not cycle-accurate accounting. Short-lived processes may show
  no samples.
- **Memory** is virtual address-space size (`p->sz`), including lazily reserved
  pages. It is not resident physical RAM. Peak size lasts for the PID's
  lifetime, including across a successful `exec`; `fork` starts independent
  counters initialised to the inherited size.
- **Dispatches** count scheduler selections (`swtch` into a process), not all
  hardware context-switch edges. The most-dispatched PID is chosen from
  currently allocated slots.
- **Lifecycle**: creation counts successful `fork` plus the initial process;
  exit and reap are separate events. The ring overwrites old entries without
  reducing lifetime totals, and failed allocations emit no creation event.
- **Per-PID counters** reset when a process slot is reused; global totals last
  until reboot. Reaped PID details disappear, while the bounded ring and the
  global totals remain.
- **Diagnostic syscalls** count themselves on entry, so a syscall-error snapshot
  may exclude its own eventual failure, which is recorded on return.

## Reproduce validation

From the repository root, with the toolchain on `PATH`:

```sh
bash tests/validate.sh
```

It performs a clean build, checks `clang-format --dry-run --Werror` on all
tracked C sources and headers, runs `git diff --check`, executes the command /
feature / module checks on 1, 3 and 8 HARTs including a reboot, and runs the
unchanged upstream `usertests` and crash-recovery suites. Any failure aborts
with a nonzero exit status. Logs are written to `docs/evidence/`.

Individual commands:

```sh
python3 tests/test-kstats.py --cpus 3 --log /tmp/features.log
python3 tests/run-upstream.py usertests --log /tmp/usertests.log
python3 tests/run-upstream.py crash --log /tmp/crash.log
```

Expected invalid-access children intentionally print `usertrap()` diagnostics.
Use the runner's completion marker and exit status, not the absence of error
text. Upstream's commented-out `linkoverflow` case remains disabled.
