// SPDX-License-Identifier: MPL-2.0
// Calls the core from eight threads: a fresh thread must start without a trap, whatever its memory held.
// Then feeds it damaged copies of the given models: it may refuse them, but must never trap.
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
static LONG bad;
static DWORD WINAPI work(void *unused) {
    (void)unused;
    void *s = malloc((size_t)engine_state_size());
    if (!s) { InterlockedIncrement(&bad); return 0; }
    for (int i = 0; i < 200; i++) {
        if (blood_last_trap_code()) InterlockedIncrement(&bad);
        engine_open(s, 0, 0);
        if (blood_last_trap_code()) InterlockedIncrement(&bad);
    }
    free(s);
    return 0;
}
// Damaged sounds, then playing whatever was accepted.
static int damage_sound(const char *path) {
    static float out[1 << 17], played[1600];
    static unsigned char file[1 << 18], copy[1 << 18];
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 1; }
    size_t size = fread(file, 1, sizeof file, f);
    fclose(f);
    engine_sound_Sound sound;
    engine_sound_Mixer mixer;
    int count = engine_sound_read(0, file, size, &sound, out, 1 << 17), traps = 0, refused = 0;
    int broken = count <= 0 || blood_last_trap_code() || engine_sound_read(0, file, size, &sound, out, (size_t)count - 1) >= 0;
    srand(1);
    for (int round = 0; round < 3000; round++) {
        size_t length = round % 4 ? size : (size_t)((unsigned)(rand() * 32768 + rand()) % size);
        memcpy(copy, file, size);
        for (int k = 0; k < 1 + round % 5; k++) copy[(unsigned)(rand() * 32768 + rand()) % (k ? size : 48)] = (unsigned char)rand();
        int got = engine_sound_read(0, copy, length, &sound, out, 1 << 17), trap = blood_last_trap_code();
        refused += got < 0;
        if (!trap && got > 0) {
            engine_sound_Cue cue = {0, 1, 1, 1};
            engine_mixer_open(&mixer, 48000);
            engine_mix(&mixer, &sound, 1, out, (size_t)got, &cue, 1, 1, played, 1600);
            trap = blood_last_trap_code();
            for (int i = 0; i < 1600; i++) broken |= !(fabsf(played[i]) <= 1);
        }
        if (trap && !traps++) printf("first trap in round %d: %s\n", round, blood_last_trap_msg());
    }
    printf("%s: %d samples, damaged copies refused %d of 3000, traps %d\n", path, count, refused, traps);
    return broken || traps;
}

// A font, whole and damaged. Drawing the letters is slow, so it gets fewer rounds.
static int damage_font(const char *path) {
    static engine_font_Glyph glyphs[256];
    static unsigned char file[1 << 18], copy[1 << 18], pixels[1 << 20];
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 1; }
    size_t size = fread(file, 1, sizeof file, f);
    fclose(f);
    size_t room = (size_t)engine_font_size() * engine_font_size();
    int count = engine_font(file, size, glyphs, 256, pixels, room), traps = 0, refused = 0;
    int broken = count <= 0 || blood_last_trap_code();
    LARGE_INTEGER rate, start, now;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&start);
    engine_font(file, size, glyphs, 256, pixels, room);
    QueryPerformanceCounter(&now);
    double ms = (double)(now.QuadPart - start.QuadPart) * 1000 / (double)rate.QuadPart;
    srand(1);
    int rounds = 0;
    for (; rounds < 5000 && now.QuadPart - start.QuadPart < 6 * rate.QuadPart; rounds++, QueryPerformanceCounter(&now)) {
        size_t length = rounds % 4 ? size : (size_t)((unsigned)(rand() * 32768 + rand()) % size);
        memcpy(copy, file, size);
        // Half of the damage goes to the tables at the start, where it matters most.
        for (int k = 0; k < 1 + rounds % 9; k++) copy[(unsigned)(rand() * 32768 + rand()) % (k % 2 ? size : 1200)] = (unsigned char)rand();
        refused += engine_font(copy, length, glyphs, 256, pixels, room) < 0;
        if (blood_last_trap_code() && !traps++) printf("first trap in round %d: %s\n", rounds, blood_last_trap_msg());
    }
    printf("%s: %d letters in %.0f ms, damaged copies refused %d of %d, traps %d\n", path, count, ms, refused, rounds, traps);
    return broken || traps;
}

