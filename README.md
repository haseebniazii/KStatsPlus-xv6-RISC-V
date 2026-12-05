# KStats+ — Advanced Kernel & Process Monitoring for xv6-RISC-V

### Operating Systems Group Project — 10 Core Modules + 10 Mini-Extensions

> **Project type:** MIT xv6-RISC-V kernel instrumentation and diagnostics  
> **Group size:** 5 students  
> **Target:** RISC-V 64-bit on QEMU  
> **Current status:** All ten modules implemented in one xv6 kernel and verified under QEMU on 1, 3 and 8 HARTs. See `docs/IMPLEMENTATION.md` for the code map and `docs/RESULTS.md` for measured results and evidence logs.

## Group Members

| Member Name | Registration / Roll No. |
| :--- | :--- |
| **Haseeb Khan** | `BCS-F24-E33` |
| **Ibraheem Zain** | `BCS-F24-E02` |
| **Huzaifa Ikram** | `BCS-F24-E18` |
| **Sajid** | `BCS-F24-E35` |
| **Abu Bakar** | `BCS-F24-E25` |

> The names and roll numbers above were supplied by the group. Each student owns two core modules and their corresponding mini-extensions.

---

## 1. Project Overview

**KStats+** is an observability extension for the official **MIT xv6-RISC-V** teaching kernel. Its purpose is to make important kernel operations visible to students through counters, process snapshots, event summaries and simple user-space commands **without replacing xv6's scheduler, file system, or virtual-memory policy**.

The system provides **ten core monitoring modules** in one kernel build. Each core module has a **specific mini-extension** that adds meaningful functionality beyond a plain counter or display.

**Scope:** 10 core monitoring modules + 10 targeted mini-extensions, integrated into **one** xv6 repository for one five-member OS group.

**Documentation status:** All ten modules are implemented in this repository and were exercised under QEMU on 1, 3 and 8 HARTs. The outputs in section 6 are captured from real runs. Measured results, toolchain versions and limitations are in [`docs/RESULTS.md`](docs/RESULTS.md); the ABI, lock order and module-to-file map are in [`docs/IMPLEMENTATION.md`](docs/IMPLEMENTATION.md). The pinned upstream base commit is recorded in `XV6_UPSTREAM.md`.

**Educational goals:**

- Understand process creation, exit, sleep, wakeup and scheduling.
- Observe RISC-V page faults and xv6 lazy page allocation.
- Measure process CPU activity, virtual-memory size and system-call usage.
- Learn kernel/user communication through new system-call interfaces.
- Build verifiable kernel diagnostics rather than relying only on console messages.

**What KStats+ is not:** a full performance profiler, a priority scheduler, a COW implementation, a Linux loadable kernel module, or a replacement OS. In this course, each *module* means a built-in kernel instrumentation feature/extension.

## 2. Selected Features — 10 Modules & 10 Mini-Extensions

| # | Core Module | Targeted Mini-Extension |
| -: | :--- | :--- |
| **1** | **Boot-Time Profiler** | Identify the slowest initialization stage and show measured stage-wise time percentages |
| **2** | **Process Lifecycle Monitor** | Keep a bounded PID-based creation/exit/reap event history |
| **3** | **Sleep/Wakeup Activity Monitor** | Track per-process sleep/wakeup counts and cumulative sleeping ticks |
| **4** | **Fault Resolution Audit** | Every user load/store fault is recorded once per trap and settled as *resolved* or *failed* per PID; instruction faults keep a ledger of their own |
| **5** | **HART Tick Attribution** | Uptime from the authoritative hart-0 clock, kept apart from serviced timer interrupts attributed to each HART that actually came online |
| **6** | **Live Process Census** | Bounded snapshot of every live PID with parent, state, and a rollup of processes by state |
| **7** | **Privilege-Split CPU Metering** | Timer samples attributed to user or kernel context per process, with an approximate utilization ratio |
| **8** | **Virtual Footprint Tracker** | Current and peak virtual size per process, with growth and shrink event counts |
| **9** | **Scheduler Dispatch Recorder** | How often each PID was selected by the scheduler, and on which HART it last ran |
| **10** | **Syscall Frequency Ledger** | Per-PID syscall histogram with failure classification and most-used call |

**Counting rule:** These are **10 core modules**, each with **one mini-extension bundle** (which may include multiple closely related output fields). This is **not** a claim that 20 unrelated kernel subsystems are being replaced.

**Naming note:** Modules 1–3 keep the names fixed in the approved milestone. Modules 4–10 are named after the mechanism the code actually implements — settling faults, attributing ticks to HARTs, censusing live processes, metering CPU by privilege level, tracking virtual footprint, recording scheduler dispatches and ledgering syscalls — instead of the generic "counter" or "monitor" titles used by the earlier rejected draft.

---

## 3. System Architecture

KStats+ uses a read-only diagnostics interface: kernel hooks update statistics; user programs request snapshots and format them for the shell. The system is split into four layers.

```mermaid
flowchart TB
    subgraph L1["Layer 1 — User-Space Programs"]
        VIEW["kstats / psx / klog — Read Monitoring Results"]
        TEST["kstest — Generate Test Workloads"]
    end

    subgraph L2["Layer 2 — System-Call Boundary"]
        SNAP["Snapshot Syscalls — Validate Arguments and copyout"]
        DISPATCH["xv6 System-Call Dispatcher"]
    end

    subgraph L3["Layer 3 — xv6 Kernel and KStats+ Hooks"]
        CORE["xv6 Process / Scheduler / Trap / Memory Events"]
        HOOK["10 KStats+ Instrumentation Modules"]
        STATE["Counters / Per-Process Fields / Event Ring"]
        CORE --> HOOK --> STATE
    end

    subgraph L4["Layer 4 — RISC-V Hardware / QEMU"]
        HW["Multi-HART CPUs / Timer / Memory / Disk"]
    end

    HW -->|Hardware interrupts and execution| CORE
    TEST -->|Triggers fork, sleep, faults, syscalls, etc.| DISPATCH
    DISPATCH --> CORE
    VIEW -->|Requests statistics| SNAP
    SNAP -->|Reads protected snapshots| STATE
    SNAP -.->|Returns bounded data to user space| VIEW
```

