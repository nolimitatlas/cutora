#!/bin/sh
# Builds and runs every test suite side by side, then prints only what matters.
cd "$(dirname "$0")/.." && . tools/env.sh
rm -f build/tst_*.txt
cmake --build build -j 6 2>&1 | grep -E "error|warning:|FAILED|undefined|ninja: (error|build)" | head -${LINES_MAX:-40}
[ -d build/fixtures ] || bash tools/make_fixtures.sh build/fixtures
export CUTORA_CACHE="$PWD/build/test-cache"
ctest --test-dir build -j 4 "$@" 2>&1 | grep -E "Test +#|tests passed|Total"
grep -hE -A4 "^(FAIL|XPASS|QFATAL|QCRITICAL)|^Totals" build/tst_*.txt | grep -vE "^(PASS|--|\*)" | head -60
