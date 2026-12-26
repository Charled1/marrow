# Tool locations. Override any of these before calling the scripts.
: "${BLOOD_HOME:=/e/blood-tools/blood-0.0.24}"
: "${ANDROID_HOME:=$HOME/Android/Sdk}"
: "${NDK_VERSION:=28.2.13676358}"
export PATH="$BLOOD_HOME/bin:$PATH"
NDK="$(cygpath -m "$ANDROID_HOME" 2>/dev/null || echo "$ANDROID_HOME")/ndk/$NDK_VERSION"
export ANDROID_NDK_HOME="$NDK"
