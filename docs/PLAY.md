# Playing a game by text

One step to a line. The game runs without a window, sixty steps a second, and the same play always gives the same game. `//` starts a note.

```
screen tall              // or wide, or two sides such as 16 10. These lines come first, and can all be left out:
language tr              // en when left out
mouse                    // no touch screen
hour 20                  // of the day, 12 when left out

tap "Play"               // words on the screen; waits up to 3 seconds for them
wait 2                   // seconds of the game
later 3600               // the clock jumps this many seconds, as after the game was closed for so long
tap enemy 2              // the second `enemy`, as the answer counts them; a model, `box` or `ball`
tap at 4 0 -2            // a place in the world
tap 0.93 0.08            // a place in the picture, from the left and from the top, 0 to 1
drag 0.2 0.8 to 0.3 0.6 for 1.5
hold up right fast for 2 // the keys: left right up down, fast is Shift
zoom 1.5
back                     // the phone's back button, or Escape
type "Ada"               // when the game asks for a text
see "Wave 2" within 20   // stops here if the words do not come. Without `within` they must be there now
gone "Play"
count enemy >= 3 within 5 // also <= 3, or 3 for exactly three
look                     // tells what is there, in words
photo                    // the same with a picture; at most 4
```

The answer ends with a look and a picture of the end. A look gives the words on the screen with their place in the picture, the things of each model with their place in metres (`#2` is the number for `tap`), and the sounds since the last look. Only what moved since the look before, or since the start, is told one by one.

Work like this:

1. Play to the place that matters. Write what should happen as `see`, `gone` and `count`, before you look whether it does.
2. Read the answer first. `STOPPED` names the step that did not work out, `THE GAME BROKE` the line of Blood and why. Use the picture for looks only, and `picture: 0` while numbers are enough.
3. Mend the rules in `examples/<game>/*.blood`, then call `play` with nothing but the game: it compiles what changed and plays the same again. Mistakes of the compiler come back as they are.
4. Look once on a tall and once on a wide screen.
5. Keep the play. `scripts/play.sh <game> <name>` plays it again without an assistant and fails when a check does.

`PLAY_FROM=<file> scripts/play.sh <game> <name>` goes on from a saved game, and `PLAY_TO=<file>` writes one at the end, also after a step that did not work out. So a long game can be played in pieces. Give full paths, on Windows such as `C:/games/a.bin`. A game without `engine_save` has nothing to keep.

The server compiles and runs the game you wrote. What it cannot tell: how a thing feels in the hand, how sound sounds, and how fast the game is on a phone. A thing in the list may be hidden behind another one, and one that only turns counts as still. Characters the game moves are told by the place of their feet.
