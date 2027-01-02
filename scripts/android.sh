#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Usage: scripts/android.sh [example] [--install]. The example is a folder in examples/, farm by default.
# Builds build/android/engine.apk. Pass --install to put it on the connected phone and start it.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
blood pkg fetch > /dev/null # the packages of tools/convert, once
EXAMPLE=farm; FLAG=
for a in "$@"; do case "$a" in --*) FLAG=$a;; *) EXAMPLE=$a;; esac; done
[ -f "examples/$EXAMPLE/scene.blood" ] || { echo "no examples/$EXAMPLE"; exit 1; }
unset BLOOD_CC LIB # left by windows-link.sh, for another linker
shopt -s nullglob
FILES=(examples/"$EXAMPLE"/models/*.glb examples/"$EXAMPLE"/models/*.png examples/"$EXAMPLE"/sounds/*.wav examples/"$EXAMPLE"/fonts/*.ttf examples/"$EXAMPLE"/*.stage)
for d in "ndk/$NDK_VERSION" platforms/android-36 build-tools/36.0.0; do
    [ -d "$ANDROID_HOME/$d" ] || lack "$ANDROID_HOME/$d" "Install it with: sdkmanager \"${d//\//;}\", or set ANDROID_HOME."
done
command -v jar > /dev/null || lack "jar" "Install a JDK and add its bin folder to PATH."
SDK="$(cygpath -m "$ANDROID_HOME" 2>/dev/null || echo "$ANDROID_HOME")"
LLVM="$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin)"
TOOLS="$SDK/build-tools/36.0.0"
JAR="$SDK/platforms/android-36/android.jar"
OUT=build/android
GLUE="$NDK/sources/android/native_app_glue"
rm -rf "$OUT/apk"; mkdir -p "$OUT/apk/lib/arm64-v8a" "$OUT/apk/assets"
[ ${#FILES[@]} = 0 ] || cp "${FILES[@]}" "$OUT/apk/assets/"

blood build "$EXAMPLE.exports" --emit cdylib --emit-header "$OUT/engine.h" --target android-arm64 -o "$OUT/apk/lib/arm64-v8a/libengine.so"
"$LLVM/clang" --target=aarch64-linux-android28 -std=c17 -O2 -Wall -Wextra -Wno-unused-parameter -fPIC -shared \
    -I "$OUT" -I platform/render -I platform/sound -I platform/save -I "$GLUE" platform/android/host.c platform/android/files.c platform/android/typing.c platform/android/feel.c platform/android/edge.c platform/render/render.c platform/sound/sound.c platform/save/save.c "$GLUE/android_native_app_glue.c" \
    -L "$OUT/apk/lib/arm64-v8a" -lengine -landroid -laaudio -llog -lEGL -lGLESv3 -lm -Wl,-z,defs -u ANativeActivity_onCreate \
    -Wl,-z,max-page-size=16384 -Wl,-soname,libhost.so -o "$OUT/apk/lib/arm64-v8a/libhost.so"
# Every game is an app of its own, with its own saves. One with a name of its own brings its own manifest.
APP="io.github.charled1.marrow.$EXAMPLE"
OWN="examples/$EXAMPLE/AndroidManifest.xml"
if [ -f "$OWN" ]; then
    cp "$OWN" "$OUT/AndroidManifest.xml"
    APP="$(sed -n 's/.*[ \t]package="\([^"]*\)".*/\1/p' "$OWN" | head -n 1)"
    [ -n "$APP" ] || { echo "$OWN names no package"; exit 1; }
else
    sed -e "s/package=\"[^\"]*\"/package=\"$APP\"/" -e "s/android:label=\"[^\"]*\"/android:label=\"$EXAMPLE\"/" platform/android/AndroidManifest.xml > "$OUT/AndroidManifest.xml"
fi
# The window in java/ can also ask the player for files. Android wants a class for that.
rm -rf "$OUT/java"; mkdir -p "$OUT/java"
javac -nowarn --release 11 -classpath "$JAR" -d "$OUT/java" platform/android/java/io/github/charled1/marrow/*.java
java -cp "$TOOLS/lib/d8.jar" com.android.tools.r8.D8 --release --min-api 28 --lib "$JAR" --output "$OUT/apk" "$OUT"/java/io/github/charled1/marrow/*.class
"$TOOLS/aapt2" link -I "$JAR" --manifest "$OUT/AndroidManifest.xml" -o "$OUT/raw.apk"
(cd "$OUT/apk" && "$(command -v jar)" -u -0 -f ../raw.apk *)
"$TOOLS/zipalign" -f -P 16 4 "$OUT/raw.apk" "$OUT/engine.apk"
KEY="$HOME/.android/debug.keystore"
if [ ! -e "$KEY" ]; then
    mkdir -p "$HOME/.android"
    keytool -genkeypair -keystore "$KEY" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
fi
java -jar "$TOOLS/lib/apksigner.jar" sign --ks "$KEY" --ks-pass pass:android --key-pass pass:android "$OUT/engine.apk"
"$TOOLS/zipalign" -c -P 16 4 "$OUT/engine.apk"
ls -l "$OUT/engine.apk"
if [ "$FLAG" = "--install" ]; then
    adb install -r "$OUT/engine.apk"
    adb shell am start -W -n "$APP/io.github.charled1.marrow.Screen"
fi
