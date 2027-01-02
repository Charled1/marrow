// SPDX-License-Identifier: MPL-2.0
// Windows host: owns the window, the mouse and OpenGL. All scene logic lives in the Blood core.
// `host.exe --shot out.bmp [drag_x drag_y zoom walk_x walk_y frames [menu]]` turns the camera,
// walks for `frames` sixtieths of a second, with `menu` opens it, saves the picture
// and `out.wav` beside it, then exits.
// `host.exe --live <folder of a game> ...` reads the game's files from there instead of from `files`, and shows a scene in the
// running game again as soon as it or one of its models changes. It touches no saved game. The other arguments can follow.
// `host.exe --fresh` starts from the beginning and touches no saved game; the scene editor plays this way.
// `host.exe --play steps.txt` plays the game by itself. Each line of the file is one step:
//   keys 1 0 (walk until the next keys) | zoom 0.5 | hour 21 (what the game is told) | later 600 (seconds pass at once)
//   type Ada (answers the game's question for a text) | move 0.5 0.5 | drop 0.5 0.9 | key 90 1 (number, Ctrl) |
//   size 540 960 | tap 0.5 0.9 (parts of the window) | hold 0.5 0.9 | wait 60 (frames) |
//   rest 2000 (milliseconds, for what other programs do) | back | shot out.bmp
#include <windows.h>
#include <windowsx.h>
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mmsystem.h>
#include "save.h"
#include "sound.h"
#ifdef MARROW_EDITOR
#include "edit.h"
#endif

static State *scene;
static int width = 900, height = 600, running = 1, posing, pressed;
static char error[512];
static wchar_t live[MAX_PATH]; // the folder of `--live`, or empty

// A finger number of its own tells the core that this is the mouse.
static void button(uint32_t id, uint32_t phase, LPARAM l) {
    if (height > 0) engine_pointer(scene, id, phase, (float)GET_X_LPARAM(l) / (float)height, (float)GET_Y_LPARAM(l) / (float)height);
}
static void pointer(uint32_t phase, LPARAM l) { button(1000 /* MOUSE in core/hands.blood */, phase, l); }

// What the player types while the game asks for a text. The letters come in the system's own code page.
static wchar_t typed[64];
static int typing;
static void tell(int done) {
    char text[256];
    int length = WideCharToMultiByte(CP_UTF8, 0, typed, -1, text, sizeof text, NULL, NULL);
    engine_text(scene, (const uint8_t *)text, length > 0 ? (size_t)length - 1 : 0, (uint32_t)done);
    if (done) typing = 0;
}
static void ask(void) {
    char wish[256];
    int length = engine_text_wanted(scene, (uint8_t *)wish, sizeof wish - 1);
    if (length < 0) return;
    wish[length] = 0;
    char *line = strchr(wish, '\n');
    if (!MultiByteToWideChar(CP_UTF8, 0, line ? line + 1 : "", -1, typed, 64)) typed[0] = 0;
    typing = 1;
    engine_keys(scene, 0, 0);
}
static void letter(WPARAM w) {
    size_t length = wcslen(typed);
    char byte = (char)w;
    if (w == VK_RETURN) { tell(1); return; }
    if (w == VK_BACK) { if (length) typed[length - 1] = 0; }
    else if (w >= 32 && length < 60) { MultiByteToWideChar(CP_ACP, 0, &byte, 1, typed + length, 1); typed[length + 1] = 0; }
    else return;
    tell(0);
}

static int held(int a, int b) { return (GetKeyState(a) | GetKeyState(b)) & 0x8000 ? 1 : 0; }
static void keys(void) {
    if (typing) return;
    float hurry = held(VK_SHIFT, VK_SHIFT) ? 2.0f : 1.0f; // Shift is for hurrying
    engine_keys(scene, hurry * (float)(held('D', VK_RIGHT) - held('A', VK_LEFT)), hurry * (float)(held('S', VK_DOWN) - held('W', VK_UP)));
}

// The two letters of the player's language.
static uint32_t language(void) {
    char name[16] = "en";
    GetLocaleInfoA(LOCALE_USER_DEFAULT, 0x59 /* LOCALE_SISO639LANGNAME */, name, sizeof name);
    return (uint32_t)(unsigned char)name[0] << 8 | (unsigned char)name[1];
}

// The mouse stays ours, even outside the window, until its last button is up.
static void hold(HWND window, int which) { if (!pressed) SetCapture(window); pressed |= which; }
static void let_go(int which) { pressed &= ~which; if (!pressed) ReleaseCapture(); }

