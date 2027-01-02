// SPDX-License-Identifier: MPL-2.0
// Calls the core from eight threads: a fresh thread must start without a trap.
// Then feeds it damaged copies of the given models: it may refuse them, but must never trap.
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "save.h"
static LONG bad;
static DWORD WINAPI work(void *unused) {
    (void)unused;
    void *s = calloc(1, (size_t)engine_state_size());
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
    if (broken) printf("%s: FAILED\n", path);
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
    if (broken) printf("%s: FAILED\n", path);
    return broken || traps;
}

#define ROOM 65536
static int damage(const char *path) {
    static engine_draw_Vertex out[ROOM];
    static unsigned char file[1 << 21], copy[1 << 21];
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 1; }
    size_t size = fread(file, 1, sizeof file, f);
    // A file cut short here would be refused, and nothing would have been checked.
    if (size == sizeof file) { printf("%s is too large for this check\n", path); fclose(f); return 1; }
    fclose(f);
    static engine_space_Mat4 poses[8192];
    engine_rig_Rig rig = {0};
    int count = engine_model(file, size, out, ROOM), traps = 0, refused = 0, bones = 0;
    for (int i = 0; i < count; i++) bones |= out[i].weights.x > 0;
    int broken = count <= 0 || blood_last_trap_code() || engine_model(file, size, out, (size_t)count - 1) >= 0;
    if (bones) {
        int baked = engine_rig(file, size, &rig, poses, 8192);
        broken |= baked < 0 || (baked > 0 && !rig.joints); // without clips the game moves the bones itself
        for (uint32_t i = 0; i < rig.count; i++) broken |= rig.clips[i].frames < 2 || (rig.clips[i].start + rig.clips[i].frames * rig.joints) > 8192;
        printf("%s: %u bones, %u clips\n", path, rig.joints, rig.count);
    }
    float low = 1e9f, high = -1e9f;
    count = engine_model(file, size, out, ROOM);
    for (int i = 0; i < count; i++) {
        low = fminf(low, out[i].at.y);
        high = fmaxf(high, out[i].at.y);
        float n = out[i].normal.x * out[i].normal.x + out[i].normal.y * out[i].normal.y + out[i].normal.z * out[i].normal.z;
        broken |= !(fabsf(n - 1) < 0.001f);
    }
    for (int i = 0; i < count; i++) {
        engine_draw_Finish finish;
        if (out[i].look / 256 && (!i || out[i].look != out[i - 1].look)) broken |= engine_finish(file, size, out[i].look / 256, &finish) != 1;
    }
    // Every picture must open. The small models also have them damaged below.
    static unsigned char raw[1 << 21], pixels[1 << 21];
    engine_draw_Size area = {0};
    uint32_t pictures = 0, named = 0;
    uint8_t name[256];
    // A picture may be a file of its own next to the model; the damaged copies below only open the ones inside.
    for (int32_t length; (length = engine_picture_name(file, size, pictures + named, name, sizeof name - 1)) > 0; named++) {
        char beside[512];
        name[length] = 0;
        const char *slash = strrchr(path, '/');
        snprintf(beside, sizeof beside, "%.*s%s", slash ? (int)(slash - path + 1) : 0, path, (char *)name);
        FILE *other = fopen(beside, "rb");
        size_t bytes = other ? fread(raw, 1, sizeof raw, other) : 0;
        if (other) fclose(other);
        if (!bytes || engine_image_size(raw, bytes, &area) <= 0) { printf("%s: picture %s is missing or damaged\n", path, beside); broken = 1; }
    }
    while (!named && engine_picture_size(file, size, pictures, &area) > 0 && engine_picture(file, size, pictures, raw, sizeof raw, pixels, sizeof pixels) == 1) pictures++;
    broken |= (!named && engine_picture_size(file, size, pictures, &area) != 0) || blood_last_trap_code();
    srand(1);
    // Reading a skeleton takes longer, so it gets fewer rounds.
    int rounds = bones ? 1500 : 20000;
    for (int round = 0; round < rounds; round++) {
        size_t length = round % 4 ? size : (size_t)((unsigned)(rand() * 32768 + rand()) % size);
        memcpy(copy, file, size);
        for (int k = 0; k < 1 + round % 5; k++) copy[(unsigned)(rand() * 32768 + rand()) % size] = (unsigned char)rand();
        refused += engine_model(copy, length, out, ROOM) < 0;
        int trap = blood_last_trap_code();
        for (uint32_t number = 1; !trap && number <= 3; number++) {
            engine_draw_Finish finish;
            engine_finish(copy, length, number, &finish);
            trap = blood_last_trap_code();
        }
        if (!trap && named) {
            engine_picture_name(copy, length, 0, name, sizeof name - 1);
            trap = blood_last_trap_code();
        }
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
    printf("%s: %d vertices, %u pictures inside, %u beside, height %.2f to %.2f, damaged copies refused %d of %d, traps %d\n", path, count, pictures, named, low, high, refused, rounds, traps);
    if (broken) printf("%s: FAILED\n", path);
    return broken || traps;
}

