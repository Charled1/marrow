// SPDX-License-Identifier: MPL-2.0
// Opens a game without a window, changes its scene while it runs, and looks whether the picture follows. For
// scripts/stage-check.sh.
//   live <folder of a game> <first scene> <second scene> [picture file]
#include "render.h"
#include "window.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 320, HEIGHT = 200 };

static const char *folder;
static const char *text; // what the scene's file holds now

static unsigned char *read_asset(void *host, const char *name, size_t *size) {
    (void)host;
    const char *end = strrchr(name, '.');
    if (end && !strcmp(end, ".stage")) {
        *size = strlen(text);
        unsigned char *copy = malloc(*size + 1);
        return copy ? memcpy(copy, text, *size) : NULL;
    }
    char path[4096];
    snprintf(path, sizeof path, "%s/models/%s", folder, name);
    return read_all(path, size);
}

static uint64_t look(State *scene, const char *file) {
    static unsigned char pixels[WIDTH * HEIGHT * 3];
    char error[1024] = "";
    if (!render_frame(scene, 0, WIDTH, HEIGHT, error, sizeof error)) { fprintf(stderr, "%s\n", error); exit(1); }
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, WIDTH, HEIGHT, GL_RGB, GL_UNSIGNED_BYTE, pixels);
    if (glGetError() != GL_NO_ERROR) { fprintf(stderr, "OpenGL reports an error\n"); exit(1); }
    FILE *f = file ? open_file(file, "wb") : NULL;
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
        for (int y = HEIGHT - 1; y >= 0; y--) fwrite(pixels + y * WIDTH * 3, 3, WIDTH, f);
        fclose(f);
    }
    uint64_t sum = 1;
    for (size_t i = 0; i < sizeof pixels; i++) sum = (sum ^ pixels[i]) * 1099511628211u;
    return sum;
}

static int fail(const char *why) { fprintf(stderr, "live: %s\n", why); return 1; }

int main(int count, char **args) {
    args = begin(count, args);
    if (count < 4) return fail("usage: live <folder of a game> <first scene> <second scene> [picture file]");
    folder = args[1];
    size_t size = 0;
    char *scenes[2];
    for (int i = 0; i < 2; i++) {
        if (!(scenes[i] = (char *)read_all(args[2 + i], &size))) return fail("cannot read a scene");
        scenes[i][size] = 0;
    }
    char error[4200] = "";
    State *scene = calloc(1, engine_state_size());
    if (!scene || !open_gl()) return fail(NO_GL);
    engine_open(scene, 0, 0);
    text = scenes[0];
    if (!render_open(read_asset, NULL, error, sizeof error) || !render_stage(scene, read_asset, NULL, error, sizeof error)) return fail(error);
    if (!render_aside(WIDTH, HEIGHT)) return fail("cannot draw into memory");
    uint64_t first = look(scene, NULL);
    text = scenes[1];
    if (!render_stage(scene, read_asset, NULL, error, sizeof error)) return fail(error);
    uint64_t second = look(scene, count > 4 ? args[4] : NULL);
    if (first == second) return fail("the picture does not follow the scene");
    // A mistake or a missing model leaves the old scene whole, and says why.
    const char *bad[] = {"bx 1 1 1", "put nothing_like_this at 0 0", "box 1 1 1\n\nputt house"};
    for (int i = 0; i < 3; i++) {
        text = bad[i];
        error[0] = 0;
        if (render_stage(scene, read_asset, NULL, error, sizeof error) || !error[0]) return fail("a mistake was not told");
        if (look(scene, NULL) != second) return fail("a mistake changed the picture");
    }
    // Back and forth many times: no mesh, picture or clip may be lost or mixed up.
    for (int i = 0; i < 300; i++) {
        text = scenes[i % 2];
        if (!render_stage(scene, read_asset, NULL, error, sizeof error)) return fail(error);
        if (look(scene, NULL) != (i % 2 ? second : first)) return fail("a scene came back different");
    }
    printf("live: passed\n");
    return 0;
}
