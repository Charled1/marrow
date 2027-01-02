#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Compiles a game so that it can be played without a window: build/play/<game>/play. With more words it also plays:
#   scripts/play.sh cube         only compiles
#   scripts/play.sh cube first   plays examples/cube/first.play and ends with 1 when a check fails; needs scripts/stage.sh once
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
GAME="${1:?which game? scripts/play.sh <folder in examples/> [play]}"
[[ "$GAME" =~ ^[a-z][a-z0-9_]*$ && -f "examples/$GAME/exports.blood" ]] || { echo "there is no game $GAME in examples/" >&2; exit 1; }
if [ -n "${2:-}" ]; then case "$(uname -s)" in MINGW* | MSYS*) exec build/stage/marrow-stage.exe "$(cygpath -m "$PWD")" play "$GAME" "$2" ;; *) exec build/stage/marrow-stage "$PWD" play "$GAME" "$2" ;; esac; fi
OUT="build/play/$GAME"
mkdir -p "$OUT"
. scripts/agent.sh
blood build "$GAME.exports" --emit cdylib --emit-header "$OUT/engine.new" -o "$(library "$OUT" game)"
# The C side only changes with the engine.
cmp -s "$OUT/engine.new" "$OUT/engine.h" || cp "$OUT/engine.new" "$OUT/engine.h"
for file in "$OUT/engine.h" platform/agent/play.c platform/agent/window.h platform/render/render.c platform/render/render.h platform/render/gl.h; do
    if [ ! -e "$OUT/play$END" ] || [ "$file" -nt "$OUT/play$END" ]; then program play "$OUT" game; break; fi
done
