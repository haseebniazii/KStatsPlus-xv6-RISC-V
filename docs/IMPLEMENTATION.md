# Kernel design, accounting semantics and snapshot ABI

The implementation adds monitoring to existing xv6 operations; scheduler,
filesystem and virtual-memory policies remain upstream's. Shared accounting
lives in `kernel/kstats.c`, the ABI in `kernel/kstats.h`, and hooks in the
original subsystem files (`main.c`, `proc.c`, `trap.c`, `vm.c`, `syscall.c`,
`sysproc.c`, `exec.c`). There are no loadable modules and no replacement
kernel.

## Ownership and concurrency

The allowed order is:

```
wait_lock  ->  p->lock  ->  kstats lock          (process snapshots, lifecycle hooks)
tickslock  ->  kstats lock                       (hart 0 clock update only)
p->lock    ->  kstats lock                       (sleep/wake, dispatch, syscall hooks)
```

The KStats lock is a **leaf**. While it is held the kernel never acquires
another lock, allocates memory, calls `copyout`, sleeps, or prints. Those
operations happen after the lock is released:

- `sys_kstats`/`sys_kprocs`/`sys_kevents` snapshot into a local (or one
  `kalloc` page for the event ring) under the locks, then copy out afterwards.
- `sys_kstats` reads `ticks` under `tickslock` **before** taking the KStats
  lock (never nested), so `tickslock -> kstats` holds only for `clockintr`.
- `ks_procs` takes `wait_lock`, then `p->lock`, snapshots one row, releases
  both, and only then copies that row to user space.

Process identity and state are pinned by `p->lock`; PPID is read under
`wait_lock`. Per-process monitoring fields (`p->mon`, `p->calls`,
`p->sleep_start`) are protected by the KStats lock, so a hook never needs to
read upstream fields that are private to a running process. Timer accounting
takes the KStats lock once per interrupt and takes no process lock.

Global counters and the event ring are mutually consistent under the KStats
lock. Process rows are individually consistent snapshots scanned over time;
they are not an atomic freeze of the whole process table. The
most-dispatched-PID scan runs before the global snapshot, so its count cannot
exceed the following global total because of scan ordering. Boot records are
written by hart 0 before secondary harts start scheduling.

## Module 4 — page fault semantics

`usertrap()` handles the RISC-V fault causes and calls `ks_fault()` exactly
once per architectural fault trap:

| `scause` | Class | Recoverable? |
| --- | --- | --- |
| 13 | `KS_FAULT_LOAD` | yes, only if `vmfault()` maps the page |
| 15 | `KS_FAULT_STORE` | yes, only if `vmfault()` maps the page |
| 12 | `KS_FAULT_INSTR` | no; this VM design has no lazy execute permission |

A load/store fault is **resolved** only when `vmfault()` returns a non-zero
physical address for the faulting user address, meaning the page was mapped and
the instruction can be retried. Invalid addresses, out-of-range addresses and
allocation failures are **failed**, the original diagnostic is printed and the
process is killed with `setkilled()`, exactly as upstream xv6 does.

Instruction faults are counted in a **separate** class and never mixed into
load/store totals. That keeps these invariants true for every snapshot:

```
faults   == loads + stores
resolved == resolved_load + resolved_store
failed   == failed_load + failed_store
faults   == resolved + failed
loads    == resolved_load + failed_load
stores   == resolved_store + failed_store
```

Lazy-page resolution performed *inside* `copyin`/`copyout`/`copyinstr` is not
counted, because it is not a user trap and would otherwise be double counted.
The last fault address, class and status are recorded per process.

## Module 5 — uptime and per-HART timer interrupts

`clockintr()` is entered from `devintr()`, which is told whether the trap came
from user code (`usertrap`) or kernel code (`kerneltrap`). Every timer
interrupt increments the global interrupt total and the counter of the HART
that took it. Global uptime continues to follow upstream's `ticks`, which is
advanced only by hart 0; `kstats cpu` reports it separately from the per-HART
interrupt totals. The per-HART sum therefore counts every serviced interrupt
and is *not* expected to equal global uptime.

Each hart registers itself with `ks_online()` once it is ready to schedule, so
`g.harts` is the number of HARTs actually started by the machine model (QEMU
numbers them contiguously from 0). HARTs that were never started keep a zero
counter; no interrupt is ever attributed to them.

The timer interval is fixed by `w_stimecmp(r_time() + 1000000)`. Uptime is
reported in ticks only. On the QEMU `virt` machine the time base is 10 MHz, so
one tick is about 0.1 s, but that is a property of the emulator's time base and
is not printed as a guaranteed seconds conversion.