### Monitoring and Report Flow

```mermaid
flowchart LR
    A["Kernel Activity"] --> B["Instrumentation Hook"]
    B --> C["Counter / Event / Process Field"]
    C --> D["Read-Only System Call"]
    D --> E["Safe User-Space Snapshot"]
    E --> F["kstats / psx / klog"]
    F --> G["Teacher Demonstration"]
```

### Command Interfaces

All commands below are implemented, built into the filesystem image, and covered by the automated QEMU runner.

| Command | Purpose | Primary modules |
| :--- | :--- | :--- |
| `kstats` | System-wide boot, process, sleep, faults, timer, dispatch and syscall summary | 1–5, 9–10 |
| `kstats boot` | Boot stages, stage shares, slowest stage and boot window | 1 |
| `kstats faults` | System-wide load/store fault classification | 4 |
| `kstats faults PID` | The same classification for one PID, plus last fault address/class/status | 4 |
| `kstats cpu` | Global uptime, per-HART timer interrupts and the per-HART sum | 5 |
| `kstats calls PID` | Per-syscall frequencies and failures for one PID | 10 |
| `psx` | PID, PPID, name, state, user/kernel CPU ticks, CPU%, memory, dispatches, last HART, sleep/fault/syscall details | 3, 4, 6–10 |
| `psx -p PID` | Only a selected PID, with a state summary of displayed rows | 6 |
| `klog` | Newest 64 process lifecycle events, oldest first | 2 |
| `kstest [harts]` | Per-module assertions that generate and verify real activity | All modules |

The official xv6 baseline does not provide these names; they are added by this project together with syscall numbers 23–26.

---

# 4. Detailed Core Modules and Mini-Extensions

## Module 1 — Boot-Time Profiler

**Purpose:** Find how much RISC-V timer-counter time is spent initializing major xv6 kernel components during boot.

**Core functionality:**
- Record a boot-start timestamp and the total measured boot interval.
- Measure important stages in `kernel/main.c`: physical allocator (`kinit`), virtual memory (`kvminit` / `kvminithart`), process table (`procinit`), traps/interrupts, kernel I/O tables (`binit`, `iinit`, `fileinit`) and VirtIO disk-device initialization (`virtio_disk_init`).
- **Scope boundary:** `fsinit()` initializes the file system later in `forkret()` on the reviewed official xv6 branch; it is **not** included in the `main.c` disk-device timing unless a separate hook is added.
- Expose a read-only boot summary through `kstats boot`.

**Mini-Extension — Slowest Stage & Timing Percentage:**
- Identify the most time-consuming instrumented stage.
- Report each stage's percentage of the **sum of instrumented stages**; also report overall measured boot time separately.
- Keep raw RISC-V `time` counter units unless timer frequency is verified; do **not** label them milliseconds without conversion.

**Execution flow:**

```mermaid
flowchart TD
    A["Hart 0 starts main.c"] --> B["Read RISC-V time counter"]
    B --> C["Execute an initialization stage"]
    C --> D["Read counter again; save delta"]
    D --> E{"More stages?"}
    E -- Yes --> C
    E -- No --> F["Record overall boot interval"]
    F --> G["Mini-Extension: Compute stage shares + slowest stage"]
    G --> H["kstats boot shows report"]
```

**Captured output** (1-HART QEMU run; stage values vary per boot):

```text
$ kstats boot
BOOT-TIME PROFILER - raw RISC-V time-counter units
Allocator: 2521025 (98%)
Virtual memory: 38467 (1%)
Process table: 758 (0%)
Traps: 477 (0%)
Interrupt controller: 888 (0%)
Buffer cache: 1524 (0%)
Inode table: 430 (0%)
File table: 195 (0%)
VirtIO device: 7017 (0%)
Slowest stage: Allocator
Measured stages: 2570781
Boot window: 2586259
Shares use measured stage sum; later fsinit is outside these stages.
```

**Relevant kernel files:** `kernel/main.c` (stage hooks), `kernel/riscv.h` (`r_time`), `kernel/kstats.c` (`ks_boot`, `ks_boot_end`), `kernel/kstats.h`, `user/kstats.c`.

**Validation:** Boot xv6 twice, confirm nonnegative stage measurements, the correct maximum and correct percentages. Small timing differences between boots are normal. Verify the timing unit before reporting milliseconds; distinguish `virtio_disk_init()` from the later `fsinit()` call.

---

## Module 2 — Process Lifecycle Monitor

**Purpose:** Observe when processes are successfully created, enter the zombie state, and are finally cleaned up by a parent.

**Core functionality:**
- Count successful process creations, exits and reaping events.
- Distinguish process **exit** from **reap**: a zombie is not yet reaped.
- Maintain global lifetime totals even after individual `struct proc` slots are reused.

**Mini-Extension — Recent PID-Based Event History:**
- Add a bounded circular buffer of the last **64** lifecycle events (`KS_EVENTS`).
- Each event contains a PID, event type (`CREATE`, `EXIT`, `REAP`) and tick timestamp.
- Expose event history through `klog`. When full, replace the oldest record.

```mermaid
flowchart TD
    A["userinit() / successful fork()"] --> B["CREATE counter + event"]
    B --> C["Process executes"]
    C --> D["kexit() => ZOMBIE"]
    D --> E["EXIT counter + event"]
    E --> F["Parent calls wait()"]
    F --> G["Successful reap and freeproc()"]
    G --> H["REAP counter + event"]
    H --> I["klog displays recent PID events"]
```

**Captured output:**

```text
$ klog
SEQ TICK PID EVENT (most recent 64 entries)
1 0 1 CREATE
2 1 2 CREATE
3 1 3 CREATE
4 1 3 EXIT
5 1 3 REAP
6 2 4 CREATE
```

**Relevant kernel files:** `kernel/proc.c` (`userinit`, `kfork`, `kexit`, `kwait`), `kernel/kstats.c` (`ks_event`), `kernel/kstats.h`, `user/klog.c`.

