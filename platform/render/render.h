// SPDX-License-Identifier: MPL-2.0
// Draws the core's meshes. Shared by every host: OpenGL ES 3.0 on Android, OpenGL 3.3 on desktop.
#pragma once
#include "engine.h"

// The scene's memory, `engine_state_size()` bytes. Only the core knows what is inside. It must hold zeros before `engine_open`:
// the core refuses a yes or no that is neither.
typedef void State;
typedef engine_draw_Vertex Vertex;
typedef engine_draw_Draw Draw;
typedef engine_draw_View View;

// Reads a whole model file into memory the renderer frees. Returns NULL when it is missing.
typedef unsigned char *(*ReadAsset)(void *host, const char *name, size_t *size);

// Both need a current OpenGL context. Return 0 after writing the reason to `error`.
int render_open(ReadAsset read, void *host, char *error, int size);
// Draws into memory from now on, where nothing can lie in front of it, instead of into the window. Call it after `render_open`; the
// picture is read with `glReadPixels`. Returns 0 when the computer refuses the size.
int render_aside(int width, int height);
// Reads the game's scene, if it has one, with the models it names, and hands it to the game. Call it after `render_open`,
// and again when the files have changed: a scene with a mistake then changes nothing. The reason can take a few lines.
int render_stage(State *scene, ReadAsset read, void *host, char *error, int size);
// The hour a game is told instead of the real one, for pictures. Negative for the real one.
extern float render_hour;
extern long render_later; // seconds the clock runs ahead, for a game that plays by itself
extern long long render_time; // stops that clock at a moment, in seconds since 1970, so that a game can be repeated. Zero for a clock that runs
extern unsigned render_pace; // the most pictures a second the scene asked for, zero for no limit
// Advances the scene by `dt` seconds and draws it. The host swaps buffers.
int render_frame(State *scene, float dt, int width, int height, char *error, int size);
// The two halves of it: running the rules, which needs no picture, and drawing what they wrote last.
int render_step(State *scene, float dt, float aspect, char *error, int size);
void render_draw(int width, int height);
// What the last step wrote, until the next one.
typedef struct { const Draw *draws; uint32_t count; const engine_ui_Quad *quads; uint32_t quad_count; const engine_font_Glyph *glyphs; size_t glyph_count; const View *view; } Seen;
Seen render_seen(void);
// The file of a mesh, or the name of a built-in one. Returns 0 when there is none.
int render_name(uint32_t mesh, char *name, int size);
// Reports a trap in the core since the last call into it.
int render_trapped(const char *where, char *error, int size);