## Module 7 — CPU time sampling

One sample is taken per timer interrupt for the process that was running on the
interrupting HART. The sample is classified by the interrupted privilege level:
user code increments `cpu_user`, kernel code (including a syscall in progress)
increments `cpu_kernel`. `psx` prints both, and the percentage is
`100 * (cpu_user + cpu_kernel) / elapsed_lifetime_ticks`, where the denominator
counts ticks since the process slot was reset. This is timer sampling, not
cycle-accurate accounting, and short-lived processes may collect no samples.

## Syscalls

The pinned baseline ends at `SYS_sync = 22`. Added numbers are appended:

| Number | C interface | Successful result |
| --- | --- | --- |
| 23 | `int kstats(struct kstats_global *out)` | 0 |
| 24 | `int kprocs(struct kstats_proc *out, int capacity)` | rows copied, up to capacity |
| 25 | `int kevents(struct kstats_event *out, int capacity)` | newest events copied, oldest first |
| 26 | `int ksyscalls(int pid, struct kstats_syscalls *out)` | 0 for an allocated PID |

`kernel/syscall.c` asserts at compile time that `SYS_fork == 1`,
`SYS_getpid == 11` and `SYS_sync == 22` are unchanged, that the KStats numbers
stay appended, and that the dispatch table has exactly `KS_SYSCALLS` entries.
The shared `KS_VERSION` is 2; capacity limits are 64 processes, 64 events, 8
HARTs and 27 syscall slots (index 0 reserved).

Negative or excessive capacities, invalid or missing PIDs, null, out-of-range
and read-only output pointers, and failed allocations return -1. Zero-capacity
process/event requests return 0 without touching the pointer. Bounds are
checked against the caller's own size without pointer overflow, and `copyout`
still enforces page permissions. A failed multi-row copy may leave a partial
buffer: callers must discard output when the return value is -1.

Every valid syscall is counted before its handler runs, including `exit` and
`exec`; unknown numbers get separate counters. Failure buckets rely on the
pinned handlers' exact -1 error convention; `exit` (non-returning), `getpid`,
`uptime` and `sync` are excluded, so `uptime`'s unsigned tick value is never
misread as an error.

## Module implementation map

| Module | Hook points | Data | Repeatable coverage in `kstest` |
| --- | --- | --- | --- |
| 1 Boot-Time Profiler | `main.c` around each init call, `r_time()` | 9 stage durations, sum, window, slowest | Positive durations, unique names, sum ≤ window, slowest = max, percentages |
| 2 Process Lifecycle Monitor | `userinit`, successful `kfork`, `kexit`, successful `kwait` | 64-entry ring + lifetime totals | CREATE/EXIT/REAP order, sequences, ticks, failed-fork silence, wrap |
| 3 Sleep/Wakeup Activity Monitor | real `sleep()`, `wakeup()`, `kkill` | counts and sleeping ticks | pause, pipe-blocked child, kill-sleeper, non-sleeping child |
| 4 Fault Resolution Ledger | `usertrap` for scause 12/13/15 | split classes, last fault | lazy load/store, invalid load/store, instruction fault, invariants, isolation |
| 5 HART Tick Attribution | `clockintr`, `devintr(user)`, `ks_online` | uptime, per-HART counters | monotonicity, sum identity, configured HARTs active, inactive HARTs zero |
| 6 Live Process Census | `ks_procs` scan, `psx` | PID/PPID/name/state rows | self row, zombie child, one row per PID, `-p` filter |
| 7 Privilege-Split CPU Metering | `clockintr` classification | `cpu_user`, `cpu_kernel` | user spin grows user ticks, kernel loop grows kernel ticks, percent bound |
| 8 Virtual Footprint Tracker | `growproc`, lazy `sbrk`, `kfork`, `exec` | size, peak, grows, shrinks | growth, shrink, peak retention, fork inheritance, exec shrink |
| 9 Scheduler Dispatch Recorder | `scheduler` before `swtch` | per-process dispatch count, last HART | pause/resume growth, valid HART, top-PID invariant |
| 10 Syscall Frequency Ledger | `syscall()` entry and result | frequency/failure buckets | exact getpid/open deltas, error buckets, unknown ecall, top selection |

Boundary and stress coverage: negative/excessive capacities, null/read-only/
out-of-range pointers, one-row canaries, snapshots into lazily allocated user
pages, zero capacities, nonexistent PIDs, 40 slot reuses, full process-table
exhaustion and four concurrent monitor workers.
