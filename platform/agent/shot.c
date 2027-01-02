// SPDX-License-Identifier: MPL-2.0
// Draws one picture of a scene written as text, without a window or a screen, and writes it as a .ppm file.
//   shot <scene file> <models folder> <width> <height> <picture file>
#include "render.h"
#include "window.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LARGEST_SIDE = 2048 };

static const char *folder, *scene_file;

static unsigned char *read_model(void *host, const char *name, size_t *size) {
    (void)host;
    if (!strcmp(name, "scene.stage")) return read_all(scene_file, size);
    char path[4096];
    if (snprintf(path, sizeof path, "%s/%s", folder, name) >= (int)sizeof path) return NULL;
    return read_all(path, size);
}

static int fail(const char *why) { fprintf(stderr, "%s\n", why); return 1; }

static void too_long(void) { fprintf(stderr, "the graphics driver did not answer\n"); _exit(1); }

int main(int count, char **args) {
    args = begin(count, args);
    if (count != 6) return fail("usage: shot <scene file> <models folder> <width> <height> <picture file>");
    limit(60, too_long); // a graphics driver that hangs must not hold the assistant up
    scene_file = args[1];
    folder = args[2];
    int width = atoi(args[3]), height = atoi(args[4]);
    if (width < 16 || height < 16 || width > LARGEST_SIDE || height > LARGEST_SIDE) return fail("a side of the picture must be from 16 to 2048");
    char error[1024] = "";
    State *scene = calloc(1, engine_state_size());
    if (!scene) return fail("out of memory");
    engine_open(scene, 0, 0);
    if (render_trapped("engine_open", error, sizeof error)) return fail(error);
    if (!open_gl()) return fail(NO_GL);
    if (!render_open(read_model, NULL, error, sizeof error) || !render_stage(scene, read_model, NULL, error, sizeof error)) return fail(error);
    if (!render_aside(width * 2, height * 2)) return fail("this graphics driver cannot draw a picture of this size");
    if (!render_frame(scene, 0, width * 2, height * 2, error, sizeof error)) return fail(error);
    if (!take_picture(args[5], width, height)) return fail("cannot draw or write the picture");
    return 0;
}
