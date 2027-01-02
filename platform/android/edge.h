// SPDX-License-Identifier: MPL-2.0
// Tells the game how much of the sides a camera hole takes, from the game's thread.
#pragma once
#include <android/native_activity.h>

// The wider of both sides in pixels, so that a phone turned around looks the same. Zero without a hole or before the window knows.
int edge_pixels(ANativeActivity *activity);
// Before every picture: `side` in screen heights, if it is a game that wants to know.
void edge_scene(void *scene, float side);
