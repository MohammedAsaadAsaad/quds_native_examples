#!/usr/bin/env bash
# Builds a 100% Pure-Quds Android APK (arm64-v8a + x86_64, Zero C files, Zero DEX bytecode!)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

QUDS_HOME="${QUDS_HOME:-/home/antigravity/MohammedAsaadAsaad/quds}"
QUDS="${QUDS:-$QUDS_HOME/build/quds}"
ANDROID_SDK="${ANDROID_HOME:-/opt/android-sdk}"
BUILD_TOOLS="$ANDROID_SDK/build-tools/35.0.0"
PLATFORM_JAR="$ANDROID_SDK/platforms/android-35/android.jar"

AAPT2="$BUILD_TOOLS/aapt2"
ZIPALIGN="$BUILD_TOOLS/zipalign"
APKSIGNER="$BUILD_TOOLS/apksigner"

mkdir -p build/lib/arm64-v8a build/lib/x86_64 build/res_compiled releases

echo "==> [1/5] Compiling 100% pure Quds -> lib/arm64-v8a/libqudsapp.so (AArch64 Android API 24)"
QUDS_HOME="$QUDS_HOME" "$QUDS" build --release --shared --target android-arm64 -o build/lib/arm64-v8a/libqudsapp.so

echo "==> [2/5] Compiling 100% pure Quds -> lib/x86_64/libqudsapp.so (x86_64 Android API 24)"
QUDS_HOME="$QUDS_HOME" "$QUDS" build --release --shared --target android-x86_64 -o build/lib/x86_64/libqudsapp.so

echo "==> [3/5] Compiling & linking Android resources + binary AndroidManifest.xml with aapt2"
"$AAPT2" compile --dir android/res -o build/res_compiled/res.zip
"$AAPT2" link \
    -o build/unaligned.apk \
    -I "$PLATFORM_JAR" \
    --manifest android/AndroidManifest.xml \
    build/res_compiled/res.zip

echo "==> [4/5] Packaging uncompressed .so libraries (-0) & 16 KB page-aligning with zipalign -P 16"
(cd build && zip -q -r -0 unaligned.apk lib/arm64-v8a/libqudsapp.so lib/x86_64/libqudsapp.so)
"$ZIPALIGN" -P 16 -f 4 build/unaligned.apk build/aligned.apk

echo "==> [5/5] Signing APK (v1+v2+v3) with apksigner"
KEYSTORE="build/quds_debug.jks"
if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair -v \
        -keystore "$KEYSTORE" \
        -storepass qudsandroid \
        -keypass qudsandroid \
        -alias qudskey \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Quds Native, OU=Mobile, O=Quds, L=Jerusalem, C=PS" >/dev/null 2>&1
fi

"$APKSIGNER" sign \
    --ks "$KEYSTORE" \
    --ks-key-alias qudskey \
    --ks-pass pass:qudsandroid \
    --key-pass pass:qudsandroid \
    --out releases/quds_android_demo.apk \
    build/aligned.apk

echo "==> Verifying APK signature & 16 KB page alignment"
"$APKSIGNER" verify --verbose releases/quds_android_demo.apk
"$ZIPALIGN" -c -P 16 4 releases/quds_android_demo.apk
ls -lh build/lib/arm64-v8a/libqudsapp.so build/lib/x86_64/libqudsapp.so releases/quds_android_demo.apk
