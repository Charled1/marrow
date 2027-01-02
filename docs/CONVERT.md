# Moving a game to Marrow

This is the guide an AI assistant gets from the engine's MCP server, and it reads just as well for people.

The converter moves **what can be seen and heard**: models, levels, sounds and fonts. **Rules are written again** in Blood, by
you or your assistant, because no program can turn a Unity script into good code on its own. Say so to whoever asked, and say
what is left out. Never pretend something came over that did not.

## The order of work

1. Look at the old project. List its scenes, characters, sounds, fonts and scripts, and what each script does.
2. Compare that list with "What the engine cannot do" below. Tell the owner what will be missing **before** starting.
3. `new_game` makes the game's folder.
4. Turn each level into one `.glb` (next section), then `import_scene`.
5. `add_file` for characters, single objects, sounds and the font. `check_file` explains any refusal.
6. Write the rules in `scene.blood`, one at a time. Run `blood check` after each.
7. Build and **look at the picture**: `scripts/windows.sh NAME --shot` writes `build/windows/shot.bmp`.
   `host.exe --play steps.txt` also plays: a list of taps, waits and pictures.

## Getting a `.glb`

| From | How |
|---|---|
| Blender | Export glTF Binary (`.glb`), with +Y up |
| Unity | Add the free package `com.unity.cloud.gltfast`, copy the folder `tools/unity` into `Assets/`, open the scene and choose Tools > Export scene for Marrow. `ExportForMarrow.cs` also says how to do it without a window. Things that scripts create while the game runs are not in the scene: export their models one by one |
| Godot 4 | Scene > Export As > glTF 2.0 Scene, as `.glb` |
| Unreal | The glTF Exporter plugin, as `.glb` |
| `.fbx`, `.obj`, `.blend`, `.usd`, `.stl`, `.ply` | `blender --background --factory-startup --python tools/to_glb.py -- in.fbx out.glb` |

If the engine refuses a `.glb`, run that file itself through `tools/to_glb.py`: it turns JPEG pictures into PNG, makes large ones
smaller, removes compression and splits everything into triangles.

Sounds must be 16-bit `.wav` (`ffmpeg -i in.ogg -c:a pcm_s16le out.wav`), fonts TrueType `.ttf`.

Only bring over work the owner has the right to use. Many asset store licences allow it only in some engines.

## What each part becomes

| There | Here |
|---|---|
| Scene, level | `level.blood`, made by `import_scene`: a list of models and places. `scripts/edit.sh <game>` opens it in the scene editor |
| Collider on something that stands still | `SOLIDS` in `level.blood`: a circle or a box for each model; see "What is solid" |
| Empty object used as a marker | `MARKS` in `level.blood`: spawn points, paths |
| Raycast from the mouse to the ground | `engine.draw.ground`; `engine.draw.on_screen` goes the other way |
| `Instantiate`, `Destroy` | A fixed list in `State` with a flag for each place in it |
| Prefab, packed scene | A model and a small Blood function that places it |
| GameObject, node, actor with a script | A struct in `State`, and a function that `step` calls |
| `Start`, `_ready`, `BeginPlay` | `open` |
| `Update`, `FixedUpdate`, `_process`, `Tick` | `step`, always 1/60 s (`engine.clock.STEP`). Never use the frame's own time for rules |
| Drawing between two steps | `before` and `now` in `State`, mixed in `frame` with `engine.clock.part` |
| Camera | `import_scene` keeps the scene's own as `EYE`, `AHEAD` and `ANGLE`; `engine.draw.view` in `frame`; `engine.orbit` for one that follows and turns |
| Directional light | `import_scene` keeps it as `SUN`; the light's direction in `engine.draw.view`. `engine.day` has the light of every hour |
| Point and spot lights | `import_scene` keeps them as `LAMPS` with place, colour, reach and cone, but not how bright they are; `engine.draw.shine` in `frame`, where they may also flicker or go out |
| Emissive colour | Comes over by itself, but not from a picture; `glow` of an `engine.draw.Draw` turns it up and down |
| Input, touch, mouse | `pointer` and `keys`; `engine.hands` gives a walking thumb and a looking thumb |
| Character controller | `engine.walker` walks, `engine.land.climb` fits each step to uneven ground, and `avoid` in `level.blood` lets it slide along the level's things |
| Terrain | Export it as a mesh. `import_scene` reads the height of uneven ground into `LAND` when other things stand on it: `engine.land.height` for feet, `engine.body.step_on` for loose things, `engine.land.over` for the camera |
| Animator | Every clip in the character's `.glb`, by name: `engine.act.play` for what repeats, `once` for what does not, `go` for standing, walking and running by speed. States and transitions are plain code |
| Audio source | `cues`, with loudness for left and right, and pitch |
| Canvas, control nodes | `engine.ui` plates, buttons and text |
| PlayerPrefs, saved games | `save` and `load` with numbered fields |
| Coroutine, timer | A number in `State` that `step` counts down |
| Event, signal | A plain function call, or a value in `State` that the next step reads |