**Validation:** Fork a child, exit normally, call `wait()`; confirm one create/exit/reap sequence and unchanged counters if a failed fork is deliberately induced. Never count unsuccessful allocation as a completed process creation.

---

## Module 3 — Sleep/Wakeup Activity Monitor

**Purpose:** Measure how often processes block and later become runnable.

**Core functionality:**
- Count actual transitions into the `SLEEPING` state.
- Count transitions from `SLEEPING` back to `RUNNABLE` through wakeup or kill-related paths.
- Report total sleep and wakeup activity system-wide.

**Mini-Extension — Per-Process Counts and Sleeping Ticks:**
- Track `sleep_count` and `wakeup_count` per process.
- Record tick when a process enters sleep, and accumulate sleeping ticks when it is woken.
- Clearly label this as **tick-granularity sleeping time**, not nanosecond-accurate latency.

```mermaid
flowchart TD
    A["Process blocks in sleep path"] --> B["State becomes SLEEPING"]
    B --> C["Increment global and per-PID sleep counters"]
    C --> D["Save sleep_start_tick"]
    D --> E["wakeup / kill makes process RUNNABLE"]
    E --> F["Increment actual wakeup counters"]
    F --> G["Mini-Extension: Add elapsed sleeping ticks"]
    G --> H["psx shows PID sleep statistics"]
```

**Implementation note:** Check the **pinned** xv6 commit: some revisions use `sleep(chan, lock)`, while newer ones include `sleep_prepare()` and `sleep()` paths. Count state transitions at the implementation actually present, not by blindly pasting old snippets.

**Relevant kernel files:** `kernel/proc.c` (`sleep_prepare`, `sleep`, `wakeup`, `kkill`), `kernel/kstats.c` (`ks_sleep`, `ks_wake`), `kernel/trap.c` (tick source), `user/psx.c`.

**Validation:** Run a `pause()`-based test and confirm that per-PID counts and sleeping ticks increase. Repeated wakeup calls must not count an already runnable process as woken.

---

## Module 4 — Fault Resolution Audit

**Purpose:** Observe user-mode virtual-memory faults and whether xv6 resolves them.

**Core functionality:**
- Count user **load** page faults (`scause = 13`) and **store** page faults (`scause = 15`) exactly once per trap.
- Classify each counted fault as **resolved** (the kernel mapped the page, so the faulting instruction can be retried) or **failed** (invalid address, out-of-range address, or allocation failure). Failed faults keep xv6's original kill behaviour.
- Maintain system-wide `faults`, `loads`, `stores`, `resolved`, `failed`, `resolved_load`, `failed_load`, `resolved_store` and `failed_store` counters, so `faults == loads + stores == resolved + failed` holds by construction.

**Mini-Extension — PID-Wise Fault Classification:**
- Track the same split counts for each process.
- Record the last fault address (`stval`), its class (load / store / instruction) and its status (resolved / failed).
- Retain aggregate counters even after a faulting process exits; a per-PID row disappears only when the slot is reaped.

```mermaid
flowchart TD
    A["User accesses unmapped / protected page"] --> B["RISC-V usertrap()"]
    B --> C{"scause = load 13 or store 15?"}
    C -- No --> X["Other trap handling"]
    C -- Yes --> D["Increment correct fault-class counter"]
    D --> E["Record PID and stval"]
    E --> F["Continue the existing vmfault() resolution path — exactly once"]
    F --> G{"Fault resolved?"}
    G -- Yes --> H["Resolved counter++; resume"]
    G -- No --> I["Failed counter++; existing error path"]
    H --> J["kstats faults / psx"]
    I --> J
```

**Class boundary:** Load and store faults form the advertised total. Instruction page faults (`scause = 12`) are counted in a separate `ifaults` class and never enter the load/store totals, because this VM design cannot grant execute permission lazily, so they are always fatal. Fault resolution keeps xv6's original behaviour: the hook wraps the **already-existing `vmfault()` call inside `usertrap()`** and `vmfault()` is never called a second time just to count a fault. Lazy mapping performed inside `copyin`/`copyout` is deliberately not counted, avoiding double counting.

**Relevant kernel files:** `kernel/trap.c` (`usertrap`), `kernel/vm.c` (`vmfault`), `kernel/kstats.c` (`ks_fault`), `kernel/kstats.h`, `user/kstats.c`.

**Validation:** Use a known lazy-allocation test to create a resolvable fault. Separately trigger an invalid address in a disposable child process and verify the failed count without crashing the kernel.

---

## Module 5 — HART Tick Attribution

**Purpose:** Report global uptime and timer-interrupt activity in a multi-HART xv6 system.

**Core functionality:**
- Read xv6's existing global `ticks` counter under the appropriate lock.
- Count total serviced timer interrupts.
- Show uptime in **ticks**, and calculate time units only after checking the emulator's tick period.

**Mini-Extension — Timer Interrupts per HART:**
- Maintain a counter indexed by the executing HART ID.
- Display activity separately for the configured CPUs/HARTs.
- Explain that the sum of interrupts across HARTs is not equal to xv6 global uptime ticks; in the reviewed baseline, `clockintr()` increments `ticks` only on hart 0.

```mermaid
flowchart TD
    A["QEMU timer interrupt"] --> B["devintr() recognizes timer"]
    B --> C["clockintr() executes on a HART"]
    C --> D["Increment per-HART interrupt counter"]
    D --> E{"Is this HART 0?"}
    E -- Yes --> F["Increment xv6 global ticks"]
    E -- No --> G["Leave global ticks unchanged"]
    F --> H["Snapshot for kstats cpu"]
    G --> H
```

**Relevant kernel files:** `kernel/trap.c` (`clockintr`, `devintr`), `kernel/main.c` (`ks_online`), `kernel/kstats.c` (`ks_timer`, `ks_online`), `kernel/param.h`, `user/kstats.c`.

**Validation:** Observe uptime increasing; with multiple CPUs configured, verify per-HART counters respond and that global ticks do not simply multiply by CPU count.

---

## Module 6 — Live Process Census

**Purpose:** Display a safe, readable snapshot of the xv6 process table.

