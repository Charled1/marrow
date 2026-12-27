# Tool locations. Override any of these before calling the scripts.
: "${BLOOD_HOME:=$PWD/build/blood}" # where scripts/install-blood.sh puts it
# A path such as C:/blood would fall apart at its colon in PATH.
! command -v cygpath > /dev/null || BLOOD_HOME="$(cygpath -u "$BLOOD_HOME")"
: "${ANDROID_HOME:=$HOME/Android/Sdk}"
: "${NDK_VERSION:=28.2.13676358}"
export PATH="$BLOOD_HOME/bin:$PATH"
NDK="$(cygpath -m "$ANDROID_HOME" 2>/dev/null || echo "$ANDROID_HOME")/ndk/$NDK_VERSION"
export ANDROID_NDK_HOME="$NDK"
lack() { echo "missing: $1" >&2; echo "  $2" >&2; exit 1; }
[ -x "$BLOOD_HOME/bin/blood" ] || [ -x "$BLOOD_HOME/bin/blood.exe" ] || lack "Blood in $BLOOD_HOME" "Run scripts/install-blood.sh, or set BLOOD_HOME to a Blood 0.0.24 you have."