static int put(const char *path, const unsigned char *bytes, size_t size) {
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(bytes, 1, size, f) == size;
    if (f) fclose(f);
    return ok;
}
static size_t get(const char *path, unsigned char *bytes) {
    FILE *f = fopen(path, "rb");
    size_t size = f ? fread(bytes, 1, 1 << 16, f) : 0;
    if (f) fclose(f);
    return size;
}

// Three saves, then every way a disk may lose them. `folder` must be empty and end with a slash.
static int check_save(const char *folder) {
    static unsigned char one[1 << 16], two[1 << 16], now[1 << 16];
    char current[1024], older[1024], error[512] = "";
    snprintf(current, sizeof current, "%ssave.bin", folder);
    snprintf(older, sizeof older, "%ssave.old", folder);
    remove(current);
    remove(older);
    void *s = calloc(1, (size_t)engine_state_size());
    if (!s) return 1;
    engine_open(s, 0, 0);
    save_open(folder);
    int bad = 0;
#define EXPECT(what) do { if (!(what)) { printf("save: %s\n", #what); bad++; } } while (0)
    EXPECT(!save_load(s, error, sizeof error) && !error[0]); // nothing there yet
    if (!engine_save(s, now, sizeof now)) { printf("saves: this game has none\n"); free(s); return bad != 0; }
    EXPECT(save_now(s, error, sizeof error));
    size_t first = get(current, one);
    // Something that ends up in the save changes.
    engine_load(s, one, first);
    engine_keys(s, 1, 0);
    static engine_draw_Draw draws[8192];
    static engine_ui_Quad quads[1024];
    engine_draw_View view;
    static engine_puff_Puff puffs[1024];
    static engine_rig_Rig rigs[1024];
    static engine_space_Mat4 joints[4096];
    for (int i = 0; i < 60; i++) engine_frame(s, 1.0f / 60, 1.5f, rigs, 1024, NULL, 0, NULL, 0, &view, joints, 4096, draws, 8192, quads, 1024, puffs, 1024);
    EXPECT(save_now(s, error, sizeof error));
    size_t second = get(current, two);
    EXPECT(first && first == second && memcmp(one, two, first));
    EXPECT(get(older, now) == first && !memcmp(now, one, first));
#define LOADS(want, size) do { \
        engine_open(s, 0, 0); save_open(folder); error[0] = 0; \
        EXPECT(save_load(s, error, sizeof error)); \
        EXPECT(engine_save(s, now, sizeof now) == size && !memcmp(now, want, size)); \
    } while (0)
    LOADS(two, second);
    put(current, two, second / 2); // cut off in the middle
    LOADS(one, first);
    EXPECT(error[0]);
    EXPECT(save_now(s, error, sizeof error)); // the damaged file must not replace the good old one
    EXPECT(get(older, now) == first && !memcmp(now, one, first));
    remove(current); // lost between the two renames
    LOADS(one, first);
    put(current, two, 0);
    put(older, two, second - 1);
    engine_open(s, 0, 0);
    save_open(folder);
    EXPECT(!save_load(s, error, sizeof error));
    // Damage with a right checksum: the fields themselves must be survived.
    int traps = 0;
    srand(1);
    for (int round = 0; round < 20000; round++) {
        memcpy(now, two, second);
        for (int k = 0; k < 1 + round % 4; k++) now[16 + (unsigned)rand() % (second - 16)] = (unsigned char)rand();
        uint32_t c = ~0u;
        for (size_t i = 16; i < second; i++) { c ^= now[i]; for (int b = 0; b < 8; b++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1; }
        c = ~c;
        memcpy(now + 12, &c, 4);
        engine_open(s, 0, 0);
        EXPECT(engine_load(s, now, second) == 1);
        uint32_t count = engine_frame(s, 1.0f / 60, 1.5f, rigs, 1024, NULL, 0, NULL, 0, &view, joints, 4096, draws, 8192, quads, 1024, puffs, 1024);
        if ((blood_last_trap_code() || !count || !isfinite(view.eye.x + view.eye.y + view.eye.z)) && !traps++) printf("save: trap in round %d: %s\n", round, blood_last_trap_msg());
    }
    remove(current);
    remove(older);
    free(s);
    printf("saves: %zu bytes, %d wrong, 20000 damaged ones, traps %d\n", second, bad, traps);
    return bad || traps;
}

// check.exe <empty folder/> tests threads and saves; check.exe - <files> tests files.
int main(int argc, char **argv) {
    int only_files = argc > 1 && !strcmp(argv[1], "-");
    for (int round = 0; round < 50 && !only_files; round++) {
        HANDLE t[8];
        for (int i = 0; i < 8; i++) t[i] = CreateThread(NULL, 0, work, NULL, 0, NULL);
        WaitForMultipleObjects(8, t, TRUE, INFINITE);
        for (int i = 0; i < 8; i++) CloseHandle(t[i]);
    }
    if (!only_files) printf("thread check: %ld bad of 160000\n", bad);
    int result = bad != 0;
    if (argc > 1 && !only_files) result |= check_save(argv[1]);
    for (int i = 2; i < argc; i++) result |= strstr(argv[i], ".ttf") ? damage_font(argv[i]) : strstr(argv[i], ".wav") ? damage_sound(argv[i]) : damage(argv[i]);
    return result;
}
