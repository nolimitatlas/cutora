#!/bin/sh
# Builds FFmpeg for Android from the source tools/setup_android.py fetched (LGPL, shared libraries).
#   build_ffmpeg_android.sh [arm64_v8a|x86_64]...      (default: both)
# Result: ~/cutora-tools/android/ffmpeg/ABI/{include,lib}. Runs in Git Bash on Windows.
set -e
T="${CUTORA_TOOLS:-$HOME/cutora-tools}"
A="$T/android"
SRC="$T/cache/ffmpeg-8.1.4.tar.xz"
NDK="$A/sdk/ndk/30.0.16248370"
TC="$NDK/toolchains/llvm/prebuilt/windows-x86_64"
API=28 # Qt 6.12's lowest Android version
MAKE="$T/mingw1510/bin/mingw32-make.exe"
SH="$(cygpath -m /usr/bin/sh.exe)"
export TMPDIR="$A/tmp"; mkdir -p "$TMPDIR" # configure cannot use a Windows path with backslashes

# ffmpeg.org signs its releases; the key is FFmpeg's release key, whose fingerprint ffmpeg.org publishes.
G="$A/gnupg"; mkdir -p "$G"; chmod 700 "$G"
[ -f "$G/key.asc" ] || curl -sfL https://ffmpeg.org/ffmpeg-devel.asc -o "$G/key.asc"
gpg --homedir "$G" --batch --quiet --import "$G/key.asc" 2>/dev/null
gpg --homedir "$G" --batch --status-fd 1 --verify "$SRC.asc" "$SRC" 2>/dev/null | grep -q "VALIDSIG FCF986EA15E6E293A5644F10B4322F04D67658D8" \
  || { echo "FFmpeg source signature does not verify"; exit 1; }

for ABI in ${@:-arm64_v8a x86_64}; do
  case $ABI in
    arm64_v8a) ARCH=aarch64; CPU=armv8-a; TRIPLE=aarch64-linux-android; ASM="" ;;
    x86_64) ARCH=x86_64; CPU=x86-64; TRIPLE=x86_64-linux-android; ASM="--disable-x86asm" ;; # no nasm; only for the emulator
    *) echo "unknown ABI $ABI"; exit 1 ;;
  esac
  W="$A/ffmpeg-build/$ABI"; OUT="$A/ffmpeg/$ABI"
  rm -rf "$W" "$OUT"; mkdir -p "$W" "$OUT/lib" "$OUT/include"
  tar -xJf "$SRC" -C "$W" --strip-components=1
  cd "$W"
  # The list of objects to link is too long for a Windows command line, and the Windows make loses the
  # shell redirection that writes it to a file; make's own file function writes it instead.
  sed -i -e 's|$(Q)echo $$(filter %.o,$$^) > $$@.objs|$$(file >$$@.objs,$$(filter %.o,$$^))|' \
         -e 's|$(Q)echo $^ > $@.objs|$(file >$@.objs,$^)|' ffbuild/library.mak
  # Built where the source is, with relative paths: the Windows make cannot read /c/... paths.
  ./configure --target-os=android --arch=$ARCH --cpu=$CPU --enable-cross-compile --host-cc="$T/mingw1510/bin/gcc.exe" \
    --cc="$TC/bin/clang.exe" --cxx="$TC/bin/clang++.exe" --ar="$TC/bin/llvm-ar.exe" --nm="$TC/bin/llvm-nm.exe" \
    --ranlib="$TC/bin/llvm-ranlib.exe" --strip="$TC/bin/llvm-strip.exe" --sysroot="$(cygpath -m "$TC/sysroot")" \
    --extra-cflags="--target=$TRIPLE$API -fPIC -O2" --extra-ldflags="--target=$TRIPLE$API -Wl,-z,max-page-size=16384" \
    --enable-shared --disable-static --disable-programs --disable-doc --disable-debug \
    --disable-avdevice --disable-avfilter --disable-network --disable-autodetect \
    --enable-jni --enable-mediacodec $ASM > configure.log 2>&1 || { tail -20 configure.log; tail -40 ffbuild/config.log; exit 1; }
  "$MAKE" SHELL="$SH" -j4 > make.log 2>&1 || { grep -m5 -B2 -A5 -i "error" make.log; exit 1; }
  for l in avformat avcodec swscale swresample avutil; do
    cp "lib$l/lib$l.so" "$OUT/lib/"
    mkdir -p "$OUT/include/lib$l"; cp lib$l/*.h "$OUT/include/lib$l/"
  done
  cp libavutil/avconfig.h libavutil/ffversion.h "$OUT/include/libavutil/" 2>/dev/null || true
  "$TC/bin/llvm-strip.exe" "$OUT"/lib/*.so
  echo "FFmpeg for $ABI ready: $(du -sh "$OUT/lib" | cut -f1)"
done