static LRESULT CALLBACK on_message(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_LBUTTONDOWN: hold(window, 1); pointer(0, l); return 0;
    case WM_MOUSEMOVE: pointer(1, l); return 0;
    case WM_LBUTTONUP: pointer(2, l); let_go(1); return 0;
#ifdef MARROW_EDITOR
    case WM_RBUTTONDOWN: hold(window, 2); button(1001, 0, l); return 0;
    case WM_RBUTTONUP: button(1001, 2, l); let_go(2); return 0;
    case WM_MBUTTONDOWN: hold(window, 4); button(1002, 0, l); return 0;
    case WM_MBUTTONUP: button(1002, 2, l); let_go(4); return 0;
#endif
    // Also comes after every click, which is no reason to let go of the keys or to pause.
    case WM_CAPTURECHANGED: if (pressed) engine_release(scene); pressed = 0; return 0;
    case WM_MOUSEWHEEL: engine_zoom(scene, powf(1.12f, (float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA)); return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE && !(l & 1 << 30)) { if (typing) tell(1); else engine_back(scene); }
#ifdef MARROW_EDITOR
        engine_editor_key(scene, (uint32_t)w, held(VK_CONTROL, VK_CONTROL));
        if (held(VK_CONTROL, VK_CONTROL)) { engine_keys(scene, 0, 0); return 0; }
#endif
        /* fall through */
    case WM_KEYUP: keys(); return 0;
    case WM_CHAR: if (typing) letter(w); return 0;
    case WM_KILLFOCUS: if (!posing) engine_release(scene); return 0;
    case WM_SIZE: width = LOWORD(l); height = HIWORD(l); return 0;
    case WM_CLOSE:
#ifdef MARROW_EDITOR
        if (!engine_editor_close(scene)) return 0;
#endif
        running = 0;
        return 0;
    case WM_ENDSESSION: if (w && !posing) save_now(scene, error, sizeof error); return 0;
    }
    return DefWindowProcA(window, message, w, l);
}

// Where a game keeps files of this kind.
static const char *shelf(const char *name) {
    const char *end = strrchr(name, '.');
    return !end ? "" : !strcmp(end, ".glb") || !strcmp(end, ".png") ? "models/" : !strcmp(end, ".wav") ? "sounds/" : !strcmp(end, ".ttf") ? "fonts/" : "";
}

