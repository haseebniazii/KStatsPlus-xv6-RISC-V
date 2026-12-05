#!/bin/bash
# End-to-end validation: build, formatting, runtime feature checks and upstream
# regression suites. Any failing step aborts with a nonzero exit status.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p docs/evidence

FILES=(kernel/*.c kernel/*.h user/*.c user/*.h mkfs/*.c)
FORMATTER=${CLANG_FORMAT:-clang-format}
LOG=docs/evidence

# Honour an explicitly configured toolchain (the Makefile otherwise derives
# TOOLPREFIX itself and overrides environment CC/LD).
MAKE_ARGS=()
for v in TOOLPREFIX CC LD OBJCOPY OBJDUMP QEMU; do
  [ -n "${!v:-}" ] && MAKE_ARGS+=("$v=${!v}")
done

echo "== build =="
echo "make ${MAKE_ARGS[*]:-} -j$(nproc) kernel/kernel fs.img"
make clean >"$LOG/clean-build.log" 2>&1
make -j"$(nproc)" ${MAKE_ARGS[@]:-} kernel/kernel fs.img >>"$LOG/clean-build.log" 2>&1
echo "build OK; log: $LOG/clean-build.log"

echo "== formatting ($($FORMATTER --version)) =="
"$FORMATTER" --dry-run --Werror "${FILES[@]}" 2>&1 | tee "$LOG/format.log"
# Evidence logs are generated output; whitespace rules apply to sources only.
git diff --check -- . ':(exclude)docs/evidence' | tee "$LOG/git-diff-check.log"
echo "formatting and whitespace OK"

echo "== KStats feature and module tests =="
for harts in 1 3 8; do
  python3 tests/test-kstats.py --cpus "$harts" --log "$LOG/features-${harts}hart.log"
done

echo "== upstream xv6 tests =="
python3 tests/run-upstream.py usertests --log "$LOG/usertests.log"
python3 tests/run-upstream.py crash --log "$LOG/crash.log"

echo "== validation summary =="
CC_CMD=$(make -pn ${MAKE_ARGS[@]:-} 2>/dev/null | sed -n 's/^CC = //p' | head -1)
{
  echo "date: $(date -Is)"
  echo "commit: $(git rev-parse HEAD)"
  echo "formatter: $($FORMATTER --version)"
  echo "compiler command: $CC_CMD"
  echo "compiler: $($CC_CMD --version 2>&1 | head -1)"
  echo "qemu: $(${QEMU:-qemu-system-riscv64} --version | head -1)"
  echo "PASS: clean build, formatting, git diff --check"
  echo "PASS: 1/3/8 HART feature checks and kstest"
  echo "PASS: upstream usertests and crash recovery"
} | tee "$LOG/validation-summary.log"

# Generated logs are committed as evidence. Strip the trailing whitespace that
# tool output leaves behind so `git diff --check` stays clean after a re-run.
sed -i 's/[[:space:]]*$//' "$LOG"/*.log
cat "$LOG/validation-summary.log"
