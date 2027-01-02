// SPDX-License-Identifier: MPL-2.0
// Lets the player feel the phone, from the game's thread.
#pragma once
#include <android/native_activity.h>

void feel_open(ANativeActivity *activity);
void feel_close(void);
// After every picture: asks the game what should be felt, if it is a game that knows.
void feel_scene(void *scene);
