// Test normal pipe-based process wakeup.
int wakegate[2];

check(pipe(wakegate) == 0,
      "normal wakeup child pipe");

pid = fork();

if (pid == 0) {
  char token;
  close(wakegate[1]);

  int count = read(wakegate[0], &token, 1);
  close(wakegate[0]);

  exit(count == 1 ? 0 : 1);
}

check(pid > 0, "normal wakeup child creation");

close(wakegate[0]);

for (int tries = 0; tries < 20; tries++) {
  if (find(pid, &a) && a.state == 2)
    break;
  pause(1);
}

check(find(pid, &a) && a.state == 2,
      "normal wakeup child sleeping state");

uint64 old_wakeups = a.wakeups;
uint64 old_sleep_ticks = a.sleep_ticks;

check(write(wakegate[1], "x", 1) == 1,
      "wake child through pipe write");

close(wakegate[1]);

zombie(pid, &b);

check(b.wakeups > old_wakeups &&
      b.sleep_ticks >= old_sleep_ticks,
      "normal pipe wakeup accounting");

reap(pid, 0);
