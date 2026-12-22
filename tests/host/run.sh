#!/usr/bin/env bash
# Tests of the hardware-independent code on a PC: tests/host/run.sh
# An entry is the tested source, then (after ':') other sources the test links with.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
out="$(mktemp -d "$PWD/tests/host/build.XXXXXX")"
trap 'rm -rf "$out"' EXIT
sources=(common/alarm/alarm.c common/pick/pick.c tasks/logger/logger_logic.c common/board/tint.c
         common/vag/kwp.c common/vag/tp20.c
         common/vag/r32_poll.c:common/vag/tp20.c:common/vag/kwp.c)
pids=()
for entry in "${sources[@]}"; do
  IFS=: read -r -a parts <<< "$entry"
  src="${parts[0]}"
  name="$(basename "$src" .c)"
  gcc -std=gnu17 -Wall -Wextra ${CFLAGS:-} -I"$(dirname "$src")" "tests/host/test_$name.c" "${parts[@]}" -lm -o "$out/$name" &
  pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done  # a failed compilation stops the run
for entry in "${sources[@]}"; do
  "$out/$(basename "${entry%%:*}" .c)"
done
