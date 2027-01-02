// SPDX-License-Identifier: MPL-2.0
// Draws one picture of a scene written as text, without a window or a screen, and writes it as a .ppm file.
//   shot <scene file> <models folder> <width> <height> <picture file>
// The picture is drawn twice as large and made smaller, which smooths the edges.
#include "render.h"
#include "window.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

static int write_picture(const char *path, const unsigned char *big, int width, int height) {
    unsigned char *row = malloc((size_t)width * 3);
    FILE *f = row ? fopen(path, "wb") : NULL;
    if (!f) { free(row); return 0; }
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    const size_t line = (size_t)width * 2 * 3;
    for (int y = height - 1; y >= 0; y--) { // OpenGL starts at the bottom
        const unsigned char *a = big + (size_t)y * 2 * line, *b = a + line;
        for (int x = 0; x < width; x++)
            for (int c = 0; c < 3; c++) row[x * 3 + c] = (unsigned char)((a[x * 6 + c] + a[x * 6 + 3 + c] + b[x * 6 + c] + b[x * 6 + 3 + c] + 2) / 4);
        fwrite(row, 3, (size_t)width, f);
    }
    free(row);
    int bad = ferror(f);
    return !fclose(f) && !bad;
}

int main(int count, char **args) {
    if (count != 6) return fail("usage: shot <scene file> <models folder> <width> <height> <picture file>");
    alarm(60); // a graphics driver that hangs must not hold the assistant up
    scene_file = args[1];
    folder = args[2];
    int width = atoi(args[3]), height = atoi(args[4]);
    if (width < 16 || height < 16 || width > LARGEST_SIDE || height > LARGEST_SIDE) return fail("a side of the picture must be from 16 to 2048");
    char error[1024] = "";
    State *scene = calloc(1, engine_state_size());
    if (!scene) return fail("out of memory");
    engine_open(scene, 0, 0);
    if (render_trapped("engine_open", error, sizeof error)) return fail(error);
    if (!open_gl(width * 2, height * 2)) return fail("this computer has no OpenGL 3.3 without a window; on Debian and Ubuntu it is in libegl1 and libgl1-mesa-dri");
    if (!render_open(read_model, NULL, error, sizeof error) || !render_stage(scene, read_model, NULL, error, sizeof error)) return fail(error);
    if (!render_frame(scene, 0, width * 2, height * 2, error, sizeof error)) return fail(error);
    unsigned char *big = malloc((size_t)width * 2 * (size_t)height * 2 * 3);
    if (!big) return fail("out of memory");
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width * 2, height * 2, GL_RGB, GL_UNSIGNED_BYTE, big);
    if (glGetError() != GL_NO_ERROR) return fail("OpenGL reports an error");
    if (!write_picture(args[5], big, width, height)) return fail("cannot write the picture");
    return 0;
}