#define ROOM 65536
static int damage(const char *path) {
    static engine_draw_Vertex out[ROOM];
    static unsigned char file[1 << 20], copy[1 << 20];
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 1; }
    size_t size = fread(file, 1, sizeof file, f);
    fclose(f);
    static engine_space_Mat4 poses[8192];
    engine_rig_Rig rig = {0};
    int bones = strstr(path, "player") != NULL;
    int count = engine_model(file, size, out, ROOM), traps = 0, refused = 0;
    int broken = count <= 0 || blood_last_trap_code() || engine_model(file, size, out, (size_t)count - 1) >= 0;
    if (bones) broken |= engine_rig(file, size, &rig, poses, 8192) <= 0 || rig.joints != 11 || rig.idle.frames != 91 || rig.walk.frames != 25;
    float low = 1e9f, high = -1e9f;
    count = engine_model(file, size, out, ROOM);
    for (int i = 0; i < count; i++) {
        low = fminf(low, out[i].at.y);
        high = fmaxf(high, out[i].at.y);
        float n = out[i].normal.x * out[i].normal.x + out[i].normal.y * out[i].normal.y + out[i].normal.z * out[i].normal.z;
        broken |= !(fabsf(n - 1) < 0.001f);
    }
    // Every picture must open. The small models also have them damaged below.
    static unsigned char raw[1 << 21], pixels[1 << 21];
    engine_draw_Size area = {0};
    uint32_t pictures = 0;
    while (engine_picture_size(file, size, pictures, &area) > 0 && engine_picture(file, size, pictures, raw, sizeof raw, pixels, sizeof pixels) == 1) pictures++;
    broken |= engine_picture_size(file, size, pictures, &area) != 0 || blood_last_trap_code();
    srand(1);
    // Reading a skeleton takes longer, so it gets fewer rounds.
    int rounds = bones ? 1500 : 20000;
    for (int round = 0; round < rounds; round++) {
        size_t length = round % 4 ? size : (size_t)((unsigned)(rand() * 32768 + rand()) % size);
        memcpy(copy, file, size);
        for (int k = 0; k < 1 + round % 5; k++) copy[(unsigned)(rand() * 32768 + rand()) % size] = (unsigned char)rand();
        refused += engine_model(copy, length, out, ROOM) < 0;
        int trap = blood_last_trap_code();
        if (!trap && bones) {
            engine_rig(copy, length, &rig, poses, 8192);
            trap = blood_last_trap_code();
        }
        // Unpacking a picture is slow, so only some rounds do it.
        for (uint32_t id = 0; !trap && id < pictures && round % 50 == 0; id++) {
            engine_picture(copy, length, id, raw, sizeof raw, pixels, sizeof pixels);
            trap = blood_last_trap_code();
        }
        if (trap) {
            if (!traps++) printf("first trap in round %d: %s\n", round, blood_last_trap_msg());
        }
    }
    printf("%s: %d vertices, %u pictures, height %.2f to %.2f, damaged copies refused %d of %d, traps %d\n", path, count, pictures, low, high, refused, rounds, traps);
    return broken || traps;
}

int main(int argc, char **argv) {
    for (int round = 0; round < 50; round++) {
        HANDLE t[8];
        for (int i = 0; i < 8; i++) t[i] = CreateThread(NULL, 0, work, NULL, 0, NULL);
        WaitForMultipleObjects(8, t, TRUE, INFINITE);
        for (int i = 0; i < 8; i++) CloseHandle(t[i]);
    }
    printf("thread check: %ld bad of 160000\n", bad);
    int result = bad != 0;
    for (int i = 1; i < argc; i++) result |= strstr(argv[i], ".ttf") ? damage_font(argv[i]) : strstr(argv[i], ".wav") ? damage_sound(argv[i]) : damage(argv[i]);
    return result;
}
