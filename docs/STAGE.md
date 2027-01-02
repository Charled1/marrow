# Scenes as text

One thing to a line. Metres and degrees, y is up. `//` starts a note.

```
sky 17.5                                    // hour, 0 to 24; 15 when left out
ground 24 #6f9b58                           // width, color; its top is at height 0
put house at 0 -3 as home                   // a model of the game, at x z
put crate at 5 0 -2 every 1.1 0 0 times 3   // at x y z; a row, each copy one step on
box 2.2 0.75 1.1 at 3.5 1 turn 20 color #8a5a34 as table   // width height depth
ball 0.25 on table at 0.4 0.1               // on top of the table, measured from its middle and turned with it
put tree in -11 -11 11 11 times 12 size 0.8 1.3 seed 5 gap 0.3   // spread over x1 z1 x2 z2
put hero at 1 2.5 turn 30 play walk time 0.3
lamp at 0 2 1 color #ffcc88 reach 6 power 1.5
camera 8 5 9 to 0 1 0 angle 50              // without it, the picture shows everything
```

- `y` is the height of a thing's lowest point. `at x z` stands on height 0. Use `on` to put things on others.
- `turn` is counter-clockwise from above. At 0 a model looks towards +z, the near side of the picture when there is no camera.
- Options, in any order: `at`, `on`, `turn`, `size`, `color #rrggbb`, `alpha`, `as` name, `play` clip, `time`, `every` dx dy dz, `in` x1 z1 x2 z2, `times`, `seed`, `gap`, `loose`.
- `in` keeps copies clear of each other and of all things above it in the text, so write it last. It turns each one by chance unless there is a `turn`.
- `loose` stops the report about a thing that should float or stand inside another, such as a chair in a house.

Work like this:

1. `models` once, then `scene` with the whole `text`.
2. Mend with `edits`; do not send the text again. `{"find":"at 3.5 1","put":"at 4 1"}` changes, an empty `find` adds lines at the end.
3. Trust the numbers of the report for distances, and the picture for looks. Leave pictures out with `picture: 0` while only numbers matter. `camera` looks from elsewhere once.
4. A new game shows its `scene.stage` by itself, see below. For a game with a `level.blood` of its own, `write_level` writes the scene as one.

The report compares the boxes around things, so round or hollow things may be told though nothing touches. The picture comes from the engine's own renderer and stands still: no rules, smoke or menus. To see the running game, `play` it, see `docs/PLAY.md`.

## In a game

The game names the file, and keeps the scene in its `State` as `stage: engine.stage.Stage`. `examples/cube` does all of this:

```blood
pub fn stage_name() -> str { "scene.stage" }
pub fn stage(mut s: State, text: str, models: [engine.set.Model]) { let _ = engine.stage.open(mut s.stage, text, models) }
```

- `engine.stage.draw` adds it to the picture, `avoid` keeps the walker out of it, `step` moves its clips on, `dress` gives the view its light and lamps.
- `engine.stage.find(s.stage, "table")` is the number in `s.stage.things` of what has `as table`. Rules may move, turn, tint and hide it.
- Models of the scene need no line in `model_name`. Whoever starts the game anew keeps `s.stage`, as the file is read only once.
- The text needs no build. `scripts/windows.sh <game> --live` starts the game and shows the scene again when the `.stage` file or one of its models changes; what the rules had moved goes back to where the text says. A mistake leaves the old scene and stands in the title of the window. On Android the text comes with the app.
