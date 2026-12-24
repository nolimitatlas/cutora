# source tools/env.sh  -- puts the toolchain from setup_windows.py on PATH (Git Bash)
T="${CUTORA_TOOLS:-$HOME/cutora-tools}"
export CUTORA_FFMPEG="$(ls -d "$T"/ffmpeg/ffmpeg-*shared* | head -1)"
export PATH="$T/qt/bin:$T/mingw1510/bin:$T/cmake/bin:$T/ninja:$CUTORA_FFMPEG/bin:$PATH"
export CMAKE_PREFIX_PATH="$T/qt"
