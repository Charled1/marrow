#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Builds a scene through the MCP server like an assistant would, changes the scene of a running game, and compiles the level it wrote. Works in
# build/stage/try, never in the real examples. Run scripts/stage.sh first.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
TRY=build/stage/try
rm -rf "$TRY"; mkdir -p "$TRY/examples" "$TRY/docs" "$TRY/build/stage"
cp -r core "$TRY/"; cp -r examples/cube "$TRY/examples/"; cp docs/STAGE.md "$TRY/docs/"
mkdir "$TRY/examples/cube/models"; cp examples/farm/models/{house,tree,player,hen,crate,pond}.glb "$TRY/examples/cube/models/"
[ ! -e build/stage/shot ] || cp build/stage/shot build/stage/libstage.so "$TRY/build/stage/"
echo 'Workspace { members: ["core", "examples/*"] }' > "$TRY/workspace.blood"
call() { printf '{"jsonrpc":"2.0","id":%s,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' "$@"; }
{
    echo '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"check","version":"1"}}}'
    echo '{"jsonrpc":"2.0","method":"notifications/initialized"}'
    call 1 guide '{}'
    call 2 models '{"game":"cube"}'
    call 3 scene '{"game":"cube","text":"ground 20 #6f9b58\nput hous at 0 -2\nput player at 2 2 play wak\nbox 1 1 at 0 0\n"}'
    call 4 scene '{"game":"cube","edits":[{"find":"hous ","put":"house "},{"find":"wak","put":"walk"},{"find":"box 1 1 at","put":"box 1 1 1 at 4"},{"find":"","put":"ball 0.5 at 4 3 0\n"}]}'
    call 5 scene '{"game":"cube","edits":[{"find":"at 4 3 0","put":"at 4 1 0"}],"picture":320}'
    call 6 scene '{"game":"cube","camera":"0 2 9 to 0 1 0","picture":0}'
    call 7 scene '{"game":"cube","edits":[{"find":"at","put":"on"}]}'
    call 8 write_level '{"game":"cube"}'
    call 9 write_level '{"game":"cube"}'
    call 10 scene '{"game":"../cube","text":"ball 1"}'
    call 11 scene '{"game":"cube","name":"../x","text":"ball 1"}'
} | build/stage/marrow-stage "$TRY" > "$TRY/answers.txt"
want() { # id, whether it is an error, words
    line="$(grep "\"id\":$1}" "$TRY/answers.txt")" || { echo "no answer to $1"; exit 1; }
    error=no; [[ "$line" == *'"isError":true'* ]] && error=yes
    [[ "$error" = "$2" && "$line" == *"$3"* ]] || { echo "wrong answer to $1: ${line:0:2000}"; exit 1; }
}
want 1 no 'Scenes as text'
want 2 no 'house: '
# A scene with mistakes is kept, and every mistake is told.
want 3 yes 'Did you mean `house`?'
want 3 yes 'line 4: the depth must be a number'
want 4 no 'line 5 (ball) floats 2 m'
want 5 no '4 things'
if [ -e build/stage/shot ]; then want 5 no '"mimeType":"image/png"'; else want 5 no 'No picture'; fi
want 6 no '4 things'
want 7 yes 'nothing was changed'
want 8 no 'Wrote examples/cube/level.blood'
want 9 no 'Wrote examples/cube/level.blood'
want 10 yes 'is not a game name'
want 11 yes 'is not a scene name'
[ -z "$(ls "$TRY/build/stage" | grep -v -e '^shot$' -e '^libstage.so$')" ]
# A game shows a changed scene without a new build.
if [ -e build/stage/shot ]; then
    printf 'ground 14 #6f9b58\nput house at 0 -4\nput player at 2 2 play walk time 0.2\nput hen at -2 2 play peck\nput pond at -4 0\n' > "$TRY/one.stage"
    printf 'ground 14 #6f9b58\nput hen at 2 2 play walk time 0.3\nput crate at -2 0 every 1.1 0 0 times 3\nput tree at 0 -4\nput player at -2 3\nbox 1 2 1 at 4 0 color #a33\n' > "$TRY/two.stage"
    (cd "$TRY" && blood build cube.exports --emit cdylib --emit-header build/stage/engine.h -o build/stage/libgame.so)
    gcc -std=gnu17 -O2 -Wall -Wextra -I "$TRY/build/stage" -I platform/render platform/linux/live.c platform/render/render.c -L "$TRY/build/stage" -lgame -lEGL -lGL -lm -Wl,-rpath,'$ORIGIN' -o "$TRY/build/stage/live"
    "$TRY/build/stage/live" "$TRY/examples/cube" "$TRY/one.stage" "$TRY/two.stage" "$TRY/two.ppm"
fi
# Follow the server's own instructions, then compile.
scene="$TRY/examples/cube/scene.blood"
sed -i -e 's/^pub fn model_name(_: u32) -> str { "" }$/pub fn model_name(id: u32) -> str { cube.level.model_name(id) }/' \
    -e 's/^    \(engine\.stage\.draw(.*)\)$/    let n = \1\n    cube.level.draw(engine.draw.MODELS, mut out, n)/' "$scene"
[ "$(grep -c 'cube\.level\.' "$scene")" = 2 ]
printf '\nfn walk(mut w: engine.walker.Walker) { cube.level.avoid(mut w, 0.0) }\n' >> "$scene"
(cd "$TRY" && blood check)
echo "stage check: passed"