**Core functionality:**
- For each active process, expose **PID, PPID, name and current state**.
- Use process states such as `USED`, `SLEEPING`, `RUNNABLE`, `RUNNING` and `ZOMBIE`.
- Copy data into a user-space process table for `psx` instead of repeatedly printing inside kernel traps.

**Mini-Extension — PID Filtering and State Summary:**
- Support `psx -p PID` to inspect one process.
- Count how many processes are in each state.
- Clearly separate this module from **Module 8**, which owns memory-history accounting; a memory column in `psx` is an integration output, not a duplicate module.

```mermaid
flowchart TD
    A["User runs psx"] --> B["Request bounded process snapshot"]
    B --> C["Scan proc[NPROC] safely"]
    C --> D["Copy PID / PPID / name / state"]
    D --> E["Mini-Extension: optional PID filter"]
    E --> F["Count processes by state"]
    F --> G["Return snapshot with safe copyout"]
    G --> H["psx prints table and summary"]
```

**Concurrency requirement:** Reading `p->parent` is subject to `wait_lock` rules in xv6. A snapshot implementation must respect lock ordering and avoid holding incompatible locks while calling `copyout()` or printing.

**Relevant kernel files:** `kernel/proc.c` (`ks_procs`, `procdump`), `kernel/kstats.c`, `kernel/syscall.c`, `user/psx.c`.

**Validation:** Compare `psx` to normal xv6 `procdump` observations; create and exit children, confirm states/counts update and invalid `-p` values are handled.

---

## Module 7 — Privilege-Split CPU Metering

**Purpose:** Estimate how long each process actually executes on a CPU, as opposed to merely existing or sleeping.

**Core functionality:**
- Maintain sampled `cpu_user` and `cpu_kernel` counters per process.
- Increment exactly one of them per timer interrupt, chosen by whether the interrupted context was user or kernel code; a process blocked in a syscall therefore accumulates kernel time.
- Show CPU ticks as **sampled runtime**; short tasks may use less than one tick and appear as zero.

**Mini-Extension — Approximate CPU Utilization:**
- Record a process start tick and calculate elapsed ticks for a consistent reporting interval.
- Compute the ratio `CPU% ≈ 100 × (cpu_user + cpu_kernel) / elapsed_ticks`, with zero-denominator protection.
- Explain that this is a **sampling approximation**, not a high-resolution wall-clock measurement.

```mermaid
flowchart TD
    A["Process created"] --> B["Initialize cpu_user, cpu_kernel and start_tick"]
    B --> C["Process runs on a HART"]
    C --> D["Timer trap identifies running process"]
    D --> E["Increase sampled cpu_user or cpu_kernel"]
    E --> F["Read current system tick"]
    F --> G["Mini-Extension: calculate approximate CPU percent"]
    G --> H["psx shows USR-KRN-CPU and CPU%"]
```

**Separation:** Module 5 counts system clock/interrupt events. Module 7 attributes sampled execution to **individual PIDs**.

**Relevant kernel files:** `kernel/trap.c` (`clockintr`, `devintr`), `kernel/kstats.c` (`ks_timer`), `user/psx.c`, `user/kstats_util.h`.

**Validation:** Compare a CPU-bound workload with a sleeping process over similar elapsed time; the CPU-bound process should generally accumulate more sampled running ticks.

---

## Module 8 — Virtual Footprint Tracker

**Purpose:** Track the virtual address-space size of each process and how it changes.

**Core functionality:**
- Read `p->sz` as the current **process virtual address-space size** in bytes.
- Show KB (`size_bytes / 1024`) and track per-process size where it changes during `fork`, `exec`, `sbrk` and memory deallocation paths.
- Avoid claiming that `p->sz` equals actually resident physical RAM.

**Mini-Extension — Peak Size and Growth/Shrink History:**
- Add `peak_sz` initialized to current size and updated when memory increases.
- Count successful growth and shrink operations, or keep a last-delta field.
- Respect lazy `sbrk` paths, which may increase virtual size without immediately allocating a physical page.

```mermaid
flowchart TD
    A["Process created / fork / exec"] --> B["Initialize current and peak virtual size"]
    B --> C["sbrk, exec, or memory-size change"]
    C --> D["Read updated p->sz"]
    D --> E{"Did virtual size increase?"}
    E -- Yes --> F["Update growth count and peak size"]
    E -- No --> G["Track shrink or unchanged state"]
    F --> H["psx shows CURRENT / PEAK KB"]
    G --> H
```

**Relevant kernel files:** `kernel/proc.c`, `kernel/sysproc.c` (`sys_sbrk`), `kernel/exec.c`, `kernel/kstats.c` (`ks_size`), `user/psx.c`.

**Validation:** Allocate and free memory, verify current size and peak behavior. Run a lazy allocation test and confirm the documentation does not falsely report physically resident pages.

---

## Module 9 — Scheduler Dispatch Recorder

**Purpose:** Observe how often xv6 dispatches processes through the scheduler.

**Core functionality:**
- Count **scheduler dispatches** globally and per process.
- Increment when a runnable process is chosen and scheduled to execute.
- Distinguish "scheduler dispatch count" from a hardware-measured total of all context-switch transitions.

**Mini-Extension — Last HART and Most-Dispatched Process:**
- Record the HART ID on the most recent scheduler dispatch for a process.
- Show the top process by dispatch count in a system-wide summary.
- Use process locking or appropriate atomic updates to avoid inconsistent reads in SMP mode.

```mermaid
flowchart TD
    A["scheduler() scans RUNNABLE processes"] --> B["Select a process"]
    B --> C["Increment global and per-PID dispatch counters"]
    C --> D["Mini-Extension: record current HART ID"]
    D --> E["swtch() into selected process"]
    E --> F["Later return to scheduler"]
    F --> G["psx / kstats shows dispatch statistics"]
```

**Separation:** Module 7 measures sampled CPU execution; Module 9 counts **how often** a process is scheduled, not how long it ran.

**Relevant kernel files:** `kernel/proc.c` (`scheduler`), `kernel/kstats.c` (`ks_dispatch`), `user/psx.c`, `user/kstats.c`.

