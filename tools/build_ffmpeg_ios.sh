#!/bin/sh
# Builds FFmpeg for iPhone and iPad (arm64) as static libraries. Runs on a Mac with Xcode; see
# .github/workflows/ios.yml. Static linking is allowed by FFmpeg's LGPL because Cutora's own source
# is published, so anyone can relink it.
#   build_ffmpeg_ios.sh OUT_DIR
set -e
OUT="$1"; [ -n "$OUT" ] || { echo "usage: build_ffmpeg_ios.sh OUT_DIR"; exit 1; }
VERSION=8.1.4
WORK="${TMPDIR:-/tmp}/cutora-ffmpeg-ios"
rm -rf "$WORK"; mkdir -p "$WORK" "$OUT"
OUT="$(cd "$OUT" && pwd)"
cd "$WORK"
curl -sfLO "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
curl -sfLO "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz.asc"
curl -sfL https://ffmpeg.org/ffmpeg-devel.asc -o key.asc
# ffmpeg.org signs its releases with this key, whose fingerprint it publishes.
mkdir -m 700 gnupg
gpg --homedir gnupg --batch --quiet --import key.asc
gpg --homedir gnupg --batch --status-fd 1 --verify "ffmpeg-$VERSION.tar.xz.asc" "ffmpeg-$VERSION.tar.xz" 2>/dev/null \
  | grep -q "VALIDSIG FCF986EA15E6E293A5644F10B4322F04D67658D8" || { echo "FFmpeg source signature does not verify"; exit 1; }
tar -xJf "ffmpeg-$VERSION.tar.xz"
cd "ffmpeg-$VERSION"
SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
./configure --prefix="$OUT" --target-os=darwin --arch=arm64 --enable-cross-compile \
  --cc="$(xcrun --sdk iphoneos -f clang)" --sysroot="$SDK" \
  --extra-cflags="-arch arm64 -miphoneos-version-min=16.0" --extra-ldflags="-arch arm64 -miphoneos-version-min=16.0" \
  --enable-static --disable-shared --disable-programs --disable-doc --disable-debug \
  --disable-avdevice --disable-avfilter --disable-network --disable-autodetect \
  --enable-videotoolbox --enable-audiotoolbox --enable-zlib --enable-bzlib --enable-iconv
make -j"$(sysctl -n hw.ncpu)"
make install
echo "FFmpeg for iOS ready in $OUT"
