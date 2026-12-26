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
cp models/*.glb "$OUT/models/"
[ -e "$LINK/bin/lld-link.exe" ] || { cp "$LLVM"/clang.exe "$LLVM"/*.dll "$LINK/bin/"; cp "$LLVM/ld.lld.exe" "$LINK/bin/lld-link.exe"; }
for pair in kernel32 ucrt vcruntime:vcruntime140 bcrypt ws2_32 synchronization; do
    cp "$MINGW_LIB/lib${pair#*:}.a" "$LINK/lib/${pair%%:*}.lib"
done
CC="$LINK/bin/clang.exe --target=x86_64-pc-windows-msvc -O2 -ffreestanding -c"
$CC windows/crt/crt.c -o "$LINK/crt.obj"
echo 'int blood_engine_empty_library;' > "$LINK/empty.c"
$CC "$LINK/empty.c" -o "$LINK/empty.obj"
rm -f "$LINK"/lib/{msvcrt,oldnames,legacy_stdio_definitions}.lib
"$LLVM/llvm-ar" rcs "$LINK/lib/msvcrt.lib" "$LINK/crt.obj"
"$LLVM/llvm-ar" rcs "$LINK/lib/oldnames.lib" "$LINK/empty.obj"
"$LLVM/llvm-ar" rcs "$LINK/lib/legacy_stdio_definitions.lib" "$LINK/empty.obj"
export LIB="$(cygpath -w "$PWD/$LINK/lib")" BLOOD_CC="$(cygpath -m "$PWD/$LINK/bin/clang.exe")"

(cd core && blood build engine.root --emit cdylib --emit-header "../$OUT/engine.h" -o "../$OUT/engine.dll")
gcc -std=c17 -O2 -Wall -Wextra -Wno-cast-function-type -I "$OUT" -I render windows/host.c render/render.c "$OUT/engine.lib" -lopengl32 -lgdi32 -o "$OUT/host.exe"
gcc -std=c17 -O2 -Wall -Wextra -I "$OUT" windows/crt/check.c "$OUT/engine.lib" -o "$OUT/check.exe"
"$OUT/check.exe" models/tree.glb models/house.glb
if [ "${1:-}" = "--shot" ]; then
    "$OUT/host.exe" --shot "$OUT/shot.bmp"
    "$OUT/host.exe" --shot "$OUT/shot-moved.bmp" 0.4 -0.1 1.5
fi
