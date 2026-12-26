# Notes for coding agents

- Blood 0.0.24 changes often: trust `blood guide` and the compiler over memory.
- `core/` is the engine; its exported functions are the C ABI. `render/` is shared; `android/` and `windows/` are hosts.
- After changing an exported struct, both hosts must be rebuilt. The C header is generated into `build/`.
- Field names that are C or Unix macros, such as `sun`, get renamed in the header. Avoid them.
- A Blood trap at the C border returns zero. Call `render_trapped` after every call into the core.
- Blood closures that capture cannot be stored in a variable; write a small `fn`.
- `windows/crt/crt.c` replaces the Visual C++ runtime. The thread-local start marker must stay in plain `.tls`.
- Never report a platform as working without running it. The commands are in the README under "Tests".