// Models and sounds lie in `files` beside the program.
static unsigned char *read_asset(void *host, const char *name, size_t *size) {
    wchar_t path[MAX_PATH + 80]; // wide, because a folder's name may hold any letter
    (void)host;
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return NULL;
    if (live[0]) swprintf(path, MAX_PATH + 80, L"%ls/%hs%hs", live, shelf(name), name);
    else swprintf(wcsrchr(path, L'\\') + 1, 80, L"files\\%hs", name);
    FILE *f = _wfopen(path, L"rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    rewind(f);
    unsigned char *file = malloc(*size + 1);
    if (file && fread(file, 1, *size, f) != *size) { free(file); file = NULL; }
    fclose(f);
    return file;
}

#ifndef MARROW_EDITOR
// A number that changes with the scenes and models of the live folder.
static uint64_t state_of_files(void) {
    static const wchar_t *kinds[] = {L"/*.stage", L"/models/*.glb"};
    uint64_t sum = 1;
    for (int i = 0; i < 2; i++) {
        wchar_t path[MAX_PATH + 80];
        WIN32_FIND_DATAW found;
        swprintf(path, MAX_PATH + 80, L"%ls%ls", live, kinds[i]);
        HANDLE list = FindFirstFileW(path, &found);
        if (list == INVALID_HANDLE_VALUE) continue;
        do {
            sum = (sum ^ found.ftLastWriteTime.dwLowDateTime) * 1099511628211u;
            sum = (sum ^ found.ftLastWriteTime.dwHighDateTime) * 1099511628211u;
            sum = (sum ^ found.nFileSizeLow) * 1099511628211u;
        } while (FindNextFileW(list, &found));
        FindClose(list);
    }
    return sum;
}

// Shows the scene again when its files have changed, and a mistake in them in the title of the window.
static void look_after(HWND window) {
    static uint64_t shown, last;
    static DWORD then;
    if (!live[0] || GetTickCount() - then < 250) return;
    then = GetTickCount();
    uint64_t now = state_of_files();
    if (!shown) shown = now;
    // Twice the same, so a file that is still being written is left alone.
    int still = now == last;
    last = now;
    if (!still || now == shown) return;
    shown = now;
    char why[4200] = "";
    int ok = render_stage(scene, read_asset, NULL, why, sizeof why);
    fprintf(stderr, "%s\n", ok ? "scene: shown again" : why);
    fflush(stderr);
    SetWindowTextA(window, ok ? "Marrow" : why);
}
#endif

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

// The speaker: four short buffers, refilled by one thread as they run out.
#define BUFFERS 4
#define FRAMES 480
static HWAVEOUT speaker;
static volatile LONG playing;

static DWORD WINAPI play(void *ready) {
    static float samples[BUFFERS][FRAMES * 2];
    WAVEHDR head[BUFFERS] = {0};
    for (int i = 0; i < BUFFERS; i++) {
        head[i].lpData = (char *)samples[i];
        head[i].dwBufferLength = sizeof samples[i];
        waveOutPrepareHeader(speaker, &head[i], sizeof head[i]);
        head[i].dwFlags |= WHDR_DONE;
    }
    while (playing) {
        for (int i = 0; i < BUFFERS; i++) {
            if (!(head[i].dwFlags & WHDR_DONE)) continue;
            sound_fill(samples[i], FRAMES);
            waveOutWrite(speaker, &head[i], sizeof head[i]);
        }
        WaitForSingleObject(ready, 100);
    }
    waveOutReset(speaker);
    for (int i = 0; i < BUFFERS; i++) waveOutUnprepareHeader(speaker, &head[i], sizeof head[i]);
    return 0;
}

static int save_wav(const char *path, const float *samples, int count) {
    int16_t *whole = malloc((size_t)count * 2);
    if (!whole) return 0;
    for (int i = 0; i < count; i++) whole[i] = (int16_t)(samples[i] * 32767);
    uint32_t size = (uint32_t)count * 2;
    struct { uint32_t riff, all, kind[2], length; uint16_t pcm, sides; uint32_t rate, bytes; uint16_t block, bits; uint32_t data, size; }
        head = {0x46464952 /* RIFF */, 36 + size, {0x45564157, 0x20746D66} /* WAVEfmt */, 16, 1, 2, 48000, 48000 * 4, 4, 16, 0x61746164 /* data */, size};
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(&head, sizeof head, 1, f) && fwrite(whole, size, 1, f);
    if (f) fclose(f);
    free(whole);
    return ok;
}

#ifndef MARROW_EDITOR
// Saves live in %LOCALAPPDATA%\\Marrow\\<game>. Wide names, because a user's name may hold any letter.
static void open_save(void) {
    wchar_t path[MAX_PATH + 100];
    char name[64];
    uint32_t length = engine_name((uint8_t *)name, sizeof name - 1);
    if (length >= sizeof name) return;
    name[length] = 0;
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    if (!length || !n || n >= MAX_PATH) return;
    wcscat(path, L"\\Marrow");
    CreateDirectoryW(path, NULL);
    swprintf(path + wcslen(path), 80, L"\\%hs", name);
    CreateDirectoryW(path, NULL);
    if (!SetCurrentDirectoryW(path)) return;
    save_open("");
    int loaded = save_load(scene, error, sizeof error);
    if (error[0]) fprintf(stderr, "%s\n", error);
    if (!loaded) engine_open(scene, 0, language());
    error[0] = 0;
}
#endif

// Does the steps that are due and returns whether to go on. `wait` counts the frames until the next one.
static int follow(FILE *steps, int *wait, HWND window) {
    char line[MAX_PATH + 16], name[MAX_PATH];
    float x, y;
    int a, b;
    if (*wait > 0) { --*wait; return 1; }
    while (fgets(line, sizeof line, steps)) {
        if (sscanf(line, "size %d %d", &a, &b) == 2) {
            RECT r = {0, 0, a, b};
            AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
            SetWindowPos(window, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOSENDCHANGING);
            return 1;
        }
        if (sscanf(line, "tap %f %f", &x, &y) == 2) {
            LPARAM at = MAKELPARAM((int)(x * (float)width), (int)(y * (float)height));
            pointer(0, at);
            pointer(2, at);
        } else if (sscanf(line, "hold %f %f", &x, &y) == 2) {
            pointer(0, MAKELPARAM((int)(x * (float)width), (int)(y * (float)height)));
        } else if (sscanf(line, "move %f %f", &x, &y) == 2) {
            pointer(1, MAKELPARAM((int)(x * (float)width), (int)(y * (float)height)));
        } else if (sscanf(line, "drop %f %f", &x, &y) == 2) {
            pointer(2, MAKELPARAM((int)(x * (float)width), (int)(y * (float)height)));
#ifdef MARROW_EDITOR
        } else if (sscanf(line, "key %d %d", &a, &b) == 2) {
            engine_editor_key(scene, (uint32_t)a, (uint32_t)b);
        } else if (!strncmp(line, "close", 5)) {
            running = !engine_editor_close(scene);
#endif
        } else if (sscanf(line, "wait %d", &a) == 1) {
            *wait = a;
            return 1;
        } else if (sscanf(line, "hour %f", &x) == 1) {
            render_hour = x;
        } else if (sscanf(line, "later %d", &a) == 1) {
            render_later += a;
        } else if (sscanf(line, "keys %f %f", &x, &y) == 2) {
            engine_keys(scene, x, y);
        } else if (sscanf(line, "zoom %f", &x) == 1) {
            engine_zoom(scene, x);
        } else if (!strncmp(line, "type ", 5)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!MultiByteToWideChar(CP_UTF8, 0, line + 5, -1, typed, 64)) typed[0] = 0;
            tell(1);
        } else if (sscanf(line, "rest %d", &a) == 1) {
            Sleep((DWORD)a);
            return 1;
        } else if (!strncmp(line, "back", 4)) {
            engine_back(scene);
        } else if (sscanf(line, "shot %259s", name) == 1) {
            GLenum gl_error = glGetError();
            if (gl_error || !save(name)) { snprintf(error, sizeof error, "no picture %s, gl error 0x%x", name, gl_error); return 0; }
        }
    }
    return 0;
}

