#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# Plays every play of every example, then breaks a copy of a game in four ways and looks whether an assistant would be told.
# Works in build/play/try, never in the real examples. Run scripts/stage.sh first. A Windows without OpenGL 3.3, like the one of GitHub,
# can only compile the games.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
export BLOOD_HOME # for the copy below, which has no Blood of its own
if [[ "$(uname -s)" = M* ]]; then
    # An assistant starts the server outside Git Bash, where Windows finds none of our tools.
    PATH=/c/Windows/System32 build/stage/marrow-stage.exe "$(cygpath -m "$PWD")" play cube first 2> build/play.txt || {
        grep -q 'no OpenGL 3.3' build/play.txt || { cat build/play.txt; exit 1; }
        rm build/play.txt
        echo "play check: the game compiles; nothing is played, because this computer has no OpenGL 3.3"
        exit 0
    }
fi
for play in examples/*/*.play; do
    game="$(basename "$(dirname "$play")")"; name="$(basename "$play" .play)"
    scripts/play.sh "$game" "$name" 2> build/play.txt || { cat build/play.txt; exit 1; }
    echo "$game/$name: $(tail -1 build/play.txt)"
done
rm build/play.txt
TRY=build/play/try
rm -rf "$TRY"; mkdir -p "$TRY/examples" "$TRY/docs" "$TRY/build/stage"
cp -r core platform scripts "$TRY/"; cp -r examples/tower "$TRY/examples/"; cp docs/STAGE.md docs/PLAY.md "$TRY/docs/"; END=; case "$(uname -s)" in MINGW* | MSYS*) END=.exe; cp build/stage/bash.txt build/stage/here.sh "$TRY/build/stage/" ;; esac
cp "build/stage/shot$END" "$TRY/build/stage/"
echo 'Workspace { members: ["core", "examples/*"] }' > "$TRY/workspace.blood"
RULES="$TRY/examples/tower/rules.blood"
cp "$RULES" "$TRY/rules.blood"
ask() { # the arguments of `play`; the answer goes to $line
    line="$({
        echo '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"check","version":"1"}}}'
        echo '{"jsonrpc":"2.0","method":"notifications/initialized"}'
        printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"play","arguments":%s}}\n' "$1"
    } | "build/stage/marrow-stage$END" "$TRY" | grep '"id":1}')"
}
want() { # whether it is an error, words
    error=no; [[ "$line" == *'"isError":true'* ]] && error=yes
    [[ "$error" = "$1" && "$line" == *"$2"* ]] || { echo "wanted $2, got: ${line:0:1500}"; exit 1; }
}
broken() { # what to change in the rules, and into what
    cp "$TRY/rules.blood" "$RULES"
    grep -qF "$1" "$RULES" || { echo "the rules no longer hold: $1"; exit 1; }
    FIND="$1" PUT="$2" perl -0pi -e 's/\Q$ENV{FIND}\E/$ENV{PUT}/' "$RULES"
}
PLAY='{"game":"tower","name":"first","picture":320}'
ask "$PLAY"; want no '9 checks passed'; want no '"mimeType":"image/png"'; whole="$line"
ask "$PLAY"; [ "$line" = "$whole" ] || { echo "the same play gave another game"; exit 1; }
ask '{"game":"tower","text":"tapp \"Play\"\nwait\n"}'; want yes 'Did you mean `tap`?'; want yes 'line 2: the seconds is missing'
ask '{"game":"tower","edits":[{"find":"tapp","put":"tap"},{"find":"Play","put":"Pley"},{"find":"wait","put":"wait 1"}],"picture":0}'; want yes 'Did you mean `Play`?'
ask '{"game":"../tower"}'; want yes 'is not a game name'
ask '{"game":"tower","name":"none"}'; want yes 'there is no examples/tower/none.play yet'
# Towers that see nobody, a place past the end of the path, a name that is not there, and a loop without an end.
broken 'let best = reach' 'let best = reach * 0.0'
ask "$PLAY"; want yes 'STOPPED at line 18'; want yes 'They got through'
broken 'if e.next.to_u64() + 1 < PATH' 'if e.next.to_u64() < PATH'
ask '{"game":"tower","name":"lost","picture":0}'; want yes 'THE GAME BROKE at line'; want yes 'bounds'
broken 'let k = kind(t.kind)' 'let k = kinds(t.kind)'
ask "$PLAY"; want yes 'does not compile'; want yes 'rules.blood'
broken 't.look = t.look + LOOK' 'while t.look <= 0.0 { t.look = t.look * 1.0 }'
ask "$PLAY"; want yes 'a loop without an end'
cp "$TRY/rules.blood" "$RULES"
ask "$PLAY"; want no '9 checks passed'
[ -z "$(find "$TRY/build/play/tower" -name '*.ppm' -o -name '*.steps')" ]
echo "play check: passed"
