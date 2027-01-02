// SPDX-License-Identifier: MPL-2.0
// The phone's keyboard, for the game's thread.
#pragma once
#include <android/native_activity.h>
#include <stddef.h>

void typing_open(ANativeActivity *activity);
void typing_close(void);
// `wish` is the question, a line break and what stands there now, as `engine_text_wanted` writes it.
void typing_ask(const char *wish);
// Returns 1 and what has been typed when it has changed or the keyboard has closed.
int typing_news(char *out, size_t size, int *done);