int main(int argc, char **argv) {
#ifndef MARROW_EDITOR
    int count = 0;
    wchar_t **wide = argc >= 3 && !strcmp(argv[1], "--live") ? CommandLineToArgvW(GetCommandLineW(), &count) : NULL;
    if (wide && count >= 3 && wcslen(wide[2]) < MAX_PATH) {
        wcscpy(live, wide[2]);
        argv += 2;
        argc -= 2;
    }
#endif
    const char *shot = argc >= 3 && !strcmp(argv[1], "--shot") ? argv[2] : NULL;
#ifdef MARROW_EDITOR
    // editor.exe <level to read> <level to write> [steps]
    if (argc < 3) { fprintf(stderr, "use scripts/edit.sh\n"); return 1; }
    FILE *steps = argc == 4 ? fopen(argv[3], "r") : NULL;
    const char *title = "Marrow - scene editor";
    shot = NULL;
    width = 1440;
    height = 860;
#else
    FILE *steps = argc == 3 && !strcmp(argv[1], "--play") ? fopen(argv[2], "r") : NULL;
    const char *title = "Marrow";
#endif
    int wait = 1;
    WNDCLASSA kind = {.style = CS_OWNDC, .lpfnWndProc = on_message, .hInstance = GetModuleHandleA(NULL),
                      .hCursor = LoadCursor(NULL, IDC_ARROW), .lpszClassName = "Marrow"};
    RegisterClassA(&kind);
    HWND window = CreateWindowA("Marrow", title, WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                                width, height, NULL, NULL, kind.hInstance, NULL);
    HDC device = GetDC(window);
    PIXELFORMATDESCRIPTOR format = {.nSize = sizeof format, .nVersion = 1, .iPixelType = PFD_TYPE_RGBA, .cColorBits = 32, .cDepthBits = 24,
                                    .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER};
    SetPixelFormat(device, ChoosePixelFormat(device, &format), &format);
    HGLRC gl = wglCreateContext(device);
    if (!gl || !wglMakeCurrent(device, gl)) { fprintf(stderr, "no OpenGL context\n"); return 1; }
    BOOL(WINAPI *interval)(int) = (void *)wglGetProcAddress("wglSwapIntervalEXT");
    if (interval) interval(1);

    posing = shot || steps;
    scene = calloc(1, (size_t)engine_state_size());
    if (!scene) return 1;
    engine_open(scene, 0, language());
#ifdef MARROW_EDITOR
    if (!edit_open(scene, argv[1], argv[2], error, sizeof error)) { fprintf(stderr, "%s\n", error); return 1; }
#else
    if (!posing && !live[0] && !(argc == 2 && !strcmp(argv[1], "--fresh"))) open_save();
#endif
    if (shot && argc >= 9) {
        engine_pointer(scene, 0, 0, 5, 0);
        engine_pointer(scene, 0, 1, 5 + (float)atof(argv[3]), (float)atof(argv[4]));
        engine_pointer(scene, 0, 2, 5 + (float)atof(argv[3]), (float)atof(argv[4]));
        engine_zoom(scene, (float)atof(argv[5]));
        engine_keys(scene, (float)atof(argv[6]), (float)atof(argv[7]));
    }
    if (shot && argc == 10) engine_back(scene);
    int frames = shot && argc >= 9 ? atoi(argv[8]) : 60, result = 0, silent = 0;
    if (render_trapped("start", error, sizeof error) || !render_open(read_asset, scene, error, sizeof error)) running = 0, result = 1;
#ifndef MARROW_EDITOR
    static char why[4200];
    if (running && !render_stage(scene, read_asset, NULL, why, sizeof why)) {
        // While someone works on the scene, a mistake is no reason to close the game.
        if (live[0]) { fprintf(stderr, "%s\n", why); SetWindowTextA(window, why); }
        else { running = 0; result = 1; snprintf(error, sizeof error, "%.*s", (int)sizeof error - 1, why); }
    }
#endif
    if (running && !sound_open(read_asset, NULL, 48000, error, sizeof error)) running = 0, result = 1;
    HANDLE ready = CreateEventA(NULL, FALSE, FALSE, NULL), player = NULL;
    WAVEFORMATEX wave = {3 /* WAVE_FORMAT_IEEE_FLOAT */, 2, 48000, 48000 * 8, 8, 32, 0};
    // The game goes on without sound when there is no speaker.
    if (running && !posing && waveOutOpen(&speaker, WAVE_MAPPER, &wave, (DWORD_PTR)ready, 0, CALLBACK_EVENT) == MMSYSERR_NOERROR) {
        playing = 1;
        player = CreateThread(NULL, 0, play, ready, 0, NULL);
    }
    float *heard = shot ? calloc((size_t)frames * 1600, sizeof *heard) : NULL;
    LARGE_INTEGER rate, last, time;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&last);
    for (int frame = 1; running; frame++) {
        MSG m;
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (!posing || m.message < WM_KEYFIRST || m.message > WM_MOUSELAST) { TranslateMessage(&m); DispatchMessageA(&m); } // a picture ignores the user
        }
        if (width < 1 || height < 1) { Sleep(20); continue; } // minimised
        QueryPerformanceCounter(&time);
        float dt = posing ? 1.0f / 60.0f : (float)(time.QuadPart - last.QuadPart) / (float)rate.QuadPart;
        last = time;
        ask();
