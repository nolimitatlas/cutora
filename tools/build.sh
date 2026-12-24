#!/bin/sh
# Builds everything; prints only errors and warnings.
cd "$(dirname "$0")/.." && . tools/env.sh
cmake --build build -j 7 --target ${1:-all} 2>&1 | grep -E "error|warning:|FAILED|undefined|Warning:|Error:" | head -${LINES_MAX:-40}
