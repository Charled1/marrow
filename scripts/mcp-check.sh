#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Talks to the MCP server like an assistant would: makes a game, imports a level into it, and lets the
# compiler check the result. Works in build/mcp/try, never in the real examples. Run scripts/mcp.sh first.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
TRY=build/mcp/try
rm -rf "$TRY"; mkdir -p "$TRY/examples" "$TRY/docs"
cp -r core "$TRY/"; cp -r examples/cube "$TRY/examples/"; cp docs/CONVERT.md "$TRY/docs/"
echo 'Workspace { members: ["core", "examples/*"] }' > "$TRY/workspace.blood"
call() { printf '{"jsonrpc":"2.0","id":%s,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' "$@"; }
{
    echo '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"check","version":"1"}}}'
    echo '{"jsonrpc":"2.0","method":"notifications/initialized"}'
    echo '{"jsonrpc":"2.0","id":1,"method":"tools/list"}'
    call 2 guide '{}'
    call 3 new_game '{"game":"village"}'
    call 4 import_scene '{"game":"village","path":"tools/convert/test/village.glb"}'
    call 5 import_scene '{"game":"village","path":"tools/convert/test/village.glb"}'
    call 6 add_file '{"game":"village","path":"examples/farm/sounds/pop.wav"}'
    call 7 check_file '{"path":"examples/farm/models/player.glb"}'
    call 8 new_game '{"game":"../outside"}'
    call 9 check_file '{"path":"README.md"}'
} | build/mcp/marrow-mcp "$TRY" > "$TRY/answers.txt"
want() { # id, whether it is an error, words
    line="$(grep "\"id\":$1}" "$TRY/answers.txt")" || { echo "no answer to $1"; exit 1; }
    error=no; [[ "$line" == *'"isError":true'* ]] && error=yes
    [[ "$error" = "$2" && "$line" == *"$3"* ]] || { echo "wrong answer to $1: $line"; exit 1; }
}
want 1 no '"name":"import_scene"'
want 2 no 'Moving a game to Marrow'
want 3 no 'Made examples/village'
want 4 no '18 things, and 8 models (130 triangles)'
grep -q '^pub const EYE' "$TRY/examples/village/level.blood" && grep -q 'Mark { x: 1.0, y: 0.0, z: 5.0, angle: 1.5708 }, // start' "$TRY/examples/village/level.blood" && grep -q '^pub const SUN' "$TRY/examples/village/level.blood" && grep -q '^pub const LAMPS: .engine.draw.Lamp; 1.' "$TRY/examples/village/level.blood" && grep -q 'at: engine.space.V3 { x: 2.0, y: 2.5, z: 4.0 }.*// lantern' "$TRY/examples/village/level.blood"
# The ground is open, and a tree is as wide as its trunk.
grep -q 'level.open(), // ground$' "$TRY/examples/village/level.blood" && grep -q 'round: true, x: 0.0, z: 0.0, wide: 0.15, .*, // tree$' "$TRY/examples/village/level.blood"
want 5 yes 'already there'
want 6 no 'Copied to examples/village/sounds/pop.wav'
want 7 no '11 bones'
want 8 yes 'cannot be a game name'
want 9 yes 'can be checked'
# Follow the server's own instructions, then compile.
scene="$TRY/examples/village/scene.blood"
sed -i -e 's/^pub fn model_name(_: u32) -> str { "" }$/pub fn model_name(id: u32) -> str { village.level.model_name(id) }/' \
    -e 's/^    \(engine\.stage\.draw(.*)\)$/    let n = \1\n    village.level.draw(engine.draw.MODELS, mut out, n)/' "$scene"
[ "$(grep -c 'village\.level\.' "$scene")" = 2 ]
printf '\nfn walk(mut w: engine.walker.Walker) { village.level.avoid(mut w, 0.0) }\n' >> "$scene"
(cd "$TRY" && blood check)
echo "mcp check: passed"
