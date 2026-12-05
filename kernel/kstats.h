#ifndef XV6_KSTATS_H
#define XV6_KSTATS_H

// Shared kernel/user ABI. Include types.h first. All times are unsigned ticks
// except boot measurements, which use raw RISC-V time-counter units.
#define KS_VERSION  2
#define KS_EVENTS   64
#define KS_HARTS    8
#define KS_STAGES   9
#define KS_SYSCALLS 27
#define KS_PROCS    64

// Process Lifecycle Monitor (module 2): event types.
#define KS_CREATE 1
#define KS_EXIT   2
#define KS_REAP   3

// Fault Resolution Audit (module 4): page-fault classes. Instruction faults get their own class so the
// load/store invariants below always hold.
#define KS_FAULT_NONE  0
#define KS_FAULT_LOAD  1
#define KS_FAULT_STORE 2
#define KS_FAULT_INSTR 3

// Fault Resolution Audit (module 4): resolution status.
#define KS_FAULT_UNRESOLVED 0
#define KS_FAULT_RESOLVED   1

struct kstats_boot {
  char name[24];
  uint64 time;
};

// System-wide counters. Fault invariants for the load/store classes:
//   faults   == loads + stores
//   resolved == resolved_load + resolved_store
//   failed   == failed_load + failed_store
//   faults   == resolved + failed
//   loads    == resolved_load + failed_load
//   stores   == resolved_store + failed_store
// `ifaults` is a separate class and is deliberately not part of `faults`.
struct kstats_global {
  uint64 version, uptime, boot_window, boot_sum;
  struct kstats_boot boot[KS_STAGES];
  uint64 created, exited, reaped, sleeps, wakeups;
  uint64 faults, loads, stores, resolved, failed;
  uint64 resolved_load, failed_load, resolved_store, failed_store, ifaults;
  uint64 interrupts, hart[KS_HARTS];
  uint64 dispatches, syscalls, invalid, failures;
  uint64 top_dispatches;
  int top_pid, slowest, harts;
};

// Per-process counters, protected by the KStats lock and reset on slot reuse.
struct kstats_proc {
  int pid, ppid, state, last_hart;
  char name[16];
  uint64 start_tick, snapshot_tick;
  uint64 cpu_user, cpu_kernel;
  uint64 sleeps, wakeups, sleep_ticks;
  uint64 loads, stores;
  uint64 resolved_load, failed_load, resolved_store, failed_store, ifaults;
  uint64 last_fault;     // last faulting user virtual address
  int last_fault_type;   // KS_FAULT_*
  int last_fault_status; // KS_FAULT_RESOLVED / KS_FAULT_UNRESOLVED
  uint64 size, peak, grows, shrinks;
  uint64 dispatches, syscalls, invalid, failures;
};

struct kstats_event {
  uint64 sequence, tick;
  int pid, type;
};

struct kstats_syscalls {
  uint64 frequency[KS_SYSCALLS], failures[KS_SYSCALLS];
  int pid, top;
};
#endif
