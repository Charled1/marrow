#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Builds the MCP server that brings work from other engines over: build/mcp/blood-engine-mcp.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
blood pkg fetch > /dev/null # the packages of tools/convert, once
mkdir -p build/mcp
END=
case "$(uname -s)" in MINGW* | MSYS*) . scripts/windows-link.sh; END=.exe ;; esac
blood build convert.main --release -o "build/mcp/blood-engine-mcp$END"
