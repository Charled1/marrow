#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Usage: scripts/edit.sh <example> [--build | --play steps.txt]
# Opens the level of a game in the scene editor, on Windows. A game without a level gets one with the first save.
# F5 or the button Play builds the game with the level as it is and starts it, by this script with --game.
# --build only builds the editor. --play works on a copy of the level by a list of steps; see platform/windows/host.c.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
GAME="${1:-}"
[ -n "$GAME" ] && [ -f "examples/$GAME/scene.blood" ] || { echo "usage: scripts/edit.sh <a game in examples/>"; exit 1; }
blood pkg fetch > /dev/null
shopt -s nullglob
if [ "${2:-}" = "--game" ]; then
    OUT=build/play
    mkdir -p "$OUT/files"
    . scripts/windows-link.sh
    blood build "$GAME.exports" --emit cdylib --emit-header "$OUT/engine.h" -o "$OUT/engine.dll"
    # The host is the same for every game, so it is only built when its own files change.
    PARTS=(platform/windows/host.c platform/render/render.c platform/sound/sound.c platform/save/save.c)
    [ -n "$(find platform "$OUT/host.exe" -newer "$OUT/host.exe" -name '*.[ch]' 2>&1)" ] &&
        gcc -std=c17 -O2 -Wall -Wextra -Wno-cast-function-type -I "$OUT" -I platform/render -I platform/sound -I platform/save "${PARTS[@]}" "$OUT/engine.lib" -lopengl32 -lgdi32 -lwinmm -o "$OUT/host.exe"
    rm -f "$OUT"/files/*
    FILES=(examples/"$GAME"/models/*.glb examples/"$GAME"/models/*.png examples/"$GAME"/sounds/*.wav examples/"$GAME"/fonts/*.ttf examples/"$GAME"/*.stage)
    [ ${#FILES[@]} = 0 ] || cp "${FILES[@]}" "$OUT/files/"
    exit 0
fi
OUT=build/editor
mkdir -p "$OUT/files"
. scripts/windows-link.sh
blood build editor.exports --emit cdylib --emit-header "$OUT/engine.h" -o "$OUT/engine.dll" > /dev/null
gcc -std=c17 -O2 -Wall -Wextra -Wno-cast-function-type -DMARROW_EDITOR -I "$OUT" -I platform/render -I platform/sound -I platform/save platform/windows/host.c platform/windows/edit.c platform/render/render.c platform/sound/sound.c platform/save/save.c "$OUT/engine.lib" -lopengl32 -lgdi32 -lwinmm -o "$OUT/editor.exe"
rm -f "$OUT"/files/*
cp tools/editor/fonts/*.ttf "$OUT/files/"
MODELS=(examples/"$GAME"/models/*.glb examples/"$GAME"/models/*.png)
[ ${#MODELS[@]} = 0 ] || cp "${MODELS[@]}" "$OUT/files/"
LEVEL="examples/$GAME/level.blood"
FROM="$LEVEL"
if [ ! -f "$LEVEL" ]; then
    FROM="$OUT/new.blood"
    sed "s/GAME/$GAME/" tools/editor/new.txt > "$FROM"
fi
export MARROW_PLAY="\"$(cygpath -m "$BASH")\" scripts/edit.sh $GAME --game"
case "${2:-}" in
    --build) echo "ok: built $OUT/editor.exe" ;;
    --play) cp "$FROM" "$OUT/copy.blood"; "$OUT/editor.exe" "$OUT/copy.blood" "$OUT/copy.blood" "$3" ;;
    *) "$OUT/editor.exe" "$FROM" "$LEVEL" ;;
esac
