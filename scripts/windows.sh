#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Usage: scripts/windows.sh [example] [--shot]. The example is a folder in examples/, farm by default.
# Builds build/windows/{engine.dll,host.exe} without Visual Studio: Clang and LLD come from the
# Android NDK, the import libraries and GCC from MinGW-w64 (WinLibs, UCRT).
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
EXAMPLE=farm; FLAG=
for a in "$@"; do case "$a" in --*) FLAG=$a;; *) EXAMPLE=$a;; esac; done
[ -f "examples/$EXAMPLE/scene.blood" ] || { echo "no examples/$EXAMPLE"; exit 1; }
shopt -s nullglob
FILES=(examples/"$EXAMPLE"/models/*.glb examples/"$EXAMPLE"/sounds/*.wav examples/"$EXAMPLE"/fonts/*.ttf)
LLVM="$(ls -d "$NDK"/toolchains/llvm/prebuilt/windows-x86_64/bin)"
: "${MINGW_LIB:=$(gcc -print-file-name=libkernel32.a | xargs dirname)}"
OUT=build/windows; LINK=$OUT/link
mkdir -p "$LINK/bin" "$LINK/lib" "$OUT/files"
rm -f "$OUT"/files/*
[ ${#FILES[@]} = 0 ] || cp "${FILES[@]}" "$OUT/files/"
[ -e "$LINK/bin/lld-link.exe" ] || { cp "$LLVM"/clang.exe "$LLVM"/*.dll "$LINK/bin/"; cp "$LLVM/ld.lld.exe" "$LINK/bin/lld-link.exe"; }
for pair in kernel32 ucrt vcruntime:vcruntime140 bcrypt ws2_32 synchronization; do
    cp "$MINGW_LIB/lib${pair#*:}.a" "$LINK/lib/${pair%%:*}.lib"
done
CC="$LINK/bin/clang.exe --target=x86_64-pc-windows-msvc -O2 -ffreestanding -c"
$CC platform/windows/crt/crt.c -o "$LINK/crt.obj"
rm -f "$LINK"/lib/{msvcrt,oldnames,legacy_stdio_definitions}.lib
"$LLVM/llvm-ar" rcs "$LINK/lib/msvcrt.lib" "$LINK/crt.obj"
# Older MinGW-w64 releases lack these two, so take them from Windows itself. The libraries are named
# after two that Blood always asks for and that would otherwise be empty.
import_from() { # library, DLL, function
    printf 'LIBRARY %s\nEXPORTS\n%s\n' "$2" "$3" > "$LINK/$1.def"
    "$LLVM/llvm-dlltool" -m i386:x86-64 -d "$LINK/$1.def" -l "$LINK/lib/$1.lib"
}
import_from oldnames api-ms-win-crt-runtime-l1-1-0.dll _exit
import_from legacy_stdio_definitions api-ms-win-crt-private-l1-1-0.dll "_setjmp == __intrinsic_setjmp"
export LIB="$(cygpath -w "$PWD/$LINK/lib")" BLOOD_CC="$(cygpath -m "$PWD/$LINK/bin/clang.exe")"

blood build "$EXAMPLE.exports" --emit cdylib --emit-header "$OUT/engine.h" -o "$OUT/engine.dll"
gcc -std=c17 -O2 -Wall -Wextra -Wno-cast-function-type -I "$OUT" -I platform/render -I platform/sound -I platform/save platform/windows/host.c platform/render/render.c platform/sound/sound.c platform/save/save.c "$OUT/engine.lib" -lopengl32 -lgdi32 -lwinmm -o "$OUT/host.exe"
gcc -std=c17 -O2 -Wall -Wextra -I "$OUT" -I platform/render -I platform/save platform/windows/crt/check.c platform/save/save.c platform/render/render.c "$OUT/engine.lib" -lopengl32 -o "$OUT/check.exe"
mkdir -p "$OUT/saves"
"$OUT/check.exe" "$OUT/saves/"
[ ${#FILES[@]} = 0 ] || printf '%s\n' "${FILES[@]}" | xargs -P 4 -n 1 "$OUT/check.exe" -
if [ "$FLAG" = "--shot" ]; then
    "$OUT/host.exe" --shot "$OUT/shot.bmp"
    "$OUT/host.exe" --shot "$OUT/shot-moved.bmp" -0.35 0 1.6 -0.8 -0.4 50
    "$OUT/host.exe" --shot "$OUT/shot-menu.bmp" 0 0 1 0 0 50 menu
fi
