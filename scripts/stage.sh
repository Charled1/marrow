#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Builds the MCP server that lets an AI assistant build scenes: build/stage/marrow-stage. On Linux it also builds
# build/stage/shot, which draws their pictures; that needs GCC, libegl-dev and libgl-dev.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
blood pkg fetch > /dev/null # the packages of tools/agent, once
OUT=build/stage
mkdir -p "$OUT"
END=
case "$(uname -s)" in
MINGW* | MSYS*) . scripts/windows-link.sh; END=.exe ;;
Linux)
    blood build stage.exports --emit cdylib --emit-header "$OUT/engine.h" -o "$OUT/libstage.so"
    gcc -std=gnu17 -O2 -Wall -Wextra -DMARROW_STAGE -I "$OUT" -I platform/render platform/linux/shot.c platform/render/render.c -L "$OUT" -lstage -lEGL -lGL -lm -Wl,-rpath,'$ORIGIN' -o "$OUT/shot" ;;
esac
blood build agent.main --release -o "$OUT/marrow-stage$END"