**Validation:** Start several processes that frequently block or yield. Their scheduler dispatch counters should increase; the last-HART value must be valid for the configured CPU count.

---

## Module 10 — Syscall Frequency Ledger

**Purpose:** Measure how often processes enter xv6 system-call handlers and how those calls behave.

**Core functionality:**
- Count valid system-call invocations globally and per PID.
- Track invalid/unknown syscall attempts separately.
- Keep counts in the existing `syscall()` dispatch path without changing handler semantics.

**Mini-Extension — Per-Syscall Frequency and Failure Statistics:**
- Maintain buckets by valid system-call number for per-PID frequencies.
- Identify most frequently called syscall for a selected PID.
- Count handler-reported failures where the syscall's return convention treats a negative result as an error; document any exceptions instead of assuming every negative value is universally an error.

```mermaid
flowchart TD
    A["User program executes ecall"] --> B["syscall.c reads a7 syscall number"]
    B --> C{"Valid dispatch entry?"}
    C -- No --> D["Count unknown syscall; existing error behavior"]
    C -- Yes --> E["Count global + per-PID request"]
    E --> F["Call existing sys_*() handler"]
    F --> G["Inspect handler return status"]
    G --> H["Mini-Extension: frequency / failure accounting"]
    H --> I["kstats calls / psx details"]
```

**Safety rule:** No unbounded console printing from the syscall hot path. Add counters with appropriate synchronization and return snapshots through a proper user-visible interface.

**Relevant kernel files:** `kernel/syscall.c` (`syscall`, `ks_call`, `ks_result`), `kernel/syscall.h`, `kernel/kstats.c`, `user/kstats.c`, `user/kstats_util.h`.

**Validation:** Repeatedly call `getpid`, `write`, `open` and an intentionally invalid operation in a disposable test program. Check per-type counts and error classification. Account for statistics-query syscalls possibly counting themselves.

---

# 5. Shared Kernel Data Design

All accounting lives in one place: `kernel/kstats.h` defines the ABI and `kernel/kstats.c` implements it. Subsystem files only call the hooks listed against each module, so ten modules share one lock and one set of definitions instead of ten private counters.

**Implemented data structures** (`kernel/kstats.h`, `KS_VERSION 2`):

| Structure | Key fields | Purpose |
| :--- | :--- | :--- |
| `struct kstats_global` | `version`, `uptime`, `boot_window`, `boot_sum`, `boot[KS_STAGES]`, `created/exited/reaped`, `sleeps/wakeups`, `faults/loads/stores/resolved/failed`, `resolved_load/failed_load/resolved_store/failed_store`, `ifaults`, `interrupts`, `hart[KS_HARTS]`, `harts`, `dispatches`, `syscalls/invalid/failures`, `top_dispatches`, `top_pid`, `slowest` | System-wide snapshot for `kstats` |
| `struct kstats_proc` | `pid`, `ppid`, `state`, `last_hart`, `name`, `start_tick`, `snapshot_tick`, `cpu_user`, `cpu_kernel`, `sleeps/wakeups/sleep_ticks`, `loads/stores`, `resolved_load/failed_load/resolved_store/failed_store`, `ifaults`, `last_fault`, `last_fault_type`, `last_fault_status`, `size/peak/grows/shrinks`, `dispatches`, `syscalls/invalid/failures` | One process row for `psx` |
| `struct kstats_boot` | `name[24]`, `time` | One boot stage for `kstats boot` |
| `struct kstats_event` | `sequence`, `tick`, `pid`, `type` | One entry of the lifecycle ring |
| `struct kstats_syscalls` | `frequency[KS_SYSCALLS]`, `failures[KS_SYSCALLS]`, `pid`, `top` | Per-PID syscall view for `kstats calls` |

Compile-time limits: `KS_EVENTS 64`, `KS_STAGES 9`, `KS_HARTS 8`, `KS_SYSCALLS 27`, `KS_PROCS 64`. The lifecycle ring itself is a static `events[KS_EVENTS]` array inside `kernel/kstats.c`, not part of the global snapshot.

**Implemented kernel interface** (`kernel/defs.h`, reached from user space through syscalls 23–26):

```c
void ks_boot(int stage, uint64 t);                            /* module 1  */
void ks_boot_end(uint64 t);
void ks_event(struct proc *p, int type);                      /* module 2  */
void ks_sleep(struct proc *p);                                /* module 3  */
void ks_wake(struct proc *p);
void ks_fault(struct proc *p, int type, uint64 addr, int ok);  /* module 4  */
void ks_timer(struct proc *p, int hart, int user);             /* modules 5, 7 */
void ks_clock(uint hart);
int  ks_procs(uint64 userbuf, int capacity);                   /* module 6  */
void ks_size(struct proc *p, uint64 size, int grow);           /* module 8  */
void ks_dispatch(struct proc *p, int hart);                    /* module 9  */
void ks_call(struct proc *p, int num);                         /* module 10 */
void ks_result(struct proc *p, int num, uint64 ret);
int  ks_calls(int pid, uint64 userbuf);
```

**Important integration details:**

1. `SYS_kstats = 23`, `SYS_kprocs = 24`, `SYS_kevents = 25`, `SYS_ksyscalls = 26` are appended after upstream `SYS_sync = 22`, and `kernel/syscall.c` asserts the original numbers at compile time so the upstream ABI cannot drift silently. The handlers are `sys_kstats`, `sys_kprocs`, `sys_kevents` and `sys_ksyscalls`; the latter three live in `kernel/kstats.c`, which calls `ks_procs` / `ks_calls` in `kernel/proc.c`.
2. `kstats_lock` is a **leaf** lock: it is taken only around counter updates and snapshot copies. The documented order is `wait_lock -> p->lock -> kstats_lock` and `tickslock -> kstats_lock`; no other lock is ever acquired while it is held.
3. Snapshots are copied out with `copyout` and a caller-supplied capacity; counters are read into a local snapshot under the lock and formatted afterwards, so no printing or `copyout` happens under a lock.
4. Bounded by construction: `KS_EVENTS = 64`, `KS_SYSCALLS = 27`, `KS_HARTS = 8`, `KS_PROCS = 64`, `NPROC` rows. The ring replaces the oldest entry and process snapshots are capped by the caller's capacity.
5. Per-process counters are reset in `allocproc()`; system-wide lifetime totals live in `struct kstats_global` and survive slot reuse.
6. Nothing is printed from the trap, scheduler or syscall hot paths — only counter and event-ring updates.

