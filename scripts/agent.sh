# SPDX-License-Identifier: MPL-2.0
# How stage.sh, play.sh and their checks compile on this system. Sourced by them, after env.sh.
case "$(uname -s)" in
MINGW* | MSYS*)
    END=.exe
    # here.sh, below, brings the linker along, which takes a while to get ready.
    [ -n "${MARROW_LINK:-}" ] || . scripts/windows-link.sh
    library() { echo "$1/$2.dll"; }
    link_with() { echo "$1/$2.lib -lopengl32 -lgdi32 -lshell32"; } ;;
*)
    END=
    library() { echo "$1/lib$2.so"; }
    link_with() { echo "-L $1 -l$2 -lEGL -lGL -lm -Wl,-rpath,\$ORIGIN"; } ;;
esac
# Compiles platform/agent/<program>.c for the library <name>, which lies in <folder> with its engine.h.
program() { # program, folder, name
    # shellcheck disable=SC2046 # the words of link_with are meant to fall apart
    gcc -std=gnu17 -O2 -Wall -Wextra -Wno-cast-function-type -I "$2" -I platform/render "platform/agent/$1.c" platform/render/render.c $(link_with "$2" "$3") -o "$2/$1$END"
}
