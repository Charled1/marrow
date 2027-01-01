// SPDX-License-Identifier: MPL-2.0
// Lets the player put what the game keeps into a file of their own, and bring it back. For the game's thread.
#pragma once
#include <android/native_activity.h>
#include <stddef.h>

// `folder` is the game's own and ends with a slash.
void files_open(ANativeActivity *activity, const char *folder);
void files_close(void);
// Once a picture: carries out what the game wants and tells it what came of it. Returns the name of the export
// that was called, for the host to check, or NULL. `*replaced` becomes 1 when the game has taken a file.
const char *files_scene(void *scene, int *replaced);
