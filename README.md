# blood-engine

[![test](https://github.com/Charled1/blood-engine/actions/workflows/test.yml/badge.svg)](https://github.com/Charled1/blood-engine/actions/workflows/test.yml)

**An open-source 3D game engine written in the [Blood programming language](https://blood-lang.org), for Android and Windows.**

![A house and trees drawn by blood-engine on Windows](docs/scene.png)

One Blood code base computes the scene. Thin C hosts open the window, pass on touches and draw with OpenGL.
There is no Unity, Godot or raylib underneath, and no Visual Studio is needed to build it.

> **Status: early.** It draws a lit 3D scene with models from Blender and an orbit camera. There is no animation,
> sound, physics, texture or editor yet, and the interface changes without notice. Blood itself is pre-alpha.
> The name has nothing to do with the 1997 game *Blood* or its Build engine.

## What works

| Feature | State |
|---|---|
| Android (arm64, API 28+, OpenGL ES 3.0) | Runs on the one phone tried so far |
| Windows (x64, OpenGL 3.3) | Works |
| Models from Blender (`.glb`) | Still meshes, node transforms, normals, one colour per material |
| Camera | Drag to turn, pinch or wheel to zoom, tap |
| Light | One sun, sky light, distance haze |
| Shadows, textures, animation, sound, physics | Planned |
| Linux, macOS, iOS, web | Not supported |

## Quick start

You need [Blood 0.0.24](https://github.com/anomalyco/blood/releases/tag/v0.0.24), Git Bash, the Android SDK
(platform 36, build-tools 36.0.0) with NDK 28.2.13676358, a JDK, and MinGW-w64 GCC (WinLibs, UCRT). The NDK is needed
for Windows builds too, because its Clang and linker are used. Set your paths in [`scripts/env.sh`](scripts/env.sh).

```sh
scripts/windows.sh             # build and check; then run build/windows/host.exe
scripts/android.sh --install   # build, install and start on the connected phone
```

## How it works

```text
core/      Blood: scene, camera, input, .glb reader. No system calls, no FFI imports.
  |        C ABI: engine_mesh, engine_asset, engine_model, engine_pointer, engine_zoom, engine_frame ...
render/    C: uploads each mesh once, then draws the list the core returns every frame.
  |
android/   C: NativeActivity, EGL, touch        windows/   C: Win32, WGL, mouse
```

The core never touches the GPU. Each frame, `engine_frame` returns a camera and a list of *mesh, position, colour*.
That keeps the engine testable without a screen and makes a new platform a matter of one small host.

## Use your own model

1. In Blender, give each part a material with a base colour, then export as glTF Binary (`.glb`) with +Y up.
2. Put the file in `models/` and add its name to `asset_name` in [`core/root.blood`](core/root.blood).
3. Add a `thing(...)` line for it in `frame`.

Compressed meshes, outside buffers and shapes other than triangles are refused with a numbered error, never guessed at.

## Tests

GitHub runs the core tests, both builds and the damaged-file check on every pull request. By hand:

```sh
cd core && blood check . && blood lint . && blood test --engine vm .
scripts/windows.sh --shot      # threads, 40,000 damaged model files, two pictures in build/windows
scripts/lifecycle.sh           # on a phone: background and reopen 20 times, watching memory
```

## Roadmap

1. A walking character with a touch stick, and skeletal animation
2. Shadows and textures
3. Sound, text and a simple interface
4. A small playable game made with the engine
5. A scene editor

## FAQ

**Can I sell a closed-source game made with it?** Yes. The MPL-2.0 covers the engine's own files, not your game.

**What must I share?** If you distribute the engine, the source of its files, including your changes to them, under the same licence.

**Is it a port of Unity?** No. It shares no code with Unity or any other engine.

**Why Blood?** To see how far a young language without a garbage collector can carry a real engine on a phone.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Coding agents should read [AGENTS.md](AGENTS.md) first.

## License

[Mozilla Public License 2.0](LICENSE). The licence does not grant rights to the project's name or logo.
