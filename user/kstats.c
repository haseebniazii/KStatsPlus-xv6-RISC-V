#include "kernel/types.h"
#include "user/user.h"
#include "user/kstats_util.h"

static struct kstats_global g;
static struct kstats_syscalls calls;
static struct kstats_proc rows[KS_PROCS];

static int
faults_for(int pid, struct kstats_proc *out)
{
  int n = kprocs(rows, KS_PROCS);
  if (n < 0)
    return -1;
  for (int i = 0; i < n; i++) {
    if (rows[i].pid == pid) {
      *out = rows[i];
      return 0;
    }
  }
  return -1;
}

static void
print_faults(struct kstats_proc *p)
{
  uint64 total = p->loads + p->stores;
  uint64 resolved = p->resolved_load + p->resolved_store;
  uint64 failed = p->failed_load + p->failed_store;
  printf("PID %d page faults\n", p->pid);
  printf("  load: %lu  store: %lu  total: %lu\n", p->loads, p->stores, total);
  printf("  resolved: load %lu store %lu total %lu\n", p->resolved_load,
         p->resolved_store, resolved);
  printf("  failed:   load %lu store %lu total %lu\n", p->failed_load,
         p->failed_store, failed);
  printf("  instruction faults (separate, always fatal): %lu\n", p->ifaults);
  printf("  last fault: addr=%p type=%s status=%s\n", (void *)p->last_fault,
         ks_fault_type(p->last_fault_type),
         ks_fault_status(p->last_fault_type, p->last_fault_status));
}

int
main(int argc, char **argv)
{
  if (argc == 3 && !strcmp(argv[1], "calls")) {
    int pid = ks_pid(argv[2]);
    if (pid < 0 || ksyscalls(pid, &calls) < 0) {
      fprintf(2, "kstats: PID unavailable or invalid\n");
      exit(1);
    }
    printf("PID %d - SYSCALL FREQUENCY LEDGER (failures)\n", pid);
    for (int i = 1; i < KS_SYSCALLS; i++)
      if (calls.frequency[i])
        printf("%s %lu (%lu)\n", ks_callname(i), calls.frequency[i],
               calls.failures[i]);
    printf("Most-used syscall: %s\n", ks_callname(calls.top));
    exit(0);
  }
  if (argc == 3 && !strcmp(argv[1], "faults")) {
    int pid = ks_pid(argv[2]);
    struct kstats_proc row;
    if (pid < 0 || faults_for(pid, &row) < 0) {
      fprintf(2, "kstats: PID unavailable or invalid\n");
      exit(1);
    }
    print_faults(&row);
    exit(0);
  }
  if (argc > 2 || (argc == 2 && strcmp(argv[1], "boot") &&
                   strcmp(argv[1], "faults") && strcmp(argv[1], "cpu"))) {
    fprintf(2, "usage: kstats [boot|faults [PID]|cpu|calls PID]\n");
    exit(1);
  }
  if (kstats(&g) < 0) {
    fprintf(2, "kstats: snapshot failed\n");
    exit(1);
  }
  if (argc == 2 && !strcmp(argv[1], "boot")) {
    printf("BOOT-TIME PROFILER - raw RISC-V time-counter units\n");
    for (int i = 0; i < KS_STAGES; i++)
      printf("%s: %lu (%lu%%)\n", g.boot[i].name, g.boot[i].time,
             g.boot_sum ? 100 * g.boot[i].time / g.boot_sum : 0);
    printf("Slowest stage: %s\nMeasured stages: %lu\nBoot window: %lu\n",
           g.boot[g.slowest].name, g.boot_sum, g.boot_window);
    printf(
      "Shares use measured stage sum; later fsinit is outside these stages.\n");
  } else if (argc == 2 && !strcmp(argv[1], "faults")) {
    printf("FAULT RESOLUTION AUDIT - user load/store classes\n");
    printf("Total faults: %lu (load %lu + store %lu)\n", g.faults, g.loads,
           g.stores);
    printf("Resolved: %lu (load %lu + store %lu)\n", g.resolved,
           g.resolved_load, g.resolved_store);
    printf("Failed:   %lu (load %lu + store %lu)\n", g.failed, g.failed_load,
           g.failed_store);
    printf("Instruction faults (separate, always fatal): %lu\n", g.ifaults);
  } else if (argc == 2 && !strcmp(argv[1], "cpu")) {
    int harts = g.harts > 0 && g.harts <= KS_HARTS ? g.harts : KS_HARTS;
    uint64 sum = 0;
    printf("HART TICK ATTRIBUTION\n");
    printf("Global uptime: %lu ticks (authoritative hart 0 clock)\n", g.uptime);
    printf("Timer interrupts, all HARTs: %lu\n", g.interrupts);
    for (int i = 0; i < harts; i++) {
      printf("HART %d: %lu interrupts\n", i, g.hart[i]);
      sum += g.hart[i];
    }
    printf("Per-HART interrupt sum: %lu\n", sum);
    printf(
      "Per-HART sum counts every serviced timer interrupt; global uptime\n");
    printf("advances only on hart 0, so the two numbers differ by design.\n");
  } else {
    printf("KStats+ - Kernel Monitoring Summary\n");
    printf("Boot window: %lu time-counter units\nUptime: %lu ticks\n",
           g.boot_window, g.uptime);
    printf("Processes created=%lu exited=%lu reaped=%lu\n", g.created, g.exited,
           g.reaped);
    printf("Sleep transitions=%lu wakeups=%lu\n", g.sleeps, g.wakeups);
    printf("User faults=%lu resolved=%lu failed=%lu instr=%lu\n", g.faults,
           g.resolved, g.failed, g.ifaults);
    printf("Timer interrupts=%lu\nScheduler dispatches=%lu\n", g.interrupts,
           g.dispatches);
    printf("Most-dispatched active PID=%d dispatches=%lu\n", g.top_pid,
           g.top_dispatches);
    printf("Valid syscalls=%lu unknown=%lu failures=%lu\n", g.syscalls,
           g.invalid, g.failures);
  }
  exit(0);
}
