// SPDX-License-Identifier: MPL-2.0
// What the programs for Linux share: OpenGL without a window, and reading files.
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>

enum { LARGEST_FILE = 256 << 20 };

// A whole file with room for one more byte, which the caller frees.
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

// The pixels of a picture that is twice as large, made smaller, which smooths the edges.
static inline int write_picture(const char *path, const unsigned char *big, int width, int height) {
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

// Writes what was drawn last, `width * 2` by `height * 2`, as a .ppm file half as large.
static inline int take_picture(const char *path, int width, int height) {
    unsigned char *big = malloc((size_t)width * 2 * (size_t)height * 2 * 3);
    if (!big) return 0;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width * 2, height * 2, GL_RGB, GL_UNSIGNED_BYTE, big);
    const int ok = glGetError() == GL_NO_ERROR && write_picture(path, big, width, height);
    free(big);
    return ok;
}
