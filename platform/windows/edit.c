// SPDX-License-Identifier: MPL-2.0
#include "edit.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST (4 << 20)

static char target[MAX_PATH], beside[MAX_PATH + 8];
static uint8_t *source; // what the file held when it was last read or written
static size_t source_size;

// Reads a whole file. A missing one gives NULL and a size of zero. Line ends become plain ones.
static uint8_t *read_level(const char *path, size_t *size) {
    *size = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *bytes = malloc(MOST + 1);
    size_t n = bytes ? fread(bytes, 1, MOST + 1, f) : 0;
    fclose(f);
    if (!bytes || n > MOST) { free(bytes); return NULL; }
    for (size_t i = 0; i < n; i++)
        if (bytes[i] != '\r' || i + 1 == n || bytes[i + 1] != '\n') bytes[(*size)++] = bytes[i];
    return bytes;
}

int edit_open(State *scene, const char *from, const char *to, char *error, int size) {
    if (strlen(to) >= sizeof target) { snprintf(error, size, "the path is too long"); return 0; }
    strcpy(target, to);
    snprintf(beside, sizeof beside, "%s.new", to);
    source = read_level(from, &source_size);
    if (!source) { snprintf(error, size, "cannot read %s", from); return 0; }
    uint32_t line = engine_editor_level(scene, source, source_size);
    if (render_trapped("engine_editor_level", error, size)) return 0;
    if (line == 1000001) snprintf(error, size, "%s has no lists FILES and THINGS as the converter writes them", from);
    else if (line == 1000002) snprintf(error, size, "%s holds more than 1,000 things", from);
    else if (line) snprintf(error, size, "%s, line %u: the editor would lose something here, so it does not open the file", from, line);
    if (line) return 0;

    wchar_t path[MAX_PATH + 16]; // wide, because a folder's name may hold any letter
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return 1;
    wcscpy(wcsrchr(path, L'\\') + 1, L"files\\*.glb");
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW(path, &found);
    if (search == INVALID_HANDLE_VALUE) return 1;
    do {
        char name[MAX_PATH * 3 + 1];
        int letters = WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof name, NULL, NULL);
        // A name with other letters than a to z stays off the shelf: a phone could not open it.
        if (letters > 1 && (size_t)letters - 1 == wcslen(found.cFileName)) engine_editor_file(scene, (const uint8_t *)name, (uint64_t)letters - 1);
    } while (FindNextFileW(search, &found));
    FindClose(search);
    return !render_trapped("engine_editor_file", error, size);
}

// 0: written, 1: someone else changed the file since, 2: failed. The old file stays until the new one is whole.
static uint32_t write_level(State *scene) {
    size_t size;
    uint8_t *now = read_level(target, &size);
    int same = !now || (size == source_size && !memcmp(now, source, size));
    free(now);
    if (!same) return 1;
    uint8_t *out = malloc(MOST);
    if (!out) return 2;
    uint32_t length = engine_editor_write(scene, source, source_size, out, MOST);
    FILE *f = length && !blood_last_trap_code() ? fopen(beside, "wb") : NULL;
    int ok = f && fwrite(out, 1, length, f) == length;
    if (f) ok = !fclose(f) && ok;
    if (!ok || !MoveFileExA(beside, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { free(out); return 2; }
    free(source);
    source = out;
    source_size = length;
    return 0;
}

// The game being edited: first its build, by the command in MARROW_PLAY, then the game itself.
enum { IDLE, BUILDING, RUNNING };
static int stage;
static HANDLE child;
static DWORD child_id;
#define LOG "build\\play\\log.txt"

// Starts a program whose words go to the log.
static int start(const char *command) {
    char line[2048];
    if (snprintf(line, sizeof line, "%s", command) >= (int)sizeof line) return 0;
    SECURITY_ATTRIBUTES shared = {sizeof shared, NULL, TRUE};
    CreateDirectoryA("build\\play", NULL);
    HANDLE log = CreateFileA(LOG, GENERIC_WRITE, FILE_SHARE_READ, &shared, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (log == INVALID_HANDLE_VALUE) return 0;
    STARTUPINFOA how = {.cb = sizeof how, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = log, .hStdError = log};
    PROCESS_INFORMATION made;
    int ok = CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &how, &made);
    CloseHandle(log);
    if (!ok) return 0;
    CloseHandle(made.hThread);
    child = made.hProcess;
    child_id = made.dwProcessId;
    return 1;
}

static void set_stage(State *scene, int now, const char *trouble) {
    stage = now;
    engine_editor_stage(scene, (uint32_t)now, (const uint8_t *)trouble, strlen(trouble));
}

// The first line of the log that names an error, or else its last one, after the file and line it points to.
// The whole log goes to the terminal.
static const char *reason(void) {
    static char best[1024];
    char line[512], place[512] = "", why[512] = "see " LOG;
    int found = 0;
    FILE *f = fopen(LOG, "r");
    if (!f) return "see " LOG;
    while (fgets(line, sizeof line, f)) {
        fputs(line, stderr);
        line[strcspn(line, "\r\n")] = 0;
        const char *arrow = strstr(line, "--> ");
        if (arrow) {
            const char *name = strrchr(arrow, '/');
            if (!place[0]) snprintf(place, sizeof place, "%s: ", name ? name + 1 : arrow + 4);
            continue;
        }
        if (!line[0] || found) continue;
        const char *message = strstr(line, "error: ");
        strcpy(why, message ? message + 7 : line);
        found = strstr(line, "error") || strstr(line, "missing") || strstr(line, "failed") || strstr(line, "trap");
    }
    fclose(f);
    snprintf(best, sizeof best, "%s%s", place, why);
    return best;
}

static BOOL CALLBACK close_window(HWND window, LPARAM l) {
    DWORD owner;
    (void)l;
    GetWindowThreadProcessId(window, &owner);
    if (owner == child_id) PostMessageA(window, WM_CLOSE, 0, 0);
    return TRUE;
}

void edit_end(void) { if (stage == RUNNING) EnumWindows(close_window, 0); }

static void play_frame(State *scene) {
    uint32_t wish = engine_editor_wish(scene);
    if (wish == 2) edit_end();
    if (wish == 1 && stage == IDLE) {
        const char *command = getenv("MARROW_PLAY");
        int ok = command && start(command);
        set_stage(scene, ok ? BUILDING : IDLE, ok ? "" : "open the editor with scripts/edit.sh");
    }
    DWORD code;
    if (stage == IDLE || WaitForSingleObject(child, 0) != WAIT_OBJECT_0) return;
    if (!GetExitCodeProcess(child, &code)) code = 1;
    CloseHandle(child);
    if (code) set_stage(scene, IDLE, reason());
    else if (stage == RUNNING) set_stage(scene, IDLE, "");
    else if (start("build\\play\\host.exe --fresh")) set_stage(scene, RUNNING, "");
    else set_stage(scene, IDLE, "cannot start build/play/host.exe");
}

void edit_frame(State *scene) {
    if (engine_editor_due(scene)) engine_editor_written(scene, write_level(scene));
    play_frame(scene);
}
