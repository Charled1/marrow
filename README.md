# blood-engine

[![test](https://github.com/Charled1/blood-engine/actions/workflows/test.yml/badge.svg)](https://github.com/Charled1/blood-engine/actions/workflows/test.yml)

**An open-source 3D game engine written in the [Blood programming language](https://blood-lang.org), for Android and Windows.**

![A farmer in front of a house and trees, drawn by blood-engine on Windows](docs/scene.png)

One Blood code base computes the scene. Thin C hosts open the window, pass on touches and draw with OpenGL.
There is no Unity, Godot or raylib underneath, and no Visual Studio is needed to build it.

> **Status: early.** A skinned character walks through a lit 3D scene made in Blender. There is no sound,
> physics engine, text or editor yet, and the interface changes without notice. Blood itself is pre-alpha.
> The name has nothing to do with the 1997 game *Blood* or its Build engine.

## What works

| Feature | State |
|---|---|
| Android (arm64, API 28+, OpenGL ES 3.0) | Runs on the one phone tried so far |
| Windows (x64, OpenGL 3.3) | Works |
| Models from Blender (`.glb`) | Meshes, node transforms, normals, one colour and one picture per material |
| Textures | PNG inside the `.glb`, up to 2048 x 2048, always repeating; the PNG reader is pure Blood. No JPEG, normal maps or see-through materials |
| Skeletal animation | One character, up to 32 bones, blends between an `idle` and a `walk` clip |
| Walking | Touch stick or WASD; slides along trees, the house and crates |
| Camera | Follows the character; drag to turn, pinch or wheel to zoom; moves in when something blocks the view |
| Light | One sun, sky light, distance haze |
| Shadows | The sun's shadows within 13 m of the character, from a 2048 x 2048 shadow map with soft edges |
| Sound, text, physics | Planned |
| Linux, macOS, iOS, web | Not supported |

## Quick start

You need [Blood 0.0.24](https://github.com/anomalyco/blood/releases/tag/v0.0.24), Git Bash, the Android SDK
(platform 36, build-tools 36.0.0) with NDK 28.2.13676358, a JDK, and MinGW-w64 GCC with the UCRT runtime (such as WinLibs). The NDK is needed
for Windows builds too, because its Clang and linker are used. Set your paths in [`scripts/env.sh`](scripts/env.sh).

```sh
scripts/windows.sh             # build and check; then run build/windows/host.exe
scripts/android.sh --install   # build, install and start on the connected phone
```

## How it works

```text
core/      Blood: scene, walking, camera, input, .glb, PNG and animation reader. No system calls, no FFI imports.
  |        C ABI: engine_mesh, engine_asset, engine_model, engine_picture, engine_rig, engine_pointer, engine_frame ...
render/    C: uploads each mesh once, then draws the list the core returns every frame.
  |
android/   C: NativeActivity, EGL, touch        windows/   C: Win32, WGL, mouse
```

The core never touches the GPU. Each frame, `engine_frame` returns a camera, the sun's view for shadows, the character's bones and a list of *mesh, position, colour*.
That keeps the engine testable without a screen and makes a new platform a matter of one small host.

## Use your own model

1. In Blender, give each part a material with a base colour or an image (UV mapped), then export as glTF Binary (`.glb`) with +Y up.
2. Put the file in `models/` and add its name to `asset_name` in [`core/root.blood`](core/root.blood).
3. Add a `thing(...)` line for it in `frame`.

An animated character needs one armature and two actions named `idle` and `walk`;
[`models/make_player.py`](models/make_player.py) builds the farmer that way.

Compressed meshes, outside buffers and shapes other than triangles are refused with a numbered error, never guessed at.

## Tests

GitHub runs the core tests, both builds and the damaged-file check on every pull request. By hand:

```sh
cd core && blood check . && blood lint . && blood test --engine vm .
scripts/windows.sh --shot      # threads, 81,500 damaged model files, two pictures in build/windows
scripts/lifecycle.sh           # on a phone: background and reopen 20 times, watching memory
```

## Roadmap

1. Sound, text and a simple interface
2. A small playable game made with the engine
3. A scene editor

## FAQ

**Can I sell a closed-source game made with it?** Yes. The MPL-2.0 covers the engine's own files, not your game.

**What must I share?** If you distribute the engine, the source of its files, including your changes to them, under the same licence.

**Is it a port of Unity?** No. It shares no code with Unity or any other engine.

**Why Blood?** To see how far a young language without a garbage collector can carry a real engine on a phone.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Coding agents should read [AGENTS.md](AGENTS.md) first.

## License

[Mozilla Public License 2.0](LICENSE). The licence does not grant rights to the project's name or logo.
