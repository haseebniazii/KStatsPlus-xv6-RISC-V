#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "kernel/syscall.h"
#include "user/user.h"
#include "user/kstats_util.h"

static struct kstats_global g0, g1;
static struct kstats_proc rows[KS_PROCS], a, b;
static struct kstats_syscalls c0, c1;
static struct kstats_event events[KS_EVENTS];
static int checks, self;

static void
check(int condition, char *name)
{
  if (!condition) {
    printf("KSTEST FAIL: %s\n", name);
    exit(1);
  }
  printf("ok %d - %s\n", ++checks, name);
}

static int
find(int pid, struct kstats_proc *out)
{
  int n = kprocs(rows, KS_PROCS);
  if (n < 0)
    return 0;
  for (int i = 0; i < n; i++) {
    if (rows[i].pid == pid) {
      *out = rows[i];
      return 1;
    }
  }
  return 0;
}

static void
mine(struct kstats_proc *p)
{
  if (!find(self, p)) {
    printf("KSTEST FAIL: self snapshot\n");
    exit(1);
  }
}

static void
zombie(int pid, struct kstats_proc *p)
{
  for (int i = 0; i < 40; i++) {
    if (find(pid, p) && p->state == 5)
      return;
    pause(1);
  }
  printf("KSTEST FAIL: child did not become zombie\n");
  exit(1);
}

// Assert that a monotonically increasing counter actually grew, and print the
// observed transition as evidence.
static void
check_grew(uint64 before, uint64 after, char *name)
{
  if (after <= before) {
    printf("KSTEST FAIL: %s (%lu -> %lu)\n", name, before, after);
    exit(1);
  }
  printf("ok %d - %s (%lu -> %lu)\n", ++checks, name, before, after);
}

static void
reap(int pid, int status)
{
  int actual = -100;
  check(wait(&actual) == pid && actual == status, "child exit status and reap");
}

static uint64
unknown(void)
{
  register uint64 a7 asm("a7") = 9999;
  register uint64 a0 asm("a0");
  asm volatile("ecall" : "=r"(a0) : "r"(a7) : "memory");
  return a0;
}

// Spin in user mode until this process collects a user CPU sample, bounded by
// a deadline so a broken sampler cannot hang the suite.
static void
spin_user(void)
{
  struct kstats_proc before;
  volatile uint64 x = 0;
  mine(&before);
  uint start = uptime();
  while (uptime() - start < 60) {
    for (volatile int i = 0; i < 20000; i++)
      x += i;
    mine(&b);
    if (b.cpu_user > before.cpu_user)
      return;
  }
}

// Spin almost entirely inside the kernel (page allocation and deallocation
// syscalls) until a kernel CPU sample is collected, bounded by a deadline.
static void
spin_kernel(void)
{
  struct kstats_proc before;
  mine(&before);
  uint start = uptime();
  while (uptime() - start < 60) {
    for (int i = 0; i < 16; i++)
      sbrk(4096);
    for (int i = 0; i < 16; i++)
      sbrk(-4096);
    mine(&b);
    if (b.cpu_kernel > before.cpu_kernel)
      return;
  }
}