## Source-Files Mapping

| Core module | Primary implementation locations |
| -: | :--- |
| 1 | `kernel/main.c` (stage hooks), `kernel/riscv.h`, `kernel/kstats.c` |
| 2 | `kernel/proc.c`, `kernel/kstats.c` |
| 3 | `kernel/proc.c`, `kernel/kstats.c` |
| 4 | `kernel/trap.c`, `kernel/vm.c`, `kernel/kstats.c` |
| 5 | `kernel/trap.c`, `kernel/main.c` (`ks_online`), `kernel/param.h`, `kernel/kstats.c` |
| 6 | `kernel/proc.c` (`ks_procs`), `kernel/kstats.c`, `user/psx.c` |
| 7 | `kernel/trap.c`, `kernel/kstats.c`, `user/psx.c` |
| 8 | `kernel/proc.c`, `kernel/sysproc.c`, `kernel/exec.c`, `kernel/kstats.c`, `user/psx.c` |
| 9 | `kernel/proc.c`, `kernel/kstats.c`, `user/psx.c` |
| 10 | `kernel/syscall.c`, `kernel/kstats.c`, `user/kstats.c` |

Every module shares `kernel/kstats.c` / `kernel/kstats.h`; there are no separate `*mon.c` files, because a single accounting unit keeps the invariants checkable and the lock order simple.

## Repository Layout

```text
KStatsPlus-xv6-RISC-V/
├── kernel/
│   ├── kstats.c              # All accounting: boot, lifecycle, sleep, faults, timers, memory, dispatch, syscalls
│   ├── kstats.h              # ABI v2 structures, KS_* limits, hook prototypes
│   ├── main.c                # Boot stage hooks and per-HART ks_online()
│   ├── proc.c / proc.h       # Lifecycle, sleep/wakeup, dispatch and per-process counters
│   ├── trap.c                # Timer sampling by privilege, scause 12/13/15 classification
│   ├── vm.c                  # vmfault() resolution result reported to kstats
│   ├── syscall.c / syscall.h # Syscall accounting, compile-time ABI assertions, numbers 23-26
│   ├── sysproc.c             # sbrk and other upstream process syscalls (KStats handlers live in kstats.c)
│   ├── exec.c                # Virtual-size peak and shrink tracking
│   └── (remaining upstream xv6 kernel files, unmodified)
├── user/
│   ├── kstats.c              # kstats [boot | faults [PID] | cpu | calls PID]
│   ├── psx.c                 # Process viewer with optional -p PID
│   ├── klog.c                # Lifecycle event viewer
│   ├── kstest.c              # Per-module assertion suite
│   ├── kstats_util.h         # Shared integer/log formatting helpers
│   ├── user.h / usys.pl      # User declarations and ecall stubs
│   └── (remaining upstream xv6 user programs, unmodified)
├── tests/
│   ├── test-kstats.py        # Boots QEMU and asserts kstats/psx/klog output
│   ├── run-upstream.py       # Upstream usertests and crash-recovery harness
│   └── validate.sh           # Format gate + diff check + every QEMU suite
├── docs/
│   ├── IMPLEMENTATION.md     # Code map, ABI, lock order, invariants
│   ├── USER_MANUAL.md        # Commands, build and test steps
│   ├── RESULTS.md            # Measured results and limitations
│   └── evidence/             # Captured logs behind each recorded result
├── .github/workflows/test.yml
├── Makefile
└── README.md
```

This is the actual layout of this repository. There is no separate `kernel/*mon.c` file per module: all accounting is centralized in `kernel/kstats.c` and `kernel/kstats.h`, and subsystem files call into it.

---

# 6. User-Space Output (Captured)

> Captured from a real 1-HART QEMU run; the full logs are in `docs/evidence/`. Counter values naturally differ between runs.

### Overall Statistics

```text
$ kstats
KStats+ - Kernel Monitoring Summary
Boot window: 2586259 time-counter units
Uptime: 2 ticks
Processes created=4 exited=1 reaped=1
Sleep transitions=53 wakeups=51
User faults=0 resolved=0 failed=0 instr=0
Timer interrupts=2
Scheduler dispatches=56
Most-dispatched active PID=1 dispatches=34
Valid syscalls=384 unknown=0 failures=1
```

### Boot Profile (module 1)

```text
$ kstats boot
BOOT-TIME PROFILER - raw RISC-V time-counter units
Allocator: 2521025 (98%)
Virtual memory: 38467 (1%)
Process table: 758 (0%)
Traps: 477 (0%)
Interrupt controller: 888 (0%)
Buffer cache: 1524 (0%)
Inode table: 430 (0%)
File table: 195 (0%)
VirtIO device: 7017 (0%)
Slowest stage: Allocator
Measured stages: 2570781
Boot window: 2586259
Shares use measured stage sum; later fsinit is outside these stages.
```

### Fault Resolution Audit (module 4)

```text
$ kstats faults
FAULT RESOLUTION AUDIT - user load/store classes
Total faults: 0 (load 0 + store 0)
Resolved: 0 (load 0 + store 0)
Failed:   0 (load 0 + store 0)
Instruction faults (separate, always fatal): 0

$ kstats faults 1
PID 1 page faults
  load: 0  store: 0  total: 0
  resolved: load 0 store 0 total 0
  failed:   load 0 store 0 total 0
  instruction faults (separate, always fatal): 0
  last fault: addr=0x0000000000000000 type=none status=n/a
```

### HART Tick Attribution (module 5)

```text
$ kstats cpu
HART TICK ATTRIBUTION
Global uptime: 4 ticks (authoritative hart 0 clock)
Timer interrupts, all HARTs: 4
HART 0: 4 interrupts
Per-HART interrupt sum: 4
Per-HART sum counts every serviced timer interrupt; global uptime
advances only on hart 0, so the two numbers differ by design.
```

