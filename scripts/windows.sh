#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Builds build/windows/{engine.dll,host.exe} without Visual Studio: Clang and LLD come from the
# Android NDK, the import libraries and GCC from MinGW-w64 (WinLibs, UCRT).
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
LLVM="$(ls -d "$NDK"/toolchains/llvm/prebuilt/windows-x86_64/bin)"
: "${MINGW_LIB:=$(gcc -print-file-name=libkernel32.a | xargs dirname)}"
OUT=build/windows; LINK=$OUT/link
mkdir -p "$LINK/bin" "$LINK/lib" "$OUT/models"
cp models/*.glb sounds/*.wav "$OUT/models/"
[ -e "$LINK/bin/lld-link.exe" ] || { cp "$LLVM"/clang.exe "$LLVM"/*.dll "$LINK/bin/"; cp "$LLVM/ld.lld.exe" "$LINK/bin/lld-link.exe"; }
for pair in kernel32 ucrt vcruntime:vcruntime140 bcrypt ws2_32 synchronization; do
    cp "$MINGW_LIB/lib${pair#*:}.a" "$LINK/lib/${pair%%:*}.lib"
done
CC="$LINK/bin/clang.exe --target=x86_64-pc-windows-msvc -O2 -ffreestanding -c"
$CC windows/crt/crt.c -o "$LINK/crt.obj"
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

(cd core && blood build engine.root --emit cdylib --emit-header "../$OUT/engine.h" -o "../$OUT/engine.dll")
gcc -std=c17 -O2 -Wall -Wextra -Wno-cast-function-type -I "$OUT" -I render -I sound windows/host.c render/render.c sound/sound.c "$OUT/engine.lib" -lopengl32 -lgdi32 -lwinmm -o "$OUT/host.exe"
gcc -std=c17 -O2 -Wall -Wextra -I "$OUT" windows/crt/check.c "$OUT/engine.lib" -o "$OUT/check.exe"
"$OUT/check.exe" models/*.glb sounds/*.wav
if [ "${1:-}" = "--shot" ]; then
    "$OUT/host.exe" --shot "$OUT/shot.bmp"
    "$OUT/host.exe" --shot "$OUT/shot-moved.bmp" -0.35 0 1.6 -0.8 -0.4 50
fi
