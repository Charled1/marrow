// SPDX-License-Identifier: MPL-2.0
// What the programs for assistants share, on Linux and on Windows: OpenGL without anything on the screen, files, and a limit of
// time.
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <fcntl.h>
#include <io.h>
#include <GL/gl.h>
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <signal.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <stdlib.h>

enum { LARGEST_FILE = 256 << 20 };

#ifdef _WIN32
// Names are UTF-8 everywhere here, because a folder's name may hold any letter.
static inline FILE *open_file(const char *path, const char *how) {
    wchar_t wide[4096], mode[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096) || !MultiByteToWideChar(CP_UTF8, 0, how, -1, mode, 8)) return NULL;
    return _wfopen(wide, mode);
}

// Call it first. Gives the arguments in UTF-8, keeps line breaks as they are, and keeps a crash from waiting for a click.
static inline char **begin(int count, char **args) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _setmode(_fileno(stdout), _O_BINARY);
    int n = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!wide || n != count) return args;
    char **out = calloc((size_t)n + 1, sizeof *out);
    for (int i = 0; out && i < n; i++) {
        int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, NULL, 0, NULL, NULL);
        if (!(out[i] = malloc((size_t)size + 1))) return args;
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, out[i], size, NULL, NULL);
    }
    return out ? out : args;
}

// Calls `then` when the program has not come back to `limit` after so many seconds; zero takes the limit away.
static volatile ULONGLONG due;
static void (*when_due)(void);
static DWORD WINAPI watch(void *unused) {
    (void)unused;
    while (1) {
        const ULONGLONG at = due;
        if (at && GetTickCount64() > at) when_due();
        Sleep(100);
    }
    return 0;
}
static inline void limit(int seconds, void (*then)(void)) {
    if (!when_due) { when_due = then; CloseHandle(CreateThread(NULL, 0, watch, NULL, 0, NULL)); }
    due = seconds ? GetTickCount64() + (ULONGLONG)seconds * 1000 : 0;
}

// A window that is never shown. The same kind of OpenGL as in host.c.
static inline int open_gl(void) {
    HWND window = CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 16, 16, NULL, NULL, NULL, NULL);
    HDC device = window ? GetDC(window) : NULL;
    PIXELFORMATDESCRIPTOR format = {.nSize = sizeof format, .nVersion = 1, .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL, .iPixelType = PFD_TYPE_RGBA, .cColorBits = 32, .cDepthBits = 24};
    if (!device || !SetPixelFormat(device, ChoosePixelFormat(device, &format), &format)) return 0;
    HGLRC gl = wglCreateContext(device);
    // Without a driver Windows itself draws, by the rules of 1996.
    return gl && wglMakeCurrent(device, gl) && atof((const char *)glGetString(GL_VERSION)) > 3.25;
}
#define NO_GL "this computer has no OpenGL 3.3; its graphics driver may be missing, as it is over Remote Desktop on some"
#else
static inline FILE *open_file(const char *path, const char *how) { return fopen(path, how); }
static inline char **begin(int count, char **args) { (void)count; return args; }

// Calls `then` when the program has not come back to `limit` after so many seconds; zero takes the limit away.
static void (*when_due)(void);
static inline void ring(int signal) { (void)signal; when_due(); }
static inline void limit(int seconds, void (*then)(void)) {
    if (!when_due) { when_due = then; signal(SIGALRM, ring); }
    alarm((unsigned)seconds);
}

// Works with a graphics card and with Mesa's software renderer. The picture itself goes to `render_aside`.
static inline int open_gl(void) {
    EGLDisplay display = EGL_NO_DISPLAY;
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform = (PFNEGLGETPLATFORMDISPLAYEXTPROC)(void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (platform) display = platform(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, NULL, NULL)) {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(display, NULL, NULL)) return 0;
    }
    const EGLint want[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    const EGLint version[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    const EGLint sides[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    EGLConfig config;
    EGLint found = 0;
    if (!eglBindAPI(EGL_OPENGL_API) || !eglChooseConfig(display, want, &config, 1, &found) || !found) return 0;
    EGLSurface picture = eglCreatePbufferSurface(display, config, sides);
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
    return picture != EGL_NO_SURFACE && context != EGL_NO_CONTEXT && eglMakeCurrent(display, picture, picture, context);
}
#define NO_GL "this computer has no OpenGL 3.3 without a window; on Debian and Ubuntu it is in libegl1 and libgl1-mesa-dri"
#endif

// A whole file with room for one more byte, which the caller frees.
static inline unsigned char *read_all(const char *path, size_t *size) {
    FILE *f = open_file(path, "rb");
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

// The pixels of a picture that is twice as large, made smaller, which smooths the edges.
static inline int write_picture(const char *path, const unsigned char *big, int width, int height) {
    unsigned char *row = malloc((size_t)width * 3);
    FILE *f = row ? open_file(path, "wb") : NULL;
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
