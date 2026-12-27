// SPDX-License-Identifier: MPL-2.0
// The files of the scene editor: the level it opens and the models beside it. Only the editor's host has this.
#pragma once
#include "render.h"

// Reads the level at `from`; a save goes to `to`. Returns 0 after writing the reason to `error`.
int edit_open(State *scene, const char *from, const char *to, char *error, int size);
// Writes the level, and builds, starts or stops the game, when the editor asks for it. Call it after every frame.
void edit_frame(State *scene);
// Closes the game that was started, if it still runs.
void edit_end(void);
