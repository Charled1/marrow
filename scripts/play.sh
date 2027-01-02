#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Compiles a game so that it can be played without a window, on Linux: build/play/<game>/play. With more words it also plays:
#   scripts/play.sh cube         only compiles
#   scripts/play.sh cube first   plays examples/cube/first.play and ends with 1 when a check fails; needs scripts/stage.sh once
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
GAME="${1:?which game? scripts/play.sh <folder in examples/> [play]}"
[[ "$GAME" =~ ^[a-z][a-z0-9_]*$ && -f "examples/$GAME/exports.blood" ]] || { echo "there is no game $GAME in examples/" >&2; exit 1; }
if [ -n "${2:-}" ]; then exec build/stage/marrow-stage "$PWD" play "$GAME" "$2"; fi
OUT="build/play/$GAME"
mkdir -p "$OUT"
blood build "$GAME.exports" --emit cdylib --emit-header "$OUT/engine.new" -o "$OUT/libgame.so"
# The C side only changes with the engine.
cmp -s "$OUT/engine.new" "$OUT/engine.h" || cp "$OUT/engine.new" "$OUT/engine.h"
for file in "$OUT/engine.h" platform/linux/play.c platform/linux/window.h platform/render/render.c platform/render/render.h platform/render/gl.h; do
    if [ ! -e "$OUT/play" ] || [ "$file" -nt "$OUT/play" ]; then
        gcc -std=gnu17 -O2 -Wall -Wextra -I "$OUT" -I platform/render platform/linux/play.c platform/render/render.c -L "$OUT" -lgame -lEGL -lGL -lm -Wl,-rpath,'$ORIGIN' -o "$OUT/play"
        break
    fi
done
