// SPDX-License-Identifier: MPL-2.0
// Draws one picture of a scene written as text, without a window or a screen, and writes it as a .ppm file.
//   shot <scene file> <models folder> <width> <height> <picture file>
// The picture is drawn twice as large and made smaller, which smooths the edges.
#include "render.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { LARGEST_SIDE = 2048, LARGEST_FILE = 256 << 20 };

static const char *folder;

static unsigned char *read_all(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    unsigned char *bytes = NULL;
    long n = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (n >= 0 && n <= LARGEST_FILE && (bytes = malloc((size_t)n + 1))) {
        rewind(f);
        *size = fread(bytes, 1, (size_t)n, f);
        if (*size != (size_t)n) { free(bytes); bytes = NULL; }
    }
    fclose(f);
    return bytes;
}

static unsigned char *read_model(void *scene, const char *name, size_t *size) {
    (void)scene;
    char path[4096];
    if (snprintf(path, sizeof path, "%s/%s", folder, name) >= (int)sizeof path) return NULL;
    return read_all(path, size);
}

static int fail(const char *why) { fprintf(stderr, "%s\n", why); return 1; }

// A picture in memory instead of a window. Works with a graphics card and with Mesa's software renderer.
static int open_gl(int width, int height) {
    EGLDisplay display = EGL_NO_DISPLAY;
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform = (PFNEGLGETPLATFORMDISPLAYEXTPROC)(void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (platform) display = platform(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, NULL, NULL)) {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, NULL, NULL)) return 0;
    }
    const EGLint want[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    const EGLint version[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    const EGLint sides[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
    EGLConfig config;
    EGLint found = 0;
    if (!eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(display, want, &config, 1, &found) || !found) return 0;
    EGLSurface picture = eglCreatePbufferSurface(display, config, sides);
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
    return picture != EGL_NO_SURFACE && context != EGL_NO_CONTEXT && eglMakeCurrent(display, picture, picture, context);
}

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
    folder = args[2];
    int width = atoi(args[3]), height = atoi(args[4]);
    if (width < 16 || height < 16 || width > LARGEST_SIDE || height > LARGEST_SIDE) return fail("a side of the picture must be from 16 to 2048");
    size_t size = 0;
    unsigned char *text = read_all(args[1], &size);
    if (!text) return fail("cannot read the scene");
    char error[1024] = "";
    State *scene = calloc(1, engine_state_size());
    if (!scene) return fail("out of memory");
    uint32_t line = engine_stage_open(scene, text, size);
    if (render_trapped("engine_stage_open", error, sizeof error)) return fail(error);
    if (line) { fprintf(stderr, "line %u of the scene has a mistake\n", (unsigned)line); return 1; }
    if (!open_gl(width * 2, height * 2)) return fail("this computer has no OpenGL 3.3 without a window; on Debian and Ubuntu it is in libegl1 and libgl1-mesa-dri");
    if (!render_open(read_model, scene, error, sizeof error)) return fail(error);
    if (!render_frame(scene, 0, width * 2, height * 2, error, sizeof error)) return fail(error);
    unsigned char *big = malloc((size_t)width * 2 * (size_t)height * 2 * 3);
    if (!big) return fail("out of memory");
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width * 2, height * 2, GL_RGB, GL_UNSIGNED_BYTE, big);
    if (glGetError() != GL_NO_ERROR) return fail("OpenGL reports an error");
    if (!write_picture(args[5], big, width, height)) return fail("cannot write the picture");
    return 0;
}
