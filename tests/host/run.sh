#!/usr/bin/env bash
# Tests of the hardware-independent code on a PC: tests/host/run.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
out="$(mktemp -d "$PWD/tests/host/build.XXXXXX")"
trap 'rm -rf "$out"' EXIT
gcc -std=gnu17 -Wall -Wextra ${CFLAGS:-} -Icommon/alarm tests/host/test_alarm.c common/alarm/alarm.c -lm -o "$out/test_alarm"
"$out/test_alarm"
