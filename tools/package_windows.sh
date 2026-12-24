#!/bin/bash
# Makes the portable Windows download: dist/Cutora-VERSION-windows-x64.zip
# Usage: tools/package_windows.sh   (builds build-release first if needed)
set -e
cd "$(dirname "$0")/.." && . tools/env.sh
VERSION=$(sed -n 's/^project(Cutora VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[ -f build-release/build.ninja ] || cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCUTORA_RELEASE=ON -DCUTORA_UPDATE_URL="${CUTORA_UPDATE_URL:-}" > /dev/null
cmake --build build-release -j 6 --target cutora cutora-cli | grep -E "error|FAILED" || true
OUT="dist/Cutora-$VERSION"
rm -rf "$OUT" "$OUT-windows-x64.zip"; mkdir -p "$OUT/licenses"
cp build-release/bin/cutora.exe build-release/bin/cutora-cli.exe "$OUT/"
windeployqt --release --qmldir app/qml --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime "$OUT/cutora.exe" > /dev/null
cp "$T/qt/plugins/platforms/qminimal.dll" "$OUT/platforms/" # cutora-cli runs without a window
cp "$T"/mingw1510/bin/{libgcc_s_seh-1,libstdc++-6,libwinpthread-1}.dll "$OUT/"
cp "$CUTORA_FFMPEG"/bin/{avcodec,avformat,avutil,swresample,swscale}-*.dll "$OUT/"
# Licence texts, as promised on the About page
L="$OUT/licenses"
cp LICENSE "$L/Cutora-GPL-3.0.txt"
cp "$T/mingw1510/licenses/gcc/COPYING3.LIB" "$L/Qt-and-FFmpeg-LGPL-3.0.txt"
cp "$T/mingw1510/licenses/gcc/COPYING.LIB" "$L/FFmpeg-LGPL-2.1.txt"
cp "$CUTORA_FFMPEG/LICENSE.txt" "$L/FFmpeg-notes.txt"
cp "$T/mingw1510/licenses/gcc/COPYING.RUNTIME" "$L/GCC-runtime-exception.txt"
cp "$T/mingw1510/licenses/mingw-w64/COPYING.MinGW-w64-runtime.txt" "$L/MinGW-w64-runtime.txt"
cp third_party/miniaudio/LICENSE "$L/miniaudio.txt"
cp assets/icons/LICENSE.txt "$L/Lucide-icons-ISC.txt"
for f in assets/fonts/*.txt; do cp "$f" "$L/font-$(basename "$f")"; done
cat > "$L/README.txt" <<T
Cutora $VERSION is free software under the GNU GPL 3.0 (Cutora-GPL-3.0.txt).
Its source code: ${CUTORA_SOURCE_URL:-see the address on the download page}

It uses, as separate libraries that may be replaced:
  Qt 6.12 (LGPL 3.0)            https://www.qt.io/download-open-source
  FFmpeg 8.1, LGPL build        https://ffmpeg.org  (LGPL 2.1 or later)
  GCC and MinGW-w64 runtime     see GCC-runtime-exception.txt and MinGW-w64-runtime.txt
and, built in: miniaudio (public domain / MIT-0), Lucide icons (ISC),
fonts under the SIL Open Font License and Apache 2.0 (font-*.txt).
T
cat > "$OUT/READ ME FIRST.txt" <<T
Cutora $VERSION - free video editor

Start cutora.exe. Nothing is installed: to remove Cutora, delete this folder.
Your projects are kept in Documents\\Cutora.

Windows may warn that the program is from an unknown publisher, because it is
not signed. Choose "More info" and then "Run anyway".

Needs Windows 10 or 11, 64-bit.
T
# Python's zipfile writes forward slashes, as the zip format requires (Compress-Archive in Windows
# PowerShell 5 writes backslashes, which some unzip tools turn into odd file names, losing the platforms folder).
(cd dist && python -I -c "import os,sys,zipfile
src,dst=sys.argv[1],sys.argv[2]
with zipfile.ZipFile(dst,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
  for d,_,fs in os.walk(src):
    for f in fs: p=os.path.join(d,f); z.write(p,p.replace(os.sep,'/'))" "Cutora-$VERSION" "Cutora-$VERSION-windows-x64.zip")
du -sh "$OUT" "$OUT-windows-x64.zip"
