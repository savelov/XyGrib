#!/bin/bash
# XyGrib APK for one Android ABI (arm64-v8a: phones and tablets; x86_64:
# the emulator in CI).
#
#   ci/android/build.sh arm64-v8a|x86_64 <output dir>
#
# Needs: QT_ROOT_DIR (Qt for Android, with the desktop Qt next to it),
# ANDROID_SDK_ROOT, ANDROID_NDK_ROOT, JAVA_HOME (17+), vcpkg on PATH or in
# VCPKG_ROOT, ninja. XYGRIB_ANDROID_VERSION_CODE: an increasing number
# (Android installs an update only over a lower one).
# XYGRIB_ANDROID_BUILD_TYPE=Debug makes a debuggable APK (the emulator
# self-test reads the app's storage with run-as); default Release.
#
# Libraries: PROJ, OpenJPEG, libpng, bzip2 and libaec from vcpkg (static);
# libnova, which vcpkg does not have, from Ubuntu's source tarball; zlib
# from the NDK; OpenSSL from KDAB's android_openssl (Qt's documented way).
set -euo pipefail

ABI=$1
OUT=$(mkdir -p "$2" && cd "$2" && pwd)
SRC=$(cd "$(dirname "$0")/../.." && pwd)
WORK=${XYGRIB_ANDROID_WORK:-$SRC/build-android}/$ABI
mkdir -p "$WORK"
case $ABI in
    arm64-v8a) TRIPLET=arm64-android ;;
    x86_64)    TRIPLET=x64-android ;;
    *) echo "unknown ABI $ABI"; exit 1 ;;
esac
MIN_API=28            # Qt 6's minimum
# The NDK's toolchain files declare cmake_minimum_required(VERSION 3.6),
# which CMake 4 warns about at every compiler check: treat them as 3.10
# (as an environment variable, so the compiler checks see it too).
export CMAKE_POLICY_VERSION_MINIMUM=3.10
export ANDROID_NDK_HOME=$ANDROID_NDK_ROOT
VCPKG=${VCPKG_ROOT:+$VCPKG_ROOT/}vcpkg

cmake --version | head -1
echo "== vcpkg ($TRIPLET)"
"$VCPKG" install --triplet "$TRIPLET" --x-install-root="$WORK/vcpkg" \
    "proj[core]" openjpeg libpng bzip2 libaec
V=$WORK/vcpkg/$TRIPLET

echo "== libnova"
if [ ! -f "$WORK/nova/lib/libnova.a" ]; then
    curl -sfL -o "$WORK/libnova.tar.xz" \
        http://archive.ubuntu.com/ubuntu/pool/universe/libn/libnova/libnova_0.16.orig.tar.xz
    tar -xf "$WORK/libnova.tar.xz" -C "$WORK"
    cmake -S "$SRC/ci/android/libnova" -B "$WORK/nova-build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$MIN_API" \
        -DCMAKE_BUILD_TYPE=Release -DLIBNOVA_SRC="$WORK/libnova" \
        -DCMAKE_INSTALL_PREFIX="$WORK/nova"
    cmake --build "$WORK/nova-build" --target install
fi

echo "== OpenSSL"
[ -d "$WORK/android_openssl" ] || \
    git clone -q --depth 1 https://github.com/KDAB/android_openssl "$WORK/android_openssl"

echo "== XyGrib"
OPENJPEG_INC=$(ls -d "$V"/include/openjpeg-2.* | head -1)
"$QT_ROOT_DIR/bin/qt-cmake" -S "$SRC" -B "$WORK/build" -G Ninja \
    -DCMAKE_BUILD_TYPE="${XYGRIB_ANDROID_BUILD_TYPE:-Release}" \
    -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
    -DGEN_TRANSLATIONS=OFF \
    -DXYGRIB_ANDROID_VERSION_CODE="${XYGRIB_ANDROID_VERSION_CODE:-1}" \
    -DXYGRIB_ANDROID_OPENSSL="$WORK/android_openssl" \
    -DLIBNOVA_LIBRARY="$WORK/nova/lib/libnova.a" -DLIBNOVA_INCLUDE_DIR="$WORK/nova/include" \
    -DOPENJPEG_LIBRARIES="$V/lib/libopenjp2.a" -DOPENJPEG_INCLUDE_DIR="$OPENJPEG_INC" \
    -DPROJ_INCLUDE_DIR="$V/include" \
    -DPROJ_LIBRARY="$V/lib/libproj.a;$V/lib/libsqlite3.a" \
    -DBZIP2_INCLUDE_DIR="$V/include" -DBZIP2_LIBRARY_RELEASE="$V/lib/libbz2.a" \
    -DPNG_PNG_INCLUDE_DIR="$V/include" -DPNG_LIBRARY_RELEASE="$V/lib/libpng16.a" \
    -DAEC_INCLUDE_DIR="$V/include" -DAEC_LIBRARY="$V/lib/libaec.a" \
    -DQT_ANDROID_SIGN_APK=ON
# signing: the proof-of-concept test key unless a real one is given
export QT_ANDROID_KEYSTORE_PATH=${QT_ANDROID_KEYSTORE_PATH:-$SRC/ci/android/poc-test-key.p12}
export QT_ANDROID_KEYSTORE_ALIAS=${QT_ANDROID_KEYSTORE_ALIAS:-xygrib-poc}
export QT_ANDROID_KEYSTORE_STORE_PASS=${QT_ANDROID_KEYSTORE_STORE_PASS:-xygrib-poc}
export QT_ANDROID_KEYSTORE_KEY_PASS=${QT_ANDROID_KEYSTORE_KEY_PASS:-xygrib-poc}
# Gradle downloads its plugins from Maven Central, which sometimes answers
# "429 Too Many Requests": try again after a pause.
for attempt in 1 2 3; do
    cmake --build "$WORK/build" --target apk && break
    [ $attempt = 3 ] && exit 1
    echo "APK packaging failed (attempt $attempt), retrying in $((attempt * 60)) s"
    sleep $((attempt * 60))
done

APK=$(find "$WORK/build" -name "*.apk" ! -name "*unsigned*" | head -1)
[ -n "$APK" ] || APK=$(find "$WORK/build" -name "*.apk" | head -1)
echo "APK: $APK"
[ -n "$APK" ] || { echo "no APK built"; exit 1; }
# the launcher icon and label, as Android sees them
AAPT2=$(ls -d "$ANDROID_SDK_ROOT"/build-tools/*/aapt2 2>/dev/null | sort -V | tail -1)
if [ -n "$AAPT2" ]; then
    "$AAPT2" dump badging "$APK" | grep -E "^(package|application):" | cut -c1-200
    "$AAPT2" dump badging "$APK" | grep -q "^application:.*icon=" \
        || { echo "the APK has no launcher icon"; exit 1; }
fi
cp "$APK" "$OUT/XyGrib-android-$ABI.apk"
ls -la "$OUT"
