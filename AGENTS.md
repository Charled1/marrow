# Notes for coding agents

- Blood 0.0.24 changes often: trust `blood guide` and the compiler over memory.
- `core/` is the engine, a library with no capabilities and no C. `examples/` are games. `platform/` is all the C: `render/`, `sound/` and `save/` are shared, `android/` and `windows/` are hosts.
- `tools/convert` is the MCP server that brings levels, models, sounds and fonts from other engines over. If you help someone move a game, read `docs/CONVERT.md` first.
- `tools/editor` is the scene editor, opened with `scripts/edit.sh <game>`. It keeps `FILES`, `THINGS`, `MARKS`, `SOLIDS` and `MODELS` in `level.blood` in the form `core/level.blood` writes; change that form in both places. Its `exports.blood` carries the game interface too.
- A new `need` check gets its own number, and words for people in `core/why.blood`.
- Blood only exports functions from the game's own package, so every example carries the same `exports.blood`. Change all copies together; CI compares them.
- Game rules run in fixed steps (`engine.clock`). Never move things by the raw frame time.
- `engine_mix` runs on the audio thread: no allocation, no shared state.
- `blood pkg fetch` once after cloning; the MCP server uses packages that come with Blood. The engine and the games use none.
- Run one `blood` command at a time in this folder; two at once can fail with "query engine is unavailable".
- After changing an exported struct, both hosts must be rebuilt. The C header is generated into `build/`.
- Field names that are C or Unix macros, such as `sun`, get renamed in the header. Avoid them.
- A Blood trap at the C border returns zero. Call `render_trapped` after every call into the core.
- Blood closures that capture cannot be stored in a variable; write a small `fn`.
- `platform/windows/crt/crt.c` replaces the Visual C++ runtime. The thread-local start marker must stay in plain `.tls`.
- Never report a platform as working without running it. The commands are in the README under "Tests".
- Text on screen needs every language the example has, and a font that holds its letters. Look at a wide and a tall screen.
- A save field's number keeps its meaning for ever. Read every field with limits and a value for when it is missing.
