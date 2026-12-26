// SPDX-License-Identifier: MPL-2.0
// Windows host: owns the window, the mouse and OpenGL. All scene logic lives in the Blood core.
// `host.exe --shot out.bmp [drag_x drag_y zoom walk_x walk_y frames]` turns the camera,
// walks for `frames` sixtieths of a second, saves the picture and exits.
#include <windows.h>
#include <windowsx.h>
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"

static State scene;
static int width = 900, height = 600, running = 1, posing;
static char error[512];

// The core keeps the left half for a thumb. The mouse only turns the camera, so it is moved one
// window to the right.
static void pointer(uint32_t phase, LPARAM l) {
    if (height > 0) engine_pointer(&scene, 0, phase, (float)(GET_X_LPARAM(l) + width) / (float)height, (float)GET_Y_LPARAM(l) / (float)height);
}

static int held(int a, int b) { return (GetKeyState(a) | GetKeyState(b)) & 0x8000 ? 1 : 0; }
static void keys(void) {
    engine_keys(&scene, (float)(held('D', VK_RIGHT) - held('A', VK_LEFT)), (float)(held('S', VK_DOWN) - held('W', VK_UP)));
}

static LRESULT CALLBACK on_message(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_LBUTTONDOWN: SetCapture(window); pointer(0, l); return 0;
    case WM_MOUSEMOVE: pointer(1, l); return 0;
    case WM_LBUTTONUP: pointer(2, l); ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: engine_release(&scene); return 0;
    case WM_MOUSEWHEEL: engine_zoom(&scene, powf(1.12f, (float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA)); return 0;
    case WM_KEYDOWN:
    case WM_KEYUP: keys(); return 0;
    case WM_KILLFOCUS: if (!posing) engine_release(&scene); return 0;
    case WM_SIZE: width = LOWORD(l); height = HIWORD(l); return 0;
    case WM_CLOSE: running = 0; return 0;
    }
    return DefWindowProcA(window, message, w, l);
}

// Models lie in `models` beside the program.
static unsigned char *read_asset(void *host, const char *name, size_t *size) {
    char path[MAX_PATH + 80];
    (void)host;
    DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return NULL;
    snprintf(strrchr(path, '\\') + 1, 80, "models\\%s", name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    rewind(f);
    unsigned char *file = malloc(*size + 1);
    if (file && fread(file, 1, *size, f) != *size) { free(file); file = NULL; }
    fclose(f);
    return file;
}

static int save(const char *path) {
    int row = (width * 3 + 3) & ~3, size = row * height;
    unsigned char *pixels = malloc(size);
    if (!pixels) return 0;
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, width, height, 0x80E0 /* GL_BGR */, GL_UNSIGNED_BYTE, pixels);
    BITMAPFILEHEADER file = {0x4D42, sizeof file + sizeof(BITMAPINFOHEADER) + size, 0, 0, sizeof file + sizeof(BITMAPINFOHEADER)};
    BITMAPINFOHEADER info = {sizeof info, width, height, 1, 24, BI_RGB, size, 0, 0, 0, 0};
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(&file, sizeof file, 1, f) && fwrite(&info, sizeof info, 1, f) && fwrite(pixels, size, 1, f);
    if (f) fclose(f);
    free(pixels);
    return ok;
}

int main(int argc, char **argv) {
    const char *shot = argc >= 3 && !strcmp(argv[1], "--shot") ? argv[2] : NULL;
    WNDCLASSA kind = {.style = CS_OWNDC, .lpfnWndProc = on_message, .hInstance = GetModuleHandleA(NULL),
                      .hCursor = LoadCursor(NULL, IDC_ARROW), .lpszClassName = "BloodEngine"};
    RegisterClassA(&kind);
    HWND window = CreateWindowA("BloodEngine", "Blood Engine", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                                width, height, NULL, NULL, kind.hInstance, NULL);
    HDC device = GetDC(window);
    PIXELFORMATDESCRIPTOR format = {.nSize = sizeof format, .nVersion = 1, .iPixelType = PFD_TYPE_RGBA, .cColorBits = 32, .cDepthBits = 24,
                                    .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER};
    SetPixelFormat(device, ChoosePixelFormat(device, &format), &format);
    HGLRC gl = wglCreateContext(device);
    if (!gl || !wglMakeCurrent(device, gl)) { fprintf(stderr, "no OpenGL context\n"); return 1; }
    BOOL(WINAPI *interval)(int) = (void *)wglGetProcAddress("wglSwapIntervalEXT");
    if (interval) interval(1);

    posing = shot != NULL;
    engine_open(&scene, 0);
    if (shot && argc == 9) {
        engine_pointer(&scene, 0, 0, 5, 0);
        engine_pointer(&scene, 0, 1, 5 + (float)atof(argv[3]), (float)atof(argv[4]));
        engine_pointer(&scene, 0, 2, 5 + (float)atof(argv[3]), (float)atof(argv[4]));
        engine_zoom(&scene, (float)atof(argv[5]));
        engine_keys(&scene, (float)atof(argv[6]), (float)atof(argv[7]));
    }
    int frames = shot && argc == 9 ? atoi(argv[8]) : 60, result = 0;
    if (render_trapped("start", error, sizeof error) || !render_open(read_asset, NULL, error, sizeof error)) running = 0, result = 1;
    LARGE_INTEGER rate, last, time;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&last);
    for (int frame = 1; running; frame++) {
        MSG m;
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (!shot || m.message < WM_KEYFIRST || m.message > WM_MOUSELAST) DispatchMessageA(&m); // a picture ignores the user
        }
        if (width < 1 || height < 1) { Sleep(20); continue; } // minimised
        QueryPerformanceCounter(&time);
        float dt = shot ? 1.0f / 60.0f : (float)(time.QuadPart - last.QuadPart) / (float)rate.QuadPart;
        last = time;
        if (!render_frame(&scene, dt, width, height, error, sizeof error)) { result = 1; break; }
        if (shot && frame == frames) {
            GLenum gl_error = glGetError();
            printf("%s, gl error 0x%x\n", glGetString(GL_RENDERER), gl_error);
            result = gl_error || !save(shot);
            running = 0;
        }
        SwapBuffers(device);
    }
    if (error[0]) fprintf(stderr, "failed: %s\n", error);
    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(gl);
    DestroyWindow(window);
    return result;
}
