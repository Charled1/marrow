# Marrow

[![test](https://github.com/Charled1/marrow/actions/workflows/test.yml/badge.svg)](https://github.com/Charled1/marrow/actions/workflows/test.yml)

[![Buy me a coffee](https://img.shields.io/badge/buy%20me%20a%20coffee-FFDD00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/claventoffh)

**An open-source 3D game engine written in the [Blood programming language](https://blood-lang.org), for Android and Windows.**

![Four scenes drawn by Marrow: a farmer walks past a house, a village appears from an imported file, towers shoot enemies on a path, and a tree is placed in the scene editor](docs/demo.gif)

<details>
<summary>Türkçe</summary>

![Aynı dört sahne, Türkçe yazılarla: yürüyen çiftçi, dosyadan gelen köy, kuleler ve düşmanlar, sahne editörüne konan ağaç](docs/demo-tr.gif)

</details>

A game is one Blood file and a folder of models and sounds. The same code runs on a phone and on a PC.

![A farmer, two villagers and hens in front of a house and trees, drawn by Marrow on Windows](docs/scene.png)

## Three questions first

**Why not Unity or Godot?** If you want to ship a game this year, use them. This is for people who want an engine
they can read in an afternoon and change without asking anyone: the engine itself is about 2,700 lines of Blood and
1,700 lines of C. No account, nothing to install but the tools below, and an Android app under 1 MB.

**Why Blood?** It compiles to native code and has no garbage collector to pause a frame. A package declares what it may
touch, and the engine core declares *nothing*: the compiler refuses any file, network or system call in it. That keeps
the rules of a game testable without a screen.

**What works today?** This whole chain, on one Android phone and on Windows: window, touch or keyboard, a game loop with a
fixed step, animated characters, textures, shadows, sound, text, a menu, saving, and crates that fall and tumble, plus a scene editor on Windows. It is young:
interfaces change without notice, and Blood itself is pre-alpha.

Marrow is where blood is made. The project was called blood-engine until December 2026, and has nothing to do with the 1997 game *Blood*, its Build engine, or the Minecraft mod loader named Marrow.

![A tower-defence level with a winding path, three towers and an enemy with a health bar](docs/tower.png)

The level above was taken out of a real Unity game by the converter in this repository, and its rules were written again in
Blood: [`examples/tower`](examples/tower/NOTICE.md).

![The pause menu of the farm example, a wooden sign on two ropes](docs/menu.png)

![Clear water over pebbles between stones, with lily pads and reeds, and smoke rising from the chimney of a house](docs/pond.png)

![The same farm at night: lit windows, lanterns that light the grass around them, and a campfire between stones](docs/night.png)

![The farmer pushes a crate up a grassy hill among trees; other crates lie tilted on the slope](docs/hills.png)

![A farmer in a straw hat leaning into a wooden crate and pushing it over the grass](docs/push.png)

![A red ball flying into a pyramid of wooden crates on a stone, the crates tumbling apart](docs/topple.png)

The crates above are held up and knocked over by [`core/body.blood`](core/body.blood), the engine's own physics, in
[`examples/topple`](examples/topple/scene.blood).

## Where it is going

The goal is a small engine in which everything that can be Blood is Blood, down to the file readers, and which a small team
can build a real 3D phone game with. C stays only where the operating system and the graphics driver begin, and that part shrinks over time.

A small Unity game already runs on it, and its level can be changed in the [scene editor](#the-scene-editor) and played from there with one click. Many animated characters move at once, and they can push crates around. Glass, water, cut-out leaves, smoke, fire and sparks are in, lamps light the night, and the farm lies among hills. Next come weaker phones.

## What works in detail

| Feature | State |
|---|---|
| Android (arm64, API 28+, OpenGL ES 3.0) | Runs on the one phone tried so far |
| Windows (x64, OpenGL 3.3) | Works |
| Game loop | Rules run 60 times a second on any screen; the picture is drawn between two steps |
| Models from Blender (`.glb`) | Meshes, node transforms, normals, a colour, a picture and a finish per material, vertex colours |
| Gloss, metal and bumps | From roughness, metal, clear coat and normal maps of a material, and five patterns without a picture from Bob models. A mirror shows the sky and the ground, not the things around it. A surface of roughness 0.5 or more without any of these is drawn as before, at the same cost |
| Textures | PNG inside the `.glb` or beside it, up to 2048 wide and 4096 high, always repeating. No JPEG |
| See-through | Glass and water from a material that blends or lets light through (`KHR_materials_transmission`), leaves from one that cuts; any thing can fade as a whole. Glass does not bend what is behind it |
| Outdoors | Leaves and grass in the wind, a sea with foam, a sky with clouds, snow, wet ground, mist and turning leaves, each off until a [game asks for it](docs/OUTDOORS.md) |
| Particles | Up to 1,024 round ones in a picture: smoke, dust, sparks, flames or your own. They do not bump into anything |
| Skeletal animation | Many characters at once, each up to 72 bones and 24 named clips, blending from one move to the next. No separate moves for upper and lower body, no feet fitted to the ground |
| Walking | Touch stick or WASD; slides along whatever stands in the way, climbs hills and turns aside where they are too steep |
| Terrain | One ground of 65 x 65 heights, made in Blender or taken from an imported level; characters, crates, balls and the camera follow it. No caves or bridges in it, no painting tool |
| Collision | A thing placed in a level is solid as well: one circle or box for each model, measured by the converter and the editor or written by hand |
| Camera | Follows the character; drag to turn, pinch or wheel to zoom; a game leaves out what blocks the view, and its shadow stays |
| Light and shadow | One sun or moon with a time of day, sky light, distance haze; soft-edged shadows within 13 m of the character. Up to 32 lamps in a picture, round or as a cone, of which the eight nearest to the camera light each thing. Lamps cast no shadows, so they shine through walls |
| Sound | 16-bit `.wav`, 16 at once, with left and right, pitch and loops |
| Text | Any TrueType font (`.ttf`), sharp at every size; Latin letters with accents, line breaks. No other scripts and no kerning |
| Interface | Rounded plates, rings, shadows, pictures from one sheet, buttons, a slider and a choice; text from the system's keyboard; adapts to wide and tall screens. The example is in English and Turkish |
| Saving | Numbered fields with a checksum, so old saves open in new versions; the last good file always survives a crash or a full disk |
| Moving from other engines | An MCP server for AI assistants, written in Blood: takes a whole level apart into models and places. Rules are written again |
| Scenes as text | An MCP server with which an AI assistant builds a scene in a few lines, gets sizes, mistakes and a picture back, and a game opens the text without a new build; on Windows it follows changes while it runs. On Windows and Linux |
| Games played by an assistant | The same server compiles a game, plays it by a few lines of text and tells what was on the screen, what moved, what was heard, which check failed and in which line it broke, with a picture. On Windows and Linux |
| Scene editor | Windows only. Places models and markers; colours, sounds and rules are still written in Blood |
| Physics | Up to 64 boxes and balls that fall, tip, slide, bounce and stack, and sleep when they rest. A walking character pushes them, slower the heavier they are. No other shapes, joints or springs yet |
| Linux, macOS, iOS, web | Not supported, apart from the assistant's tools on Linux |

## Quick start

You need Git Bash, the Android SDK
(platform 36, build-tools 36.0.0) with NDK 28.2.13676358, a JDK, and MinGW-w64 GCC with the UCRT runtime (such as WinLibs). The NDK is needed
for Windows builds too, because its Clang and linker are used. The scripts name what is
missing and look for the SDK in `ANDROID_HOME`, or in `Android/Sdk` in your home folder. A Blood you already have is used through `BLOOD_HOME`.

```sh
git clone https://github.com/Charled1/marrow && cd marrow
scripts/install-blood.sh            # downloads Blood into build/blood and checks it
scripts/windows.sh cube             # the smallest example; then run build/windows/host.exe
scripts/windows.sh farm             # the picture above
scripts/windows.sh topple           # throw balls at crates
scripts/windows.sh tower            # the tower-defence game moved from Unity
scripts/android.sh farm --install   # build, install and start on the connected phone
```

## Your first game

[`examples/cube/scene.blood`](examples/cube/scene.blood) is a whole game in one short file: input, a fixed step and a cube that
moves. Copy the folder, replace `cube` in its files with your own name, and build it the same way.

## The scene editor

![The tower level in the editor: a red box around the chosen rocks, a card with their direction, size and height, a Play button and a shelf of models](docs/editor.png)

```sh
scripts/edit.sh tower    # opens examples/tower/level.blood, on Windows
```

The shelf holds every `.glb` in the game's `models/` folder, and a flag for markers such as spawn points. Click a model, then the place
where it should stand. It saves plain Blood: moving a tree changes that tree's line and no other, so a level can be read,
compared and merged like any code. A model that is new to the level also gets a shape to bump into ([what is solid](docs/CONVERT.md#what-is-solid)). A line the editor could not write back unchanged is refused with its number. **Play** saves the level, builds the game in a few seconds and starts it from the beginning, without touching your own saved game.

| | |
|---|---|
| Choose, move | Click; click again for what lies behind; drag the chosen thing |
| Look around | Drag the ground or WASD, right button to turn, wheel to come closer, `F` for the chosen thing, `Home` for the game's own view |
| Change | `Q` `E` turn, `+` `-` size, Page Up and Down height, `Ctrl+D` copy, `Del` delete, `G` grid |
| Undo, save | `Ctrl+Z` `Ctrl+Y`, `Ctrl+S` |
| Play, stop | `F5` |

The editor is itself a Marrow game: the same renderer, interface and rays, in [`tools/editor`](tools/editor/scene.blood). A game without a level gets a new `level.blood`;
draw it as [`examples/tower/scene.blood`](examples/tower/scene.blood) does.

## Bring your game over

**Anything can be Marrow.**

![Wireframes of a donut, a car, a duck, a rocket, a robot, a whole island and a level from a Unity game turn into coloured Marrow scenes as a red line passes over them](docs/mcp.gif)

<details>
<summary>Türkçe: Her şey Marrow olabilir.</summary>

![Aynı sahneler, Türkçe yazılarla: donut, araba, ördek, roket, robot, koca bir ada ve bir Unity oyununun bölümü, kırmızı çizgi geçince Marrow sahnesine dönüşüyor](docs/mcp-tr.gif)

</details>

The engine has its own [MCP](https://modelcontextprotocol.io) server, also written in Blood, so an AI assistant can move work
from Unity, Godot, Unreal or Blender with you:

```sh
scripts/mcp.sh                                                        # builds build/mcp/marrow-mcp
claude mcp add marrow -- "$PWD/build/mcp/marrow-mcp" "$PWD"   # or the same command in another assistant
```

Then ask, for example: *"Move the level in village.glb into a new Marrow game."* The server makes the game, saves every different
mesh as one model, writes each object's place and shape as Blood code, and lists what the engine cannot show. `tools/to_glb.py` turns
`.fbx`, `.obj`, `.blend` and `.usd` files into the `.glb` it reads, with Blender.

It moves what can be seen and heard. **Scripts are not translated by a button**: the assistant rewrites the rules in Blood with the
[guide](docs/CONVERT.md), which also says what the engine cannot do yet. The server reads the files you name, writes only
inside `examples/`, and can neither start programs nor use the network.

A second server lets an assistant build scenes itself. It writes a few lines of text, gets back sizes, mistakes such as a cup that
floats, and a small picture from the engine's own renderer, and sends only what changes:

```sh
scripts/stage.sh   # builds build/stage/marrow-stage and prints the command that adds it to Claude Code
```

On Windows run it in Git Bash, with the tools of the quick start, and again after moving the engine or one of these tools: the server
remembers where they are, as an assistant starts it outside Git Bash. On Linux it needs GCC, `libegl-dev` and `libgl-dev`, and no screen or graphics
card. On Windows pictures need a graphics driver with OpenGL 3.3, as the games do; nothing appears on the screen.

The language fits on [one page](docs/STAGE.md). A game opens its `scene.stage` when it starts, so a change
needs no build, and `scripts/windows.sh <game> --live` shows changes in the running game. A scene can also become a `level.blood`.

The same server closes the circle: the assistant **plays the game**. With `tap "Play"`, `hold up for 2` and `see "You held!" within 120`
it gets the words on the screen, what moved, the sounds and a picture. When a rule is wrong it gets the step that failed, or the line of Blood that
broke; it mends the rule and plays the same again, which takes about two seconds. The steps fit on [one page](docs/PLAY.md), and a
play that is kept is a test: `scripts/play.sh tower first`. Playing runs the game's own code, which Blood keeps from files and the network.

## How it works

```text
examples/     Blood: one folder per game. scene.blood is the game, exports.blood the bridge to C.
   |
core/         Blood: maths, camera, input, walking, animation, sound mixer, interface, .glb, .png, .wav and .ttf readers.
              Declares no capabilities and imports no C, so a new backend cannot break it.
   ^
platform/     C: render/ (OpenGL), sound/ and save/ are shared; android/ and windows/ own the window, input and speaker.
              agent/ draws and plays for an assistant, without a window.
```

`tools/convert` is the MCP server and uses the readers in `core/`; `tools/editor` is the scene editor; `core/stage.blood` holds a scene written as text, `tools/stage` checks it, `tools/play` reads plays and puts their answers into words, and `tools/agent` is the MCP server for both. `platform/` calls the game and never the other way round. Each frame, `engine_frame` returns a camera, the sun's view, the
character's bones and a list of *mesh, position, colour*; `engine_cues` returns the sounds to start. The interface is a second list, of flat rectangles and letters. Replacing OpenGL, or
adding a system, means writing one folder in `platform/`.

## Use your own model

1. In Blender, give each part a material with a base colour or an image (UV mapped), then export as glTF Binary (`.glb`) with +Y up.
2. Put the file in the `models/` folder of your game and add its name to `model_name` in `scene.blood`.
3. Add an `engine.draw.thing(...)` line for it in `frame`.

An animated character needs one armature and an action per move; code plays them by name (`engine.act.play(a, rig, "wave")`).
[`examples/farm/models/make_player.py`](examples/farm/models/make_player.py) builds the farmer and the villagers that way.

Compressed meshes, outside buffers and shapes other than triangles are refused with a numbered error, never guessed at.

## Let players keep their save

On Android a player can put the save into a file of their own, in the phone's storage or a cloud, and open it after installing the
game again or on another phone. It needs no permission. A game joins in with two more exports:

```blood
/// Asked after every picture: 0 nothing, 1 save in a file (write a name for it to `name`), 2 ask for a file, 3 open the offered file.
@export("engine_file_wanted")
pub fn file_wanted(mut s: mygame.scene.State, mut name: [u8]) -> u32 { ... }

/// 1 saved, 2 not saved or not read, 3 the player chose `file`, 4 open `file` now.
@export("engine_file_news")
pub fn file_news(mut s: mygame.scene.State, what: u32, file: [u8]) { ... }
```

Check a chosen file with `engine.save.good` and ask the player before a 3 replaces what they have. When the player cancels, nothing is heard.

## Tests

GitHub runs the core tests, builds the examples for both systems and feeds them damaged files on every pull request. By hand:

```sh
blood pkg fetch && blood check && blood lint && blood test --engine vm --skip-tag slow
blood test --tag slow --engine native --release # long physics tests; on Windows, run `. scripts/env.sh; . scripts/windows-link.sh` first
scripts/windows.sh farm --shot # threads, saves, 120,000 damaged files, three pictures and their sound in build/windows
scripts/edit.sh tower --play steps.txt # works in the editor by such a list, on a copy of the level
build/windows/host.exe --play steps.txt # plays a game by a list of taps and saves pictures; see platform/windows/host.c
scripts/mcp.sh && scripts/mcp-check.sh # a whole conversation with the MCP server, then compiles what it made
scripts/stage.sh && scripts/stage-check.sh # builds a scene through the other server, changes it in a running game, then compiles its level
scripts/play-check.sh           # plays every play of the examples, then breaks a game in four ways; needs scripts/stage.sh
scripts/lifecycle.sh           # on a phone: background and reopen 20 times, watching memory
```

## FAQ

**Can I sell a closed-source game made with it?** Yes. The MPL-2.0 covers the engine's own files, not your game.

**What must I share?** If you distribute the engine, the source of its files, including your changes to them, under the same licence.

**Is it a port of Unity?** No. It shares no code with Unity or any other engine.

**Why Blood?** To see how far a young language without a garbage collector can carry a real engine on a phone.

## Support

The engine is free and stays free. If you like where it is going, you can [buy me a coffee](https://buymeacoffee.com/claventoffh).

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Coding agents should read [AGENTS.md](AGENTS.md) first.

## License

[Mozilla Public License 2.0](LICENSE). The licence does not grant rights to the project's name or logo.

`examples/tower` was moved from an MIT-licensed Unity game with models by Kenney (CC0); see its [notice](examples/tower/NOTICE.md).

The font in `examples/farm/fonts` and `examples/tower/fonts` is a part of [Baloo 2](https://github.com/EkType/Baloo2) by its project authors, under the [SIL Open Font License](examples/farm/fonts/OFL.txt).
