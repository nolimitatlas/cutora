#!/bin/sh
# Builds the Android app: dist/Cutora-VERSION-android-arm64.apk, for phones and tablets.
#   build_android.sh [arm64_v8a|x86_64]     (x86_64 runs in the Android emulator, for testing)
# Needs tools/setup_android.py and tools/build_ffmpeg_android.sh first. Gradle, which Qt uses to
# package the app, downloads its own parts from Google and Gradle the first time.
#
# The app is signed with a key of our own, made here the first time. Keep it safe and private:
# phones only accept an update signed with the same key. It never goes into the repository.
set -e
cd "$(dirname "$0")/.." && . tools/env.sh
ABI=${1:-arm64_v8a}
A="$T/android"
export JAVA_HOME="$A/jdk" ANDROID_SDK_ROOT="$A/sdk" ANDROID_NDK_ROOT="$A/sdk/ndk/30.0.16248370"
export PATH="$JAVA_HOME/bin:$PATH"
VERSION=$(sed -n 's/^project(Cutora VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)

KEY="$A/signing"
if [ ! -f "$KEY/cutora.keystore" ]; then
  mkdir -p "$KEY"
  python -c "import secrets; print(secrets.token_urlsafe(24))" > "$KEY/password.txt"
  keytool -genkeypair -keystore "$KEY/cutora.keystore" -alias cutora -keyalg RSA -keysize 4096 -validity 36500 \
    -storepass "$(cat "$KEY/password.txt")" -keypass "$(cat "$KEY/password.txt")" -dname "CN=Cutora" > /dev/null
  echo "New signing key: $KEY (back this folder up)"
fi
export QT_ANDROID_KEYSTORE_PATH="$(cygpath -m "$KEY/cutora.keystore")" QT_ANDROID_KEYSTORE_ALIAS=cutora
export QT_ANDROID_KEYSTORE_STORE_PASS="$(cat "$KEY/password.txt")" QT_ANDROID_KEYSTORE_KEY_PASS="$(cat "$KEY/password.txt")"

B="build-android-$ABI"
cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCUTORA_RELEASE=ON \
  -DCMAKE_TOOLCHAIN_FILE="$A/qt/$ABI/lib/cmake/Qt6/qt.toolchain.cmake" -DQT_HOST_PATH="$T/qt" \
  -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
  -DFFMPEG_DIR="$A/ffmpeg/$ABI" -DQT_ANDROID_SIGN_APK=ON -DCUTORA_UPDATE_URL="${CUTORA_UPDATE_URL:-}" > "$B.log" 2>&1 \
  || { tail -30 "$B.log"; exit 1; }
cmake --build "$B" --target apk >> "$B.log" 2>&1 || { grep -E "error|FAILED|Error" "$B.log" | head -30; exit 1; }
APK=$(find "$B/app/android-build" -name "*-release-signed.apk" | head -1)
[ -n "$APK" ] || { echo "no signed APK found"; exit 1; }
mkdir -p dist
OUT="dist/Cutora-$VERSION-android-${ABI%%_*}.apk"
[ "$ABI" = x86_64 ] && OUT="dist/Cutora-$VERSION-android-emulator-x86_64.apk"
cp "$APK" "$OUT"
ls -la "$OUT"
