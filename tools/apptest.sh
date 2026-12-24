#!/bin/sh
# Builds and runs one interface test program: apptest.sh [program] [test functions...]
cd "$(dirname "$0")/.." && . tools/env.sh
T=${1:-tst_app}; [ $# -gt 0 ] && shift
bash tools/build.sh $T
export CUTORA_CACHE="$PWD/build/test-cache" CUTORA_AUDIO=null
timeout 100 build/bin/$T.exe "$@" -o build/$T.txt,txt; echo "exit $?"
grep -vE "^(PASS|--|\*|Config)" build/$T.txt | sort | uniq -c | sort -rn | cut -c1-260 | head -${LINES_MAX:-40}
