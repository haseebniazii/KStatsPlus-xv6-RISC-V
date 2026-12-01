
#include "kernel/types.h"
#include "user/user.h"
#include "user/kstats_util.h"

static struct kstats_proc rows[KS_PROCS];

// Dedicated Sleep Activity Monitor
static void
sleep_report(int n, int pid)
{
  int shown = 0;
  int sleeping = 0;

  uint64 total_sleeps = 0;
  uint64 total_wakes = 0;
  uint64 total_ticks = 0;

  printf("\n");
  printf("KSTATS+ SLEEP ACTIVITY MONITOR\n");
  printf("=====================================\n");
  printf("PID NAME STATE SLEEPS WAKES TICKS\n");

  for (int i = 0; i < n; i++) {
    struct kstats_proc *p = &rows[i];

    if (pid && p->pid != pid)
      continue;

    shown++;

    if (strcmp(ks_state(p->state), "SLEEPING") == 0)
      sleeping++;

    total_sleeps += p->sleeps;
    total_wakes += p->wakeups;
    total_ticks += p->sleep_ticks;

    printf("%d %s %s %lu %lu %lu\n",
           p->pid,
           p->name,
           ks_state(p->state),
           p->sleeps,
           p->wakeups,
           p->sleep_ticks);
  }

  if (!shown && pid) {
    fprintf(2, "psx: PID not found\n");
    exit(1);
  }

  printf("=====================================\n");
  printf("Processes displayed: %d\n", shown);
  printf("Currently sleeping: %d\n", sleeping);
  printf("Total sleep events: %lu\n", total_sleeps);
  printf("Total wakeup events: %lu\n", total_wakes);
  printf("Total sleeping ticks: %lu\n", total_ticks);
  printf("Totals apply to displayed processes.\n");
  printf("=====================================\n");
}

// Main process monitoring program
int
main(int argc, char **argv)
{
  int pid = 0;
  int sleep_mode = 0;
  int states[6] = {0};
  int shown = 0;

  // Existing and new command options
  if (argc == 2 && strcmp(argv[1], "-s") == 0) {
    sleep_mode = 1;
  } else if (argc == 3 &&
             strcmp(argv[1], "-p") == 0 &&
             (pid = ks_pid(argv[2])) > 0) {
    // Existing PID filtering
  } else if (argc == 4 &&
             strcmp(argv[1], "-s") == 0 &&
             strcmp(argv[2], "-p") == 0 &&
             (pid = ks_pid(argv[3])) > 0) {
    sleep_mode = 1;
  } else if (argc != 1) {
    fprintf(2, "usage: psx [-p PID] | psx -s [-p PID]\n");
    exit(1);
  }

  int n = kprocs(rows, KS_PROCS);

  if (n < 0) {
    fprintf(2, "psx: snapshot failed\n");
    exit(1);
  }

  // New sleep-specific reporting mode
  if (sleep_mode) {
    sleep_report(n, pid);
    exit(0);
  }

  // Existing process monitoring functionality
  printf(
    "PID PPID NAME STATE CPU-TICKS CPU%% VIRT-KB PEAK-KB DISPATCHES HART\n");

  for (int i = 0; i < n; i++) {
    struct kstats_proc *p = &rows[i];

    if (pid && p->pid != pid)
      continue;

    shown++;

    if (p->state >= 0 && p->state < 6)
      states[p->state]++;

    printf("%d %d %s %s %lu %lu %lu %lu %lu %d\n",
           p->pid, p->ppid, p->name,
           ks_state(p->state),
           p->cpu_ticks,
           ks_percent(p),
           p->size / 1024,
           p->peak / 1024,
           p->dispatches,
           p->last_hart);

    printf(
      "  sleeps=%lu wakes=%lu sleeping-ticks=%lu grows=%lu shrinks=%lu\n",
      p->sleeps,
      p->wakeups,
      p->sleep_ticks,
      p->grows,
      p->shrinks);

    printf(
      "  faults load=%lu store=%lu resolved=%lu failed=%lu last=%p\n",
      p->loads,
      p->stores,
      p->resolved,
      p->failed,
      (void *)p->last_fault);

    printf(
      "  syscalls=%lu unknown=%lu failures=%lu\n",
      p->syscalls,
      p->invalid,
      p->failures);
  }

  if (!shown && pid) {
    fprintf(2, "psx: PID not found\n");
    exit(1);
  }

  printf("State summary (displayed processes):");

  for (int i = 1; i < 6; i++)
    printf(" %s=%d", ks_state(i), states[i]);

  printf(
    "\nCPU%% is lifetime timer sampling; memory is virtual size, not resident RAM.\n");

  exit(0);
}