### Process Snapshot

```text
$ psx
PID PPID NAME STATE USR-KRN-CPU CPU% VIRT-KB PEAK-KB DISPATCHES HART
1 0 init SLEEPING 0-0 0 16 16 34 0
  sleeps=34 wakes=33 sleeping-ticks=3 grows=1 shrinks=0
  faults load=0 store=0 ok-load=0 bad-load=0 ok-store=0 bad-store=0 instr=0
  last-fault addr=0x0000000000000000 type=none status=n/a
  syscalls=25 unknown=0 failures=1
2 1 sh SLEEPING 0-1 33 20 20 25 0
  sleeps=24 wakes=23 sleeping-ticks=2 grows=1 shrinks=0
  faults load=0 store=0 ok-load=0 bad-load=0 ok-store=0 bad-store=0 instr=0
  last-fault addr=0x0000000000000000 type=none status=n/a
  syscalls=110 unknown=0 failures=0
10 2 psx RUNNING 0-0 0 28 84 6 0
  sleeps=5 wakes=5 sleeping-ticks=0 grows=1 shrinks=1
  faults load=0 store=0 ok-load=0 bad-load=0 ok-store=0 bad-store=0 instr=0
  last-fault addr=0x0000000000000000 type=none status=n/a
  syscalls=3 unknown=0 failures=0
State summary (displayed processes): USED=0 SLEEPING=2 RUNNABLE=0 RUNNING=1 ZOMBIE=0
CPU% samples user plus kernel timer ticks; memory is virtual size, not resident RAM.
```

### Lifecycle History (module 2)

```text
$ klog
SEQ TICK PID EVENT (most recent 64 entries)
1 0 1 CREATE
2 1 2 CREATE
3 2 3 CREATE
4 2 3 EXIT
5 2 3 REAP
6 2 4 CREATE
7 2 4 EXIT
8 2 4 REAP
9 2 5 CREATE
10 2 5 EXIT
11 2 5 REAP
```

### System-Call Frequency (module 10)

```text
$ kstats calls 1
PID 1 - SYSCALL FREQUENCY LEDGER (failures)
fork 1 (0)
wait 1 (0)
dup 2 (0)
open 2 (1)
write 18 (0)
mknod 1 (0)
Most-used syscall: write
```

### Rejected Arguments

```text
$ psx -p abc
usage: psx [-p PID]
$ psx -p 2147483647
PID PPID NAME STATE USR-KRN-CPU CPU% VIRT-KB PEAK-KB DISPATCHES HART
psx: PID not found
$ kstats calls -1
kstats: PID unavailable or invalid
$ kstats faults -1
kstats: PID unavailable or invalid
```

---

# 7. Build & Run Plan

## Prerequisites

