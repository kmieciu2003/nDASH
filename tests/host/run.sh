#!/usr/bin/env bash
# Tests of the hardware-independent code on a PC: tests/host/run.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
out="$(mktemp -d "$PWD/tests/host/build.XXXXXX")"
trap 'rm -rf "$out"' EXIT
sources=(common/alarm/alarm.c common/pick/pick.c tasks/logger/logger_logic.c common/board/tint.c)
for src in "${sources[@]}"; do
  name="$(basename "$src" .c)"
  gcc -std=gnu17 -Wall -Wextra ${CFLAGS:-} -I"$(dirname "$src")" "tests/host/test_$name.c" "$src" -lm -o "$out/$name"
done
for src in "${sources[@]}"; do
  "$out/$(basename "$src" .c)"
done
