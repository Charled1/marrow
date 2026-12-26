# blood-engine

[![test](https://github.com/Charled1/blood-engine/actions/workflows/test.yml/badge.svg)](https://github.com/Charled1/blood-engine/actions/workflows/test.yml)

**An open-source 3D game engine written in the [Blood programming language](https://blood-lang.org), for Android and Windows.**

![A farmer in front of a house and trees, drawn by blood-engine on Windows](docs/scene.png)

A game is one Blood file and a folder of models and sounds. The same code runs on a phone and on a PC.

## Three questions first

**Why not Unity or Godot?** If you want to ship a game this year, use them. This is for people who want an engine
they can read in an afternoon and change without asking anyone: about 2,300 lines of Blood, 1,000 lines of C, no
editor to install, no account, and an Android app under 1 MB.

**Why Blood?** It compiles to native code and has no garbage collector to pause a frame. A package declares what it may
touch, and the engine core declares *nothing*: the compiler refuses any file, network or system call in it. That keeps
the rules of a game testable without a screen.

**What works today?** This whole chain, on one Android phone and on Windows: window, touch or keyboard, a game loop with a
fixed step, animated characters, textures, shadows and sound. There is **no** text, menu, physics engine, saving or editor yet,
interfaces change without notice, and Blood itself is pre-alpha.

The name has nothing to do with the 1997 game *Blood* or its Build engine.

## Where it is going

The goal is a small engine in which everything that can be Blood is Blood, down to the file readers, and which a small team
can build a real 3D phone game with. C stays only where the operating system and the graphics driver begin, and that part shrinks over time.

1. Text and a simple interface
2. Saving
3. A small playable game made with the engine
4. A scene editor, and tools that bring existing 3D projects over

## What works in detail

| Feature | State |
|---|---|
| Android (arm64, API 28+, OpenGL ES 3.0) | Runs on the one phone tried so far |
| Windows (x64, OpenGL 3.3) | Works |
| Game loop | Rules run 60 times a second on any screen; the picture is drawn between two steps |
| Models from Blender (`.glb`) | Meshes, node transforms, normals, one colour and one picture per material |
| Textures | PNG inside the `.glb`, up to 2048 x 2048, always repeating. No JPEG, normal maps or see-through materials |
| Skeletal animation | One character, up to 32 bones, blends between an `idle` and a `walk` clip |
| Walking | Touch stick or WASD; slides along trees, the house and crates |
| Camera | Follows the character; drag to turn, pinch or wheel to zoom; moves in when something blocks the view |
| Light and shadow | One sun, sky light, distance haze; soft-edged shadows within 13 m of the character |
| Sound | 16-bit `.wav`, 16 at once, with left and right, pitch and loops |
| Text, menus, saving, physics | Not yet |
| Linux, macOS, iOS, web | Not supported |

## Quick start

You need [Blood 0.0.24](https://github.com/anomalyco/blood/releases/tag/v0.0.24), Git Bash, the Android SDK
(platform 36, build-tools 36.0.0) with NDK 28.2.13676358, a JDK, and MinGW-w64 GCC with the UCRT runtime (such as WinLibs). The NDK is needed
for Windows builds too, because its Clang and linker are used. Set your paths in [`scripts/env.sh`](scripts/env.sh).

```sh
scripts/windows.sh cube             # the smallest example; then run build/windows/host.exe
scripts/windows.sh farm             # the picture above
scripts/android.sh farm --install   # build, install and start on the connected phone
```

## Your first game

[`examples/cube/scene.blood`](examples/cube/scene.blood) is a whole game in one short file: input, a fixed step and a cube that
moves. Copy the folder, replace `cube` in its files with your own name, and build it the same way.

## How it works

```text
examples/     Blood: one folder per game. scene.blood is the game, exports.blood the bridge to C.
   |
core/         Blood: maths, camera, input, walking, animation, sound mixer, .glb, .png and .wav readers.
              Declares no capabilities and imports no C, so a new backend cannot break it.
   ^
platform/     C: render/ (OpenGL) and sound/ are shared; android/ and windows/ own the window, input and speaker.
```

`platform/` calls the game and never the other way round. Each frame, `engine_frame` returns a camera, the sun's view, the
character's bones and a list of *mesh, position, colour*; `engine_cues` returns the sounds to start. Replacing OpenGL, or
adding a system, means writing one folder in `platform/`.

## Use your own model

1. In Blender, give each part a material with a base colour or an image (UV mapped), then export as glTF Binary (`.glb`) with +Y up.
2. Put the file in the `models/` folder of your game and add its name to `model_name` in `scene.blood`.
3. Add an `engine.draw.thing(...)` line for it in `frame`.

An animated character needs one armature and two actions named `idle` and `walk`;
[`examples/farm/models/make_player.py`](examples/farm/models/make_player.py) builds the farmer that way.

Compressed meshes, outside buffers and shapes other than triangles are refused with a numbered error, never guessed at.

## Tests

GitHub runs the core tests, builds both examples for both systems and feeds them damaged files on every pull request. By hand:

```sh
blood check && blood lint && blood test --engine vm
scripts/windows.sh farm --shot # threads, 102,500 damaged files, two pictures and their sound in build/windows
scripts/lifecycle.sh           # on a phone: background and reopen 20 times, watching memory
```

## FAQ

**Can I sell a closed-source game made with it?** Yes. The MPL-2.0 covers the engine's own files, not your game.

**What must I share?** If you distribute the engine, the source of its files, including your changes to them, under the same licence.

**Is it a port of Unity?** No. It shares no code with Unity or any other engine.

**Why Blood?** To see how far a young language without a garbage collector can carry a real engine on a phone.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Coding agents should read [AGENTS.md](AGENTS.md) first.

## License

[Mozilla Public License 2.0](LICENSE). The licence does not grant rights to the project's name or logo.
