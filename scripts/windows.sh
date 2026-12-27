#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Usage: scripts/windows.sh [example] [--shot]. The example is a folder in examples/, farm by default.
# Builds build/windows/{engine.dll,host.exe} with Blood and MinGW-w64 GCC, then runs the checks.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
blood pkg fetch > /dev/null # the packages of tools/convert, once
EXAMPLE=farm; FLAG=
for a in "$@"; do case "$a" in --*) FLAG=$a;; *) EXAMPLE=$a;; esac; done
[ -f "examples/$EXAMPLE/scene.blood" ] || { echo "no examples/$EXAMPLE"; exit 1; }
shopt -s nullglob
FILES=(examples/"$EXAMPLE"/models/*.glb examples/"$EXAMPLE"/sounds/*.wav examples/"$EXAMPLE"/fonts/*.ttf)
OUT=build/windows
mkdir -p "$OUT/files"
rm -f "$OUT"/files/*
[ ${#FILES[@]} = 0 ] || cp "${FILES[@]}" "$OUT/files/"
. scripts/windows-link.sh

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