- WSL2 + Ubuntu on Windows, or a supported Linux environment.
- RISC-V cross-compiler, GNU Make, QEMU RISC-V system emulator, Git and Perl.
- The official [MIT xv6-RISC-V repository](https://github.com/mit-pdos/xv6-riscv).

**Install the toolchain (Ubuntu/WSL2):**

```bash
sudo apt update
sudo apt install -y build-essential gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu \
                    qemu-system-misc bc python3 git
```

`qemu-system-misc` provides `qemu-system-riscv64` on Ubuntu; the older `qemu-system-riscv` package name does not exist. `bc` is used by the Makefile's QEMU version check. The pinned upstream baseline commit is recorded in `XV6_UPSTREAM.md`.

**Build and run:**

```bash
make clean
make -j$(nproc) kernel/kernel fs.img
make qemu            # 1 HART
make CPUS=3 qemu     # 3 HARTs
make CPUS=8 qemu     # 8 HARTs
```

Exit QEMU with `Ctrl-a x`.

**Shell demonstration (all commands below are implemented):**

```text
$ kstats
$ kstats boot
$ kstats faults
$ kstats cpu
$ psx
$ psx -p 2
$ klog
$ kstats calls 1
$ kstest 1
$ usertests
```

**Automated validation:**

```bash
bash tests/validate.sh          # format gate, diff check, module tests on 1/3/8 HARTs, upstream suites
python3 tests/test-kstats.py    # module assertions on one boot
python3 tests/run-upstream.py   # upstream usertests and crash recovery
```

`tests/validate.sh` exits non-zero if any gate fails. It needs only the packages above plus the cross-compiler, and it writes a normalized log to `test-xv6.out` (git-ignored).

---

# 8. Test & Acceptance Plan

Every row below is exercised by `user/kstest.c` and the runners in `tests/`; the measured outcome for each row is recorded in [`docs/RESULTS.md`](docs/RESULTS.md) with the corresponding log in `docs/evidence/`.

| # | Module | Repeatable test | Acceptance evidence |
| -: | :--- | :--- | :--- |
| 1 | Boot-Time | Reboot QEMU | Stage times present; slowest-stage calculation correct |
| 2 | Lifecycle | Fork, exit, wait | Create/exit/reap counts plus recent PID events |
| 3 | Sleep/Wakeup | Use pause or blocking I/O | Transition counts and sleeping ticks increase |
| 4 | Fault ledger | Lazy allocation, then bad access in child | Resolved and failed fault categories distinguished |
| 5 | HART ticks | Observe after a delay, multi-HART run | Uptime increases; per-HART counters sum to the interrupt total |
| 6 | Process census | Start children and use `psx -p` | Correct PID/state filtering and state summary |
| 7 | CPU metering | Compare CPU-bound and sleeping processes | CPU-bound process gains more user samples; syscall loop gains kernel samples |
| 8 | Virtual footprint | Grow/shrink via `sbrk` | Current virtual size changes; peak is retained |
| 9 | Dispatch recorder | Run multiple short or yielding tasks | Per-process dispatch counts increase |
| 10 | Syscall ledger | Repeat common syscalls and errors | Per-type frequency and classified failures change |

### Cross-Module Validation

- Check all original xv6 commands (`ls`, `echo`, `cat`, `sh`) still operate.
- Run official `usertests` only after integrating the full project; save its actual output.
- Test with multiple HARTs and verify counters do not race, overflow small arrays or deadlock.
- Reboot and verify statistics reset appropriately.
- Check invalid PIDs, small output buffers, unknown syscalls and empty event logs.
- Keep screenshots, test commands, emulator configuration and the baseline Git commit hash.

### Success Criteria

A module is **complete** only when (1) its kernel hook exists, (2) its extension is implemented, (3) a user-facing query works, (4) a repeatable test demonstrates change, and (5) the combined xv6 system still boots.

---

# 9. Group Responsibilities and Integration Workflow

Every member owns **two core modules, their two mini-extensions, tests and documentation**. All modules are integrated into **one** shared xv6 repository.

| Member | Core modules | Deliverables |
| :--- | :--- | :--- |
| **Haseeb Khan** (`BCS-F24-E33`) | 1, 6 | Boot timings, stage ranking, `psx` core/filters, tests |
| **Ibraheem Zain** (`BCS-F24-E02`) | 2, 7 | Lifecycle counters/events, CPU sampled ticks/%, tests |
| **Huzaifa Ikram** (`BCS-F24-E18`) | 3, 8 | Sleep counters/duration, memory current/peak, tests |
| **Sajid** (`BCS-F24-E35`) | 5, 10 | Uptime/per-HART counters, syscall-frequency report, tests |
| **Abu Bakar** (`BCS-F24-E25`) | 4, 9 | Fault classification, dispatch/last-HART monitoring, tests |

### Safe Git Workflow

1. Choose one official xv6 baseline commit and commit it before modifications.
2. Define shared headers, event fields, syscall numbers and output formats **before** members edit overlapping kernel files.
3. Create one branch per feature (`feature/boot-profiler`, `feature/process-info`, etc.).
4. Merge one tested branch at a time; do not overwrite everyone's `proc.c` or `proc.h` with separate copies.
5. Run `make qemu` and focused tests after each merge.
6. Run full regression tests and capture screenshots before claiming completion.

---

# 10. Design Boundaries and Technical Accuracy

- **Memory:** `p->sz` measures virtual address-space size. Physical resident pages require separate page-table inspection; no such claim is made by this project.
- **CPU time:** Timer-interrupt sampling is approximate; it is not nanosecond-level CPU accounting.
- **Context switches:** The dispatch counter tracks scheduler selections; it is not a hardware context-switch metric.
- **Uptime vs interrupts:** Global `ticks` and per-HART interrupt totals represent different quantities.
- **Page faults:** Initial coverage is user load/store page faults, not all possible exception classes.
- **Process history:** A bounded event ring may overwrite old entries. Lifetime totals remain intact.
- **System-call failures:** Negative return values are treated as failures only where that syscall's interface defines them as errors.
- **Kernel stability:** Existing xv6 behavior should remain unchanged; hooks should only observe and report statistics.
- **Version compatibility:** The reviewed official xv6 source uses specific `proc.c`, `trap.c` and `vmfault()` interfaces. Pin and inspect the actual checkout before integrating earlier KStats code.
- **Boot stages:** `virtio_disk_init()` is a device-initialization stage in `main.c`, whereas `fsinit()` is performed later; the example does not claim to time every file-system initialization activity.
- **Diagram arrows:** Hardware and workloads trigger kernel activity; hooks update statistics; user commands query read-only snapshots through system calls. The instrumentation does **not** control the emulator hardware.

---

# 11. Current Status

| Component | Status |
| :--- | :--- |
| Ten core-module selection | **Defined** |
| Ten mini-extension requirements | **Defined** |
| Five-member allocation | **Defined** |
| Architecture / module flows | **Documented** |
| Combined kernel implementation (modules 1–10) | **Implemented** in `kernel/kstats.c`/`kernel/kstats.h` with hooks in `main.c`, `proc.c`, `trap.c`, `vm.c`, `syscall.c`, `sysproc.c`, `exec.c` |
| User interfaces (`kstats`, `psx`, `klog`) | **Implemented** and exercised under QEMU, including invalid and edge-case arguments |
| Module self-tests (`user/kstest.c`) | **Implemented**; 129 / 131 / 136 assertions pass on 1 / 3 / 8 HARTs |
| `make qemu` + upstream `usertests` + crash recovery | **Verified** under QEMU; evidence in `docs/evidence/` |
| Clean build and clang-format 22.1.8 gate | **Verified** (`make fmt` produces no further changes) |
| CI (`.github/workflows/test.yml`) | **Implemented**: build, formatting gate and module tests on 1/3/8 HARTs |

This README is the project specification. It is kept in step with the code: measured
results, toolchain versions and limitations are recorded in `docs/RESULTS.md`, and the
implementation map, ABI and locking rules are in `docs/IMPLEMENTATION.md`.

---

# 12. Final Goal

```text
Official MIT xv6-RISC-V Kernel
            +
      10 Core Modules
            +
     10 Mini-Extensions
            +
  Readable Commands + Tests
            =
         KStats+
Advanced Kernel & Process Monitoring
```

KStats+ aims to give OS students one focused, demonstrable kernel project that covers the lifecycle of a process, sleeping and scheduling, memory activity, traps, uptime, CPU activity and system calls—while keeping the code small enough to maintain and explain in a final viva.

For commands, test cases and final viva preparation see [docs/USER_MANUAL.md](docs/USER_MANUAL.md). Measured outputs and evidence logs are recorded in [docs/RESULTS.md](docs/RESULTS.md).

## References

- [MIT xv6-RISC-V official source](https://github.com/mit-pdos/xv6-riscv)
- [Official `kernel/main.c`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/main.c)
- [Official `kernel/proc.c`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/proc.c)
- [Official `kernel/proc.h`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/proc.h)
- [Official `kernel/trap.c`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/trap.c)
- [Official `kernel/syscall.c`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/syscall.c)
- [Official `kernel/syscall.h`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/syscall.h)
- [Official `kernel/sysproc.c`](https://github.com/mit-pdos/xv6-riscv/blob/riscv/kernel/sysproc.c)

> Documentation structure inspired by a supplied NexusXv6 example, but KStats+ has its own **different module selection, focused monitoring architecture and separately written content**.
