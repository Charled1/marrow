#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Usage: scripts/edit.sh <example> [--build | --play steps.txt]
# Opens the level of a game in the scene editor, on Windows. A game without a level gets one with the first save.
# --build only builds the editor. --play works on a copy of the level by a list of steps; see platform/windows/host.c.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
GAME="${1:-}"
[ -n "$GAME" ] && [ -f "examples/$GAME/scene.blood" ] || { echo "usage: scripts/edit.sh <a game in examples/>"; exit 1; }
blood pkg fetch > /dev/null
OUT=build/editor
mkdir -p "$OUT/files"
. scripts/windows-link.sh
blood build editor.exports --emit cdylib --emit-header "$OUT/engine.h" -o "$OUT/engine.dll" > /dev/null
gcc -std=c17 -O2 -Wall -Wextra -Wno-cast-function-type -DMARROW_EDITOR -I "$OUT" -I platform/render -I platform/sound -I platform/save platform/windows/host.c platform/windows/edit.c platform/render/render.c platform/sound/sound.c platform/save/save.c "$OUT/engine.lib" -lopengl32 -lgdi32 -lwinmm -o "$OUT/editor.exe"
rm -f "$OUT"/files/*
cp tools/editor/fonts/*.ttf "$OUT/files/"
shopt -s nullglob
MODELS=(examples/"$GAME"/models/*.glb)
[ ${#MODELS[@]} = 0 ] || cp "${MODELS[@]}" "$OUT/files/"
LEVEL="examples/$GAME/level.blood"
FROM="$LEVEL"
if [ ! -f "$LEVEL" ]; then
    FROM="$OUT/new.blood"
    sed "s/GAME/$GAME/" tools/editor/new.txt > "$FROM"
fi
case "${2:-}" in
    --build) echo "ok: built $OUT/editor.exe" ;;
    --play) cp "$FROM" "$OUT/copy.blood"; "$OUT/editor.exe" "$OUT/copy.blood" "$OUT/copy.blood" "$3" ;;
    *) "$OUT/editor.exe" "$FROM" "$LEVEL" ;;
esac
