#!/bin/sh
# crash.sh program args... : runs a program in the debugger and prints where it crashed.
cd "$(dirname "$0")/.." && . tools/env.sh
export PATH="$PATH:$T/mingw1510/opt/bin" PYTHONHOME="$T/mingw1510/opt" CUTORA_CACHE="$PWD/build/test-cache" CUTORA_AUDIO=null
printf 'set pagination off\nrun\nbt 25\ninfo registers rip\nx/6i $rip\ninfo sharedlibrary\n' > build/bt.gdb
timeout 100 gdborig -batch -x build/bt.gdb --args "$@" 2>&1 | grep -E "^#|SIG" | sed -E 's/ from C:.*//; s/0x[0-9a-f]+ in //' | cut -c1-220
