#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Builds the MCP server that lets an AI assistant build scenes and play games, build/stage/marrow-stage, and build/stage/shot,
# which draws its pictures. On Linux that needs GCC, libegl-dev and libgl-dev; on Windows run it in Git Bash, with the same tools as
# scripts/windows.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
blood pkg fetch > /dev/null # the packages of tools/agent, once
OUT=build/stage
mkdir -p "$OUT"
. scripts/agent.sh
blood build stage.exports --emit cdylib --emit-header "$OUT/engine.h" -o "$(library "$OUT" stage)"
program shot "$OUT" stage
blood build agent.main --release -o "$OUT/marrow-stage$END"
ROOT="$PWD"
if [ -n "$END" ]; then
    # An assistant starts the server outside Git Bash, where neither this shell nor the tools are found. So it is told where they are,
    # and here.sh finds everything as it is now.
    ROOT="$(cygpath -m "$PWD")"
    cygpath -m "$BASH" > "$OUT/bash.txt"
    {
        echo '# Written by scripts/stage.sh. Run that again after moving the engine or one of its tools.'
        for name in PATH BLOOD_HOME ANDROID_HOME NDK_VERSION LIB BLOOD_CC; do printf 'export %s=%q\n' "$name" "${!name}"; done
        echo 'export MARROW_LINK=ready'
        echo 'cd "${0%/*}/../.." && exec bash scripts/play.sh "$@"'
    } > "$OUT/here.sh"
fi
echo "To let Claude Code use it, or the same command in another assistant:"
echo "  claude mcp add marrow-stage -- \"$ROOT/$OUT/marrow-stage$END\" \"$ROOT\""
