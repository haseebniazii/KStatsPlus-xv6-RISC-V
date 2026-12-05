#!/usr/bin/env python3
"""Boot xv6, exercise the real commands and kstest, then reboot and check reset.

Uses only Python's standard library. Build first, then run from repository root:
  python3 tests/test-kstats.py --cpus 3 --log docs/evidence/features-3hart.log
"""
import argparse
import os
from pathlib import Path
import re
import signal
import subprocess
import time


class Console:
    def __init__(self, cpus, log):
        self.log = log
        self.data = ""
        self.offset = 0
        self.proc = subprocess.Popen(
            ["make", f"CPUS={cpus}", "qemu"], stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True)
        os.set_blocking(self.proc.stdout.fileno(), False)

    def until(self, pattern, timeout=90):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                chunk = os.read(self.proc.stdout.fileno(), 65536)
            except BlockingIOError:
                chunk = b""
            if chunk:
                text = chunk.decode("utf-8", "replace").replace("\r", "")
                self.log.write(text)
                self.log.flush()
                self.data += text
            pending = self.data[self.offset:]
            if "panic:" in pending or "KSTEST FAIL:" in pending:
                raise RuntimeError(pending[-3000:])
            match = re.search(pattern, pending, re.MULTILINE)
            if match:
                self.offset += match.end()
                return match
            if self.proc.poll() is not None:
                raise RuntimeError(f"QEMU stopped ({self.proc.returncode}): {pending[-3000:]}")
            time.sleep(0.02)
        raise TimeoutError(f"Missing {pattern!r}: {self.data[-3000:]}")

    def command(self, command, expected, timeout=90):
        self.proc.stdin.write((command + "\n").encode())
        self.proc.stdin.flush()
        match = self.until(expected, timeout)
        self.until(r"^\$ ", timeout)
        return match

    def close(self):
        if self.proc.poll() is None:
            self.proc.stdin.write(b"\x01x")
            self.proc.stdin.flush()
            self.proc.wait(timeout=10)
        if self.proc.returncode != 0:
            raise RuntimeError(f"QEMU make exit {self.proc.returncode}")

    def cleanup(self):
        try:
            os.killpg(self.proc.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        self.proc.wait()


def check_fault_invariants(values):
    """Every advertised load/store invariant must hold in real output."""
    total, load, store, resolved, rload, rstore, failed, fload, fstore = values
    assert total == load + store, values
    assert resolved == rload + rstore, values
    assert failed == fload + fstore, values
    assert total == resolved + failed, values
    assert load == rload + fload, values
    assert store == rstore + fstore, values
    return total


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cpus", type=int, choices=range(1, 9), default=3)
    parser.add_argument("--log", type=Path, required=True)
    args = parser.parse_args()
    args.log.parent.mkdir(parents=True, exist_ok=True)
    created_before = None
    with args.log.open("w") as log:
        q = Console(args.cpus, log)
        try:
            q.until(r"init: starting sh")
            q.until(r"^\$ ")
            q.command("kstats", r"Processes created=\d+ exited=\d+ reaped=\d+\n")
            q.command("kstats", r"Valid syscalls=\d+ unknown=\d+ failures=\d+\n")
            boot = q.command("kstats boot",
                             r"Measured stages: (\d+)\nBoot window: (\d+)\n")
            assert 0 < int(boot[1]) <= int(boot[2]), boot.groups()
            q.command("kstats boot", r"Slowest stage: \w[\w ]*\n")
            faults = q.command(
                "kstats faults",
                r"Total faults: (\d+) \(load (\d+) \+ store (\d+)\)\n"
                r"Resolved: (\d+) \(load (\d+) \+ store (\d+)\)\n"
                r"Failed:   (\d+) \(load (\d+) \+ store (\d+)\)\n")
            total = check_fault_invariants([int(g) for g in faults.groups()])
            per_pid = q.command(
                "kstats faults 1",
                r"PID 1 page faults\n  load: (\d+)  store: (\d+)  total: (\d+)")
            assert int(per_pid[1]) + int(per_pid[2]) == int(per_pid[3])
            cpu = q.command(
                "kstats cpu",
                r"Timer interrupts, all HARTs: (\d+)\n(?:HART \d+: \d+ interrupts\n)+"
                r"Per-HART interrupt sum: (\d+)\n")
            assert int(cpu[1]) == int(cpu[2]), cpu.groups()
            assert int(cpu[1]) > 0
            q.command("psx", r"State summary \(displayed processes\):")
            q.command("psx -p 1", r"1 0 init SLEEPING \d+-\d+ [\s\S]*State summary "
                                    r"\(displayed processes\): USED=0 SLEEPING=1 "
                                    r"RUNNABLE=0 RUNNING=0 ZOMBIE=0")
            q.command("kstats calls 1", r"Most-used syscall: \w+")
            q.command("klog", r"\d+ \d+ 1 CREATE\n")
            q.command("psx -p abc", r"usage: psx")
            q.command("psx -p 2147483647", r"psx: PID not found")
            q.command("kstats calls -1", r"kstats: PID unavailable or invalid")
            q.command("kstats faults -1", r"kstats: PID unavailable or invalid")
            result = q.command(f"kstest {args.cpus}",
                               r"KSTEST: ALL TESTS PASSED \((\d+) checks\)", 600)
            q.command("kstats", r"unknown=\d+ failures=\d+")
            # Capture the post-workload lifetime totals before shutdown, so the
            # next boot can prove that they really restarted from scratch.
            faults = q.command(
                "kstats faults",
                r"Total faults: (\d+) \(load (\d+) \+ store (\d+)\)\n"
                r"Resolved: (\d+) \(load (\d+) \+ store (\d+)\)\n"
                r"Failed:   (\d+) \(load (\d+) \+ store (\d+)\)\n")
            total = check_fault_invariants([int(g) for g in faults.groups()])
            summary = q.command(
                "kstats", r"Processes created=(\d+) exited=(\d+) reaped=(\d+)\n")
            created_before = int(summary[1])
            q.close()
            print(f"PASS: {args.cpus} HARTs, shell commands, {total} faults "
                  f"classified, {result[1]} kstest checks", flush=True)
        finally:
            q.cleanup()
        # A new kernel must start new lifetime counters and boot measurements.
        q = Console(args.cpus, log)
        try:
            q.until(r"^\$ ")
            fresh = q.command("kstats",
                              r"Processes created=(\d+) exited=(\d+) reaped=(\d+)\n")
            created = int(fresh[1])
            assert created >= 2, fresh.group(0)
            assert created < created_before, (created, created_before)
            assert int(fresh[2]) == int(fresh[3]), fresh.group(0)
            q.command("kstats", r"unknown=0 failures=0\n")
            boot = q.command("kstats boot",
                             r"Measured stages: (\d+)\nBoot window: (\d+)\n")
            assert 0 < int(boot[1]) <= int(boot[2])
            q.close()
            print(f"PASS: {args.cpus} HARTs reboot resets lifetime counters "
                  f"({created_before} -> {created}) and remeasures boot", flush=True)
        finally:
            q.cleanup()


if __name__ == "__main__":
    main()