int
main(int argc, char **argv)
{
  int expected_harts = argc == 2 ? ks_pid(argv[1]) : 1;
  if (argc == 3 && !strcmp(argv[1], "exec-stat")) {
    // Helper mode: report this process's own row after a successful exec.
    int fd = ks_pid(argv[2]);
    struct kstats_proc row;
    if (fd < 0 || !find(getpid(), &row))
      exit(1);
    if (write(fd, &row, sizeof(row)) != sizeof(row))
      exit(1);
    exit(0);
  }
  if (argc > 2 || expected_harts < 1 || expected_harts > KS_HARTS) {
    fprintf(2, "usage: kstest [expected-harts:1..8]\n");
    exit(1);
  }
  self = getpid();

  // ---- Module 1: Boot-Time Profiler -------------------------------------
  check(kstats(&g0) == 0 && g0.version == KS_VERSION, "snapshot ABI version");
  uint64 sum = 0, shares = 0;
  int slowest = 0;
  for (int i = 0; i < KS_STAGES; i++) {
    check(g0.boot[i].time > 0 && g0.boot[i].name[0], "measured boot stage");
    sum += g0.boot[i].time;
    if (g0.boot[i].time > g0.boot[slowest].time)
      slowest = i;
    shares += g0.boot_sum ? 100 * g0.boot[i].time / g0.boot_sum : 0;
  }
  int unique_stages = 1;
  for (int i = 0; i < KS_STAGES; i++)
    for (int j = i + 1; j < KS_STAGES; j++)
      if (!strcmp(g0.boot[i].name, g0.boot[j].name))
        unique_stages = 0;
  check(unique_stages, "boot stage names are unique");
  check(sum == g0.boot_sum && sum <= g0.boot_window,
        "boot stage sum matches measured total and fits the boot window");
  check(g0.slowest == slowest && g0.slowest >= 0 && g0.slowest < KS_STAGES,
        "reported slowest stage has the maximum measured duration");
  check(shares <= 100 && shares > 100 - KS_STAGES,
        "integer stage percentages are consistent with the measured sum");

  // ---- Module 6: Live Process Census ------------------------------------
  mine(&a);
  check(a.pid == self && a.ppid > 0 && !strcmp(a.name, "kstest") &&
          a.state == 4,
        "PID PPID name and RUNNING state");

  // ---- Module 2: Process Lifecycle Monitor ---------------------------------------
  kstats(&g0);
  int pid = fork();
  if (pid == 0)
    exit(23);
  check(pid > 0, "fork workload");
  reap(pid, 23);
  kstats(&g1);
  check(g1.created == g0.created + 1 && g1.exited == g0.exited + 1 &&
          g1.reaped == g0.reaped + 1,
        "successful create exit reap totals");

  int n = kevents(events, KS_EVENTS), seen = 0;
  uint64 prev_seq = 0, prev_tick = 0;
  for (int i = 0; i < n; i++) {
    if (events[i].pid != pid)
      continue;
    seen++;
    check(events[i].type == seen, "PID lifecycle event order CREATE EXIT REAP");
    check(events[i].sequence > prev_seq, "lifecycle sequence increases");
    check(events[i].tick >= prev_tick, "lifecycle timestamps are ordered");
    prev_seq = events[i].sequence;
    prev_tick = events[i].tick;
  }
  check(seen == 3, "complete PID lifecycle history");

  // ---- Module 3: Sleep/Wakeup Activity Monitor ---------------------------------------
  mine(&a);
  pause(3);
  mine(&b);
  check(b.sleeps > a.sleeps && b.wakeups > a.wakeups &&
          b.sleep_ticks >= a.sleep_ticks + 3,
        "per-PID sleep wake counts and sleeping ticks");
  kstats(&g1);
  check(g1.sleeps > g0.sleeps && g1.wakeups > g0.wakeups,
        "global sleep wake counters");

  // A process that never blocks must not receive fabricated sleep events.
  pid = fork();
  if (pid == 0) {
    uint start = uptime();
    while (uptime() - start < 2)
      getpid();
    exit(0);
  }
  check(pid > 0, "non-sleeping child creation");
  zombie(pid, &a);
  check(a.sleeps == 0 && a.wakeups == 0 && a.sleep_ticks == 0,
        "process that never sleeps has no sleep accounting");
  reap(pid, 0);

  // Controlled blocking: the child cannot wake until the parent writes.
  int wakegate[2];
  check(pipe(wakegate) == 0, "wakeup gate pipe");
  pid = fork();
  if (pid == 0) {
    char token;
    close(wakegate[1]);
    int got = read(wakegate[0], &token, 1);
    exit(got == 1 ? 0 : 1);
  }
  check(pid > 0, "blocked child creation");
  close(wakegate[0]);
  int sleeping = 0;
  for (int tries = 0; tries < 20 && !sleeping; tries++) {
    if (find(pid, &a) && a.state == 2)
      sleeping = 1;
    else
      pause(1);
  }
  check(sleeping, "blocked child reaches SLEEPING");
  uint64 old_wakeups = a.wakeups, old_sleeps = a.sleeps;
  check(write(wakegate[1], "x", 1) == 1, "wake blocked child through pipe");
  close(wakegate[1]);
  zombie(pid, &b);
  check(b.wakeups == old_wakeups + 1 && b.sleeps == old_sleeps &&
          b.sleep_ticks >= a.sleep_ticks,
        "single controlled wakeup is accounted exactly once");
  reap(pid, 0);

  // A kill must wake a blocked child and keep sleep accounting consistent.
  int killgate[2];
  check(pipe(killgate) == 0, "kill gate pipe");
  pid = fork();
  if (pid == 0) {
    char token;
    close(killgate[1]);
    read(killgate[0], &token, 1);
    exit(0);
  }
  check(pid > 0, "killable child creation");
  close(killgate[0]);
  sleeping = 0;
  for (int tries = 0; tries < 20 && !sleeping; tries++) {
    if (find(pid, &a) && a.state == 2)
      sleeping = 1;
    else
      pause(1);
  }
  check(sleeping, "killable child reaches SLEEPING");
  check(kill(pid) == 0, "kill sleeping child");
  zombie(pid, &b);
  check(b.wakeups > a.wakeups && b.sleep_ticks >= a.sleep_ticks,
        "kill-induced wakeup accounted");
  reap(pid, -1);
  close(killgate[1]);

  // ---- Module 8: Virtual Footprint Tracker -----------------------------------------
  mine(&a);
  char *memory = sbrklazy(8192);
  check(memory != SBRK_ERROR, "lazy virtual allocation");
  mine(&b);
  check(b.size == a.size + 8192 && b.peak >= b.size && b.grows == a.grows + 1,
        "lazy growth updates size peak and grow count");

  // ---- Module 4: Fault Resolution Audit --------------------------------------------
  mine(&a);
  volatile char *v = memory;
  check(v[0] == 0, "lazy load is zero-filled (resolved load fault)");
  v[4096] = 7;
  mine(&b);
  check(b.loads == a.loads + 1 && b.resolved_load == a.resolved_load + 1 &&
          b.failed_load == a.failed_load,
        "resolved load fault counted once in its own class");
  check(b.stores == a.stores + 1 && b.resolved_store == a.resolved_store + 1 &&
          b.failed_store == a.failed_store,
        "resolved store fault counted once in its own class");
  check(b.last_fault == (uint64)(memory + 4096) &&
          b.last_fault_type == KS_FAULT_STORE &&
          b.last_fault_status == KS_FAULT_RESOLVED,
        "last fault records address type and resolved status");
  check(b.loads == b.resolved_load + b.failed_load &&
          b.stores == b.resolved_store + b.failed_store,
        "per-process fault class invariants");

  check(sbrk(-8192) != SBRK_ERROR, "release lazy virtual memory");

  // Invalid access must fail and still kill the process, per xv6 semantics.
  kstats(&g0);
  mine(&b);
  uint64 parent_loads = b.loads, parent_stores = b.stores;
  for (int store = 0; store < 2; store++) {
    pid = fork();
    if (pid == 0) {
      volatile char *bad = (char *)0x4000000000UL;
      if (store)
        *bad = 1;
      else {
        volatile char x = *bad;
        (void)x;
      }
      exit(77);
    }
    check(pid > 0, "invalid-access child creation");
    zombie(pid, &a);
    if (store)
      check(a.failed_store == 1 && a.resolved_store == 0 && a.stores == 1 &&
              a.ifaults == 0,
            "invalid store fault is classified as failed");
    else
      check(a.failed_load == 1 && a.resolved_load == 0 && a.loads == 1 &&
              a.ifaults == 0,
            "invalid load fault is classified as failed");
    check(a.last_fault == 0x4000000000UL &&
            a.last_fault_status == KS_FAULT_UNRESOLVED,
          "failed fault records address and failed status");
    reap(pid, -1);
  }

  // Instruction page faults belong to their own class.
  pid = fork();
  if (pid == 0) {
    void (*bad)(void) = (void (*)(void))0x4000000000UL;
    bad();
    exit(78);
  }
  check(pid > 0, "instruction-fault child creation");
  zombie(pid, &a);
  check(a.ifaults == 1 && a.loads == 0 && a.stores == 0,
        "instruction fault counted separately from load and store classes");
  reap(pid, -1);

  kstats(&g1);
  check(g1.failed >= g0.failed + 2 && g1.ifaults >= g0.ifaults + 1,
        "failed and instruction faults survive child reaping");
  check(g1.faults == g1.loads + g1.stores &&
          g1.resolved == g1.resolved_load + g1.resolved_store &&
          g1.failed == g1.failed_load + g1.failed_store &&
          g1.faults == g1.resolved + g1.failed,
        "global fault invariants hold");
  mine(&b);
  check(b.loads == parent_loads && b.stores == parent_stores,
        "child faults are never attributed to the parent process");

  // ---- Module 5: HART Tick Attribution --------------------
  kstats(&g0);
  pause(3);
  kstats(&g1);
  sum = 0;
  for (int i = 0; i < KS_HARTS; i++)
    sum += g1.hart[i];
  check(g1.uptime >= g0.uptime + 3, "global uptime advances monotonically");
  check(g1.interrupts > g0.interrupts, "total timer interrupts increase");
  check(sum == g1.interrupts, "per-HART interrupt sum equals total interrupts");
  check(g1.harts == expected_harts,
        "reported HART count matches configuration");
  int monotonic = 1;
  for (int i = 0; i < KS_HARTS; i++)
    if (g1.hart[i] < g0.hart[i])
      monotonic = 0;
  check(monotonic, "per-HART interrupt counters never decrease");
  for (int i = 0; i < expected_harts; i++)
    check(g1.hart[i] > 0, "configured HART serviced timer interrupts");
  int inactive = 0;
  for (int i = expected_harts; i < KS_HARTS; i++)
    inactive += g1.hart[i] != 0;
  check(inactive == 0, "inactive HARTs have no fabricated interrupt counts");

  // ---- Module 6: Live Process Census --------------------------------
  pid = fork();
  if (pid == 0)
    exit(0);
  check(pid > 0, "snapshot child creation");
  zombie(pid, &a);
  check(a.ppid == self && a.state == 5 && a.name[0],
        "child row reports parent PID name and zombie state");
  mine(&b);
  int rown = kprocs(rows, KS_PROCS), duplicates = 0;
  for (int i = 0; i < rown; i++)
    if (rows[i].pid == self)
      duplicates++;
  check(rown > 0 && duplicates == 1,
        "process table snapshot has exactly one row per live PID");
  reap(pid, 0);

  // ---- Module 7: Privilege-Split CPU Metering ---------------------------
  mine(&a);
  spin_user();
  mine(&b);
  check_grew(a.cpu_user, b.cpu_user, "user-mode samples counted as user CPU");
  check(b.cpu_kernel >= a.cpu_kernel, "kernel CPU never decreases");
  check(ks_percent(&b) <= 100, "CPU percentage is bounded by 100");
  mine(&a);
  spin_kernel();
  mine(&b);
  check_grew(a.cpu_kernel, b.cpu_kernel,
             "kernel-mode samples counted as kernel CPU");
  check(b.cpu_user >= a.cpu_user && b.cpu_kernel > 0,
        "split CPU counters stay consistent");

  memset(&a, 0, sizeof(a));
  check(ks_percent(&a) == 0, "zero elapsed CPU utilization guard");

  // ---- Module 8: Virtual Footprint Tracker --------------------------
  mine(&a);
  check(sbrk(4096) != SBRK_ERROR && sbrklazy(8192) != SBRK_ERROR,
        "eager and lazy memory growth");
  mine(&b);
  check(b.size == a.size + 12288 && b.peak >= b.size && b.grows == a.grows + 2,
        "virtual size peak and successful growth counts");
  uint64 peak = b.peak;
  check(sbrk(-12288) != SBRK_ERROR, "memory shrink");
  mine(&b);
  check(b.size == a.size && b.peak == peak && b.shrinks == a.shrinks + 1,
        "shrinking preserves lifetime peak");

  pid = fork();
  if (pid == 0)
    exit(0);
  check(pid > 0, "fork inheritance child creation");
  zombie(pid, &a);
  mine(&b);
  check(a.size == b.size && a.peak == a.size && a.grows == 0 && a.shrinks == 0,
        "fork starts independent size and peak accounting");
  reap(pid, 0);

  int ep[2];
  check(pipe(ep) == 0, "exec report pipe");
  pid = fork();
  if (pid == 0) {
    char fdbuf[8];
    int fd = ep[1];
    if (fd >= 10) {
      fdbuf[0] = '0' + fd / 10;
      fdbuf[1] = '0' + fd % 10;
      fdbuf[2] = 0;
    } else {
      fdbuf[0] = '0' + fd;
      fdbuf[1] = 0;
    }
    close(ep[0]);
    sbrk(65536);
    char *args[] = {"/kstest", "exec-stat", fdbuf, 0};
    exec("/kstest", args);
    exit(127);
  }
  check(pid > 0, "exec child creation");
  close(ep[1]);
  n = read(ep[0], &a, sizeof(a));
  close(ep[0]);
  check(n == sizeof(a) && a.pid == pid && a.name[0] && a.size > 0,
        "exec reports a fresh live snapshot from the child");
  check(a.peak > a.size && a.shrinks >= 1,
        "exec shrink is counted and lifetime peak is retained");
  reap(pid, 0);

  // ---- Module 9: Scheduler Dispatch Recorder -----------------------------------
  mine(&a);
  for (int i = 0; i < 3; i++)
    pause(1);
  mine(&b);
  check(b.dispatches >= a.dispatches + 3 && b.last_hart >= 0 &&
          b.last_hart < KS_HARTS,
        "scheduler dispatches increase and last HART is valid");
  kstats(&g1);
  check(g1.top_pid > 0 && g1.top_dispatches > 0 &&
          g1.dispatches >= g1.top_dispatches,
        "global dispatch total and most-dispatched active PID");

  // ---- Module 10: Syscall Frequency Ledger -------------------------------------
  mine(&a);
  kstats(&g0);
  check(ksyscalls(self, &c0) == 0, "syscall frequency snapshot");
  getpid();
  getpid();
  getpid();
  check(open("/missing-kstats-file", O_RDONLY) == -1 && close(-1) == -1,
        "controlled syscall failures");
  check(unknown() == (uint64)-1,
        "unknown syscall preserves original error return");
  check(ksyscalls(self, &c1) == 0, "second syscall frequency snapshot");
  check(c1.frequency[SYS_getpid] == c0.frequency[SYS_getpid] + 3 &&
          c1.frequency[SYS_open] == c0.frequency[SYS_open] + 1 &&
          c1.failures[SYS_open] == c0.failures[SYS_open] + 1 &&
          c1.failures[SYS_close] == c0.failures[SYS_close] + 1 &&
          c1.failures[SYS_getpid] == 0,
        "exact per-syscall frequencies and error buckets");
  int top = 0;
  for (int i = 1; i < KS_SYSCALLS; i++)
    if (c1.frequency[i] > c1.frequency[top])
      top = i;
  check(c1.top == top, "most-used syscall selection");
  mine(&b);
  kstats(&g1);
  check(b.invalid == a.invalid + 1 && b.failures >= a.failures + 2 &&
          g1.invalid == g0.invalid + 1 && g1.failures >= g0.failures + 2,
        "per-PID and global unknown/error totals");

  // ---- Snapshot boundary handling ---------------------------------------
  check(kstats(0) == -1 && kstats((void *)0x4000000000UL) == -1 &&
          kstats((void *)main) == -1,
        "null out-of-range and read-only snapshot pointers");
  check(kprocs(rows, -1) == -1 && kprocs(rows, KS_PROCS + 1) == -1 &&
          kevents(events, -1) == -1 && kevents(events, KS_EVENTS + 1) == -1,
        "negative and excessive buffer capacities");
  check(kprocs(0, 0) == 0 && kevents(0, 0) == 0, "zero-capacity snapshots");
  check(ksyscalls(-1, &c0) == -1 && ksyscalls(2147483647, &c0) == -1,
        "invalid and nonexistent PIDs");
  check(kstats((void *)(sbrk(0) - 1)) == -1 && kprocs(0, 1) == -1 &&
          kevents(0, 1) == -1 && ksyscalls(self, 0) == -1,
        "bounded output regions");
  struct {
    uint64 left;
    struct kstats_proc row;
    uint64 right;
  } guard;
  guard.left = 123;
  guard.right = 456;
  check(kprocs(&guard.row, 1) == 1 && guard.left == 123 && guard.right == 456,
        "one-row snapshot cannot overrun caller buffer");

  // ---- Process slot reuse ------------------------------------------------
  int reused = 0;
  for (int i = 0; i < 40; i++) {
    pid = fork();
    if (pid == 0) {
      int me = getpid();
      if (ksyscalls(me, &c0) || c0.frequency[SYS_fork] || c0.failures[SYS_open])
        exit(1);
      if (!find(me, &a) || a.invalid || a.loads || a.stores || a.peak != a.size)
        exit(1);
      exit(0);
    }
    if (pid < 0)
      break;
    int status;
    if (wait(&status) == pid && status == 0)
      reused++;
  }
  check(reused == 40,
        "40 reused child slots start with independent accounting");

  // ---- Bounded event ring ------------------------------------------------
  n = kevents(events, KS_EVENTS);
  check(n == KS_EVENTS && events[0].sequence > 1,
        "bounded lifecycle ring overwrites oldest records");
  int ring_ok = 1;
  for (int i = 1; i < n; i++)
    if (events[i].sequence != events[i - 1].sequence + 1 ||
        events[i].tick < events[i - 1].tick)
      ring_ok = 0;
  check(ring_ok,
        "event ring sequence and timestamps remain ordered after wrap");

  // ---- Process table exhaustion -----------------------------------------
  int gate[2], held = 0;
  check(pipe(gate) == 0, "process exhaustion gate");
  for (int i = 0; i <= KS_PROCS; i++) {
    pid = fork();
    if (pid == 0) {
      char token;
      close(gate[1]);
      int got = read(gate[0], &token, 1);
      exit(got == 1 ? 0 : 1);
    }
    if (pid < 0)
      break;
    held++;
  }
  check(pid == -1 && held > 0, "process table exhaustion returns fork failure");
  kstats(&g0);
  n = kevents(events, KS_EVENTS);
  uint64 last_sequence = events[n - 1].sequence;
  check(fork() == -1, "repeat fork at exhausted capacity");
  kstats(&g1);
  n = kevents(events, KS_EVENTS);
  check(events[n - 1].sequence == last_sequence && g1.created == g0.created &&
          g1.exited == g0.exited && g1.reaped == g0.reaped,
        "failed fork does not create lifecycle events or totals");
  for (int i = 0; i < held; i++) {
    if (write(gate[1], "x", 1) != 1)
      exit(1);
  }
  close(gate[0]);
  close(gate[1]);
  int released = 1;
  for (int i = 0; i < held; i++) {
    int status;
    if (wait(&status) <= 0 || status)
      released = 0;
  }
  check(released, "all exhaustion children released and reaped");

  // ---- Snapshot copies run without monitor locks -------------------------
  char *lazyout = sbrklazy(16384);
  check(lazyout != SBRK_ERROR && kprocs((void *)lazyout, KS_PROCS) > 0,
        "snapshot into lazily allocated user pages");
  check(sbrk(-16384) != SBRK_ERROR, "release lazy snapshot buffer");

  // ---- Concurrent monitor workers ---------------------------------------
  for (int i = 0; i < 4; i++) {
    pid = fork();
    if (pid == 0) {
      for (int j = 0; j < 200; j++) {
        getpid();
        if (j % 20 == 0) {
          if (sbrk(4096) == SBRK_ERROR || sbrk(-4096) == SBRK_ERROR)
            exit(1);
          if (kstats(&g0) || kprocs(rows, KS_PROCS) < 1 ||
              kevents(events, KS_EVENTS) < 1)
            exit(1);
        }
      }
      exit(0);
    }
    check(pid > 0, "concurrent monitor worker started");
  }
  for (int i = 0; i < 4; i++) {
    int status;
    check(wait(&status) > 0 && status == 0,
          "concurrent monitor worker completed");
  }
  printf("KSTEST: ALL TESTS PASSED (%d checks)\n", checks);
  exit(0);
}
