#!/usr/bin/env bash
# Tests of the hardware-independent code on a PC: tests/host/run.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
out="$(mktemp -d "$PWD/tests/host/build.XXXXXX")"
trap 'rm -rf "$out"' EXIT
for t in alarm pick; do
  gcc -std=gnu17 -Wall -Wextra ${CFLAGS:-} -Icommon/$t tests/host/test_$t.c common/$t/$t.c -lm -o "$out/test_$t"
done
for t in alarm pick; do
  "$out/test_$t"
done
