#!/usr/bin/env bash
# Builds the host-side logic tests for both firmware versions and runs every
# scenario. Requires a C++17 compiler (g++ or clang++). Usage:
#   ./test/run_tests.sh            # from the repository root
#   CXX=clang++ ./test/run_tests.sh
set -euo pipefail

cd "$(dirname "$0")"
CXX="${CXX:-g++}"
BUILD="$(pwd)/build"
mkdir -p "$BUILD"

"$CXX" -std=c++17 -Wall -Wextra -I mocks -o "$BUILD/test_improved" test_firmware.cpp
"$CXX" -std=c++17 -Wall -Wextra -I mocks -DTEST_ORIGINAL -o "$BUILD/test_original" test_firmware.cpp

status=0
for variant in improved original; do
  echo "===== $variant firmware ====="
  pass=0; fail=0
  for scenario in $("$BUILD/test_$variant" list); do
    out="$("$BUILD/test_$variant" "$scenario")" || status=1
    echo "$out"
    case "$out" in PASS*) pass=$((pass + 1)) ;; *) fail=$((fail + 1)) ;; esac
  done
  echo "-- $variant: $pass passed, $fail failed"
  echo
done

# The original firmware is expected to fail the scenarios marked as known
# issues; any other failure (or any failure of the improved firmware) makes
# this script exit non-zero.
exit $status