**Numbers from scripts.** Unity is left-handed and the engine is not. `tools/unity` already mirrors the scene along x, so a place in a
script changes in the same way: Unity's `(x, y, z)` is `(-x, y, z)` here, and a heading in degrees becomes `-degrees * 3.14159 / 180`.
Forward stays `+z`. Sizes, speeds and times stay as they are. Check with one object you can find in both lists.

## What is solid

The colliders of the old project do not come over. `import_scene` measures every model instead: it takes the slice between 0.3 and
0.6 m above the model's lowest point and puts the smaller of a circle and a box around it. A tree is as wide as its trunk, and
grass and low steps are free. The shapes are `SOLIDS` in `level.blood`, one for each model, and every thing with that model is solid
where it stands, turned and sized with it. After `engine.walker.step`, one line keeps the character out of all of them:

```blood
village.level.avoid(mut s.walker, 0.0) // the height of the ground it walks on
```

What ends less than 0.3 m above that height is stepped over, and what begins 1.7 m above it is walked under. There is one shape for
each model, so an arch, a room or an L-shaped house is filled up; make such a thing from several objects. A shape of 100 square
metres or more with other things standing inside it is taken for ground and left open; `import_scene` names it.

The scene editor measures a model that is new to the level in the same way, and keeps every line of `SOLIDS` that is there.

**When a shape is wrong**, change its line in `SOLIDS`. If you mean to import the level again, which writes the list anew, correct it in
the game instead:

```blood
const LAMP: u64 = 3 // the lamp's place in SOLIDS

fn solids() -> [engine.level.Solid; 8] {
    let all = village.level.SOLIDS
    all[LAMP] = engine.level.open() // or post(radius), or block(half_width, half_depth), at size one
    all
}
```

and call `engine.level.avoid(mut s.walker, village.level.THINGS, solids(), 0.0)`. An import can change the order of the models, so look at the
number again after one. A level written by hand works the same way; `examples/farm/scene.blood` has one. A `level.blood` from before
`SOLIDS` still compiles, and gets them when it is imported again. Or add this line, and save it once in the editor after any change:

```blood
pub const SOLIDS: [engine.level.Solid; 0] = []
```

## What the engine cannot do yet

- Physics: `engine.body` has boxes and balls (Unity: `Rigidbody` with a box or sphere collider), up to 64 of them. No capsules, meshes, joints or triggers. The walking character is apart from it and pushes loose bodies through `engine.shove` (Unity: `CharacterController` with `OnControllerColliderHit` and `AddForce`). `engine.body.press` is a force for one step.
- Characters with more than 72 bones or 24 clips, two moves at once on different parts of the body, feet that fit the ground, shape keys.
- Shadows of lamps, more than eight lamps on one thing, glowing pictures, reflections of other things, custom shaders. Gloss, metal, normal maps and materials that blend, cut or let light through come over by themselves; glass bends nothing, and only its front is drawn.
- Particle systems do not come over, but `engine.puff` has smoke, dust, sparks and flames to start from (Unity: `ParticleSystem.Emit`). No pictures on particles and no collision.
- Painting terrain, more than one terrain or caves and bridges in it, level of detail. The camera sees 80 m, with haze
  from 18 to 42 m, unless you pick a longer lens with `engine.draw.view_through`.
- One model holds 21,845 triangles, 16 pictures of up to 2048 x 4096, and always repeats them. `import_scene` splits larger
  meshes by itself. A game holds 1,022 models and 8,192 things on screen.
- Networking, video, shops and advertisements.

## Blood in one minute

Read `blood guide` and `AGENTS.md` first; the language is young and changes. `let` makes a variable that may change, `const` a
fixed one. There are no classes, no inheritance and no null: use structs, functions, `Option` and `match`. A number's type
never changes by itself: write `n.to_f32()`. Copy what `examples/farm/scene.blood` does before inventing something.

`examples/tower` is a whole game moved this way: `level.blood` came from the converter, `rules.blood` holds what the Unity scripts
did, with tests and without a screen, and `scene.blood` joins the two.