#ifndef MARROW_EDITOR
        look_after(window);
#endif
        if (!render_frame(scene, dt, width, height, error, sizeof error) || !sound_frame(scene, error, sizeof error)) { result = 1; break; }
        if (sound_trap() && !silent) {
            silent = 1;
            fprintf(stderr, "trap %d in the sound\n", sound_trap());
            if (posing) { result = 1; break; } // a player goes on without sound, as on a phone
        }
        if (!posing && !save_frame(scene, error, sizeof error)) { fprintf(stderr, "%s\n", error); error[0] = 0; }
#ifdef MARROW_EDITOR
        edit_frame(scene);
        if (engine_editor_closed(scene)) running = 0;
        if (render_trapped("the editor", error, sizeof error)) { result = 1; break; }
#endif
        if (steps && !follow(steps, &wait, window)) running = 0, result = error[0] != 0;
        if (heard) sound_fill(heard + (frame - 1) * 1600, 800);
        if (shot && frame == frames) {
            GLenum gl_error = glGetError();
            printf("%s, gl error 0x%x\n", glGetString(GL_RENDERER), gl_error);
            char wav[MAX_PATH];
            snprintf(wav, sizeof wav, "%.*s.wav", (int)strcspn(shot, "."), shot);
            result = gl_error || !save(shot) || (heard && !save_wav(wav, heard, frames * 1600));
            running = 0;
        }
        SwapBuffers(device);
    }
#ifdef MARROW_EDITOR
    edit_end();
#endif
    playing = 0;
    if (!posing && !error[0]) save_now(scene, error, sizeof error);
    if (player) { WaitForSingleObject(player, 2000); waveOutClose(speaker); }
    free(heard);
    if (error[0]) fprintf(stderr, "failed: %s\n", error);
    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(gl);
    DestroyWindow(window);
    return result;
}
