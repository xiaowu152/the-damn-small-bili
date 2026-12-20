#!/bin/sh
# build the-damn-small-bili.apk (no root, NativeActivity + JNI)
# deps: NDK r26b in ~/android/android-ndk-r26b, build-tools 34 in ~/android/android-14,
#       platform 33 android.jar in ~/android/android-13/android.jar, openjdk 17
set -e
cd "$(dirname "$0")"
# jdk: use the downloaded one when the system has no javac
if ! command -v javac >/dev/null 2>&1; then
  for d in /home/user/jdk/jdk-* ; do [ -x "$d/bin/javac" ] && PATH="$d/bin:$PATH" && export PATH && break; done
fi
NDK=${NDK:-$HOME/android/android-ndk-r26b}
BT=${BT:-$HOME/android/android-14}
AJ=${AJ:-$HOME/android/android-13/android.jar}
TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
OUT=${OUT:-/tmp/bili_apk}
rm -rf "$OUT" build
mkdir -p "$OUT/libs/arm64-v8a" "$OUT/libs/armeabi-v7a" build/classes build/dex build/apk_root/lib/arm64-v8a build/apk_root/lib/armeabi-v7a

# 1. native libs (armeabi-v7a + arm64-v8a), font16.bin embedded via objcopy .o
cd ..
$TC/aarch64-linux-android21-clang -O2 -shared -fPIC -DBILI_EMBED_FONT -I. -I$NDK/sources/android/native_app_glue \
    -o "$OUT/libs/arm64-v8a/libbili.so" gui.c $NDK/sources/android/native_app_glue/android_native_app_glue.c android/font16_a64.o -landroid -llog -lm
$TC/armv7a-linux-androideabi21-clang -O2 -shared -fPIC -DBILI_EMBED_FONT -I. -I$NDK/sources/android/native_app_glue \
    -o "$OUT/libs/armeabi-v7a/libbili.so" gui.c $NDK/sources/android/native_app_glue/android_native_app_glue.c android/font16_arm.o -landroid -llog -lm
cd apk

# 2. java bridge -> dex
javac --release 8 -nowarn -cp "$AJ" -d build/classes src/org/damnsmall/bili/*.java
$BT/d8 --lib "$AJ" --min-api 21 --output build/dex build/classes/org/damnsmall/bili/*.class

# 3. package + align + sign
$BT/aapt2 link --manifest AndroidManifest.xml -I "$AJ" -A assets -o build/base.apk --min-sdk-version 21 --target-sdk-version 33
cp build/dex/classes.dex build/apk_root/
cp "$OUT/libs/arm64-v8a/libbili.so" build/apk_root/lib/arm64-v8a/
cp "$OUT/libs/armeabi-v7a/libbili.so" build/apk_root/lib/armeabi-v7a/
(cd build/apk_root && zip -q -X ../base.apk classes.dex && zip -q -X -r ../base.apk lib)
$BT/zipalign -f -p 4 build/base.apk build/aligned.apk
KS=${KS:-../debug.ks}
[ -f "$KS" ] || keytool -genkeypair -keystore "$KS" -alias androiddebugkey -storepass android -keypass android \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
$BT/apksigner sign --ks "$KS" --ks-pass pass:android --key-pass pass:android --min-sdk-version 21 --out ../the-damn-small-bili.apk build/aligned.apk
$BT/apksigner verify -v ../the-damn-small-bili.apk | head -4
ls -la ../the-damn-small-bili.apk
md5sum ../the-damn-small-bili.apk
