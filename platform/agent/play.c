// SPDX-License-Identifier: MPL-2.0
// Plays a game by a list of steps, without a window or a screen, and tells what was there. The same steps give the
// same game every time. `tools/play` writes the list and turns the answer into words.
//   play <folder of the game> <steps file> <width> <height> <start of the picture files>
// A step is a line: the line of the play it came from, what to do and its parts, with a tab between. So is an answer.
#include "render.h"
#include "window.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LARGEST_SIDE = 2048, TAP = 4, PATIENCE = 180, WORDS = 256, NAMES = 1024, SOUNDS = 32, LONGEST_STEP = 8 };
static const float STEP = 1.0f / 60;

static const char *folder;
static State *scene;
static float aspect;
static int line, width, height, pictures;
static long frames;
static const char *prefix;
static char error[4200];

typedef struct { char text[256]; float x, y, size; } Words;
static Words words[WORDS];
static int word_count;
static struct { char name[64]; int count; } heard[SOUNDS];
static char asked[1024]; // what the game wants typed

static unsigned char *read_asset(void *host, const char *name, size_t *size) {
    (void)host;
    static const char *const places[] = {"models", "sounds", "fonts", "."};
    char path[4096];
    for (int i = 0; i < 4; i++) {
        if (snprintf(path, sizeof path, "%s/%s/%s", folder, places[i], name) >= (int)sizeof path) return NULL;
        unsigned char *bytes = read_all(path, size);
        if (bytes) return bytes;
    }
    return NULL;
}

// A game can go on where another play ended: PLAY_FROM names the saved game to begin with, PLAY_TO the one to write at the
// end. Its clock lies beside it, because crops grow by the clock.
static long long began = 1767268800;
static unsigned char saved[1 << 20];

static int resume(const char *path) {
    char clock[4096];
    size_t size = 0;
    unsigned char *bytes = read_all(path, &size);
    if (!bytes || engine_load(scene, bytes, size) != 1) return 0;
    free(bytes);
    snprintf(clock, sizeof clock, "%s.clock", path);
    if (!(bytes = read_all(clock, &size))) return 0;
    bytes[size] = 0;
    began = atoll((char *)bytes);
    free(bytes);
    return 1;
}

static int keep(const char *path) {
    char clock[4096];
    const uint32_t size = engine_save(scene, saved, sizeof saved);
    snprintf(clock, sizeof clock, "%s.clock", path);
    FILE *f = size && size <= sizeof saved ? open_file(path, "wb") : NULL;
    if (!f) return 0;
    int ok = fwrite(saved, 1, size, f) == size;
    ok &= !fclose(f);
    if (!(f = open_file(clock, "wb"))) return 0;
    ok &= fprintf(f, "%lld", began + frames / 60 + 1) > 0;
    return !fclose(f) && ok;
}

static int fail(const char *why) { fprintf(stderr, "%s\n", why); return 1; }

static void answer(const char *what) { printf("%s\t%d\t%.2f", what, line, (double)frames / 60); }

// Ends the play: the game broke.
static void broken(void) {
    answer("broken");
    for (char *p = error; *p; p++) if (*p == '\n' || *p == '\t') *p = ' ';
    const char *why = blood_last_trap_code() ? blood_last_trap_msg() : NULL;
    printf("\t%s%s%.300s\n", error, why && *why ? ", " : "", why ? why : "");
    exit(0);
}

// A step of the game takes far less than a second, so this one has a loop without an end. This comes in the middle of the
// game's own code, never while something is being written.
static void endless(void) {
    answer("broken");
    printf("\ta step of the rules takes more than %d seconds, as a loop without an end does\n", LONGEST_STEP);
    fflush(stdout);
    _exit(0);
}

static void put_letter(char *text, size_t room, uint32_t code) {
    size_t n = strlen(text);
    if (n + 5 > room) return;
    unsigned char *p = (unsigned char *)text + n;
    if (code < 0x80) *p++ = (unsigned char)(code < 32 ? ' ' : code);
    else if (code < 0x800) { *p++ = (unsigned char)(0xC0 | code >> 6); *p++ = (unsigned char)(0x80 | (code & 63)); }
    else { *p++ = (unsigned char)(0xE0 | (code >> 12 & 15)); *p++ = (unsigned char)(0x80 | (code >> 6 & 63)); *p++ = (unsigned char)(0x80 | (code & 63)); }
    *p = 0;
}

// Puts the letters of the picture together again. A line goes on while the next letter stands where the pen is, or a space further.
static void read_words(void) {
    const Seen seen = render_seen();
    float pen = 0, base = 0, size = 0, left = 0, right = 0;
    word_count = 0;
    for (uint32_t i = 0; i < seen.quad_count; i++) {
        const engine_ui_Quad *q = &seen.quads[i];
        if (q->letter != 1 || q->color.w < 0.05f) continue;
        const engine_font_Glyph *g = NULL;
        for (size_t k = 0; k < seen.glyph_count && !g; k++)
            if (seen.glyphs[k].wide > 0 && seen.glyphs[k].u == q->u && seen.glyphs[k].v == q->v && seen.glyphs[k].across == q->across) g = &seen.glyphs[k];
        if (!g) continue;
        const float scale = q->wide / g->wide, start = q->x - g->x * scale, foot = q->y - g->y * scale, gap = start - pen;
        const int goes_on = word_count && fabsf(scale - size) < 0.02f * size && fabsf(foot - base) < 0.02f * size && gap > -0.1f * size && gap < 0.9f * size;
        if (!goes_on) {
            if (word_count == WORDS) break;
            words[word_count++] = (Words){.size = scale};
            left = q->x;
        } else if (gap > 0.1f * size) put_letter(words[word_count - 1].text, sizeof words->text, ' ');
        put_letter(words[word_count - 1].text, sizeof words->text, g->code);
        pen = start + g->advance * scale;
        base = foot;
        size = scale;
        right = q->x + q->wide;
        words[word_count - 1].x = (left + right) / 2 / aspect;
        words[word_count - 1].y = q->y + q->high / 2;
    }
}

// The words to read or touch. The same words alone come before a longer line that holds them, and what lies on top before the rest.
static const Words *find_words(const char *text) {
    read_words();
    const Words *best = NULL;
    for (int i = 0; i < word_count; i++) if (strstr(words[i].text, text)) best = &words[i];
    for (int i = 0; i < word_count; i++) if (!strcmp(words[i].text, text)) best = &words[i];
    return best;
}

static const char *name_of(uint32_t mesh) {
    static struct { int known; char name[64]; } names[NAMES];
    if (mesh >= NAMES) return "";
    if (!names[mesh].known) {
        names[mesh].known = 1;
        if (!render_name(mesh, names[mesh].name, sizeof names->name)) names[mesh].name[0] = 0;
        char *end = strrchr(names[mesh].name, '.');
        if (end) *end = 0;
    }
    return names[mesh].name;
}

static int shown(const Draw *d) { return !d->hidden && d->alpha != 0; }

// Where a place of the world is in the picture, from 0 to 1. Returns 0 behind the eye.
static int project(float x, float y, float z, float *across, float *down) {
    const engine_space_Mat4 *m = &render_seen().view->clip;
    const float w = m->a.w * x + m->b.w * y + m->c.w * z + m->d.w;
    if (!(w > 0)) return 0;
    *across = (m->a.x * x + m->b.x * y + m->c.x * z + m->d.x) / w * 0.5f + 0.5f;
    *down = 0.5f - (m->a.y * x + m->b.y * y + m->c.y * z + m->d.y) / w * 0.5f;
    return 1;
}

static int count_things(const char *name) {
    const Seen seen = render_seen();
    int n = 0;
    for (uint32_t i = 0; i < seen.count; i++) n += shown(&seen.draws[i]) && !strcmp(name_of(seen.draws[i].mesh), name);
    return n;
}

// The `which`th thing of a model, counted from 1 as the answers list them.
static int find_thing(const char *name, int which, float *x, float *y) {
    const Seen seen = render_seen();
    for (uint32_t i = 0; i < seen.count; i++) {
        const Draw *d = &seen.draws[i];
        if (!shown(d) || strcmp(name_of(d->mesh), name) || --which) continue;
        return project(d->model.d.x, d->model.d.y, d->model.d.z, x, y) && *x >= 0 && *x <= 1 && *y >= 0 && *y <= 1;
    }
    return 0;
}

static void check(const char *where) { if (render_trapped(where, error, sizeof error)) broken(); }

static void step(void) {
    render_time = began + frames / 60;
    limit(LONGEST_STEP, endless);
    const int whole = render_step(scene, STEP, aspect, error, sizeof error);
    limit(0, endless);
    if (!whole) broken();
    frames++;
    static engine_sound_Cue cues[16];
    uint32_t n = engine_cues(scene, cues, 16);
    check("engine_cues");
    for (uint32_t i = 0; i < n && i < 16; i++) {
        // What loops is cued all the time, silent or not.
        if (!(cues[i].left > 0.01f || cues[i].right > 0.01f)) continue;
        char name[64] = "";
        uint32_t length = engine_sound_asset(cues[i].id, (uint8_t *)name, sizeof name - 1);
        check("engine_sound_asset");
        if (!length || length >= sizeof name) continue;
        name[length] = 0;
        int k = 0;
        while (k < SOUNDS && heard[k].count && strcmp(heard[k].name, name)) k++;
        if (k == SOUNDS) continue;
        memcpy(heard[k].name, name, sizeof name);
        heard[k].count++;
    }
    int32_t length = engine_text_wanted(scene, (uint8_t *)asked, sizeof asked - 1);
    check("engine_text_wanted");
    if (length >= 0) {
        asked[length < (int32_t)sizeof asked ? length : 0] = 0;
        for (char *p = asked; *p; p++) if (*p == '\n' || *p == '\t') *p = ' ';
        answer("asks");
        printf("\t%s\n", asked);
    }
}

static void wait(long n) { while (n-- > 0) step(); }

static void touch(int phase, float x, float y) {
    engine_pointer(scene, 0, (uint32_t)phase, x * aspect, y);
    check("engine_pointer");
    step();
}

static void tap(float x, float y) {
    touch(0, x, y);
    wait(TAP);
    touch(2, x, y);
}

static int photograph(void) {
    render_draw(width * 2, height * 2);
    char path[4096];
    snprintf(path, sizeof path, "%s%d.ppm", prefix, ++pictures);
    if (!take_picture(path, width, height)) { snprintf(error, sizeof error, "cannot draw the picture"); return 0; }
    answer("picture");
    printf("\t%d\n", pictures);
    return 1;
}

static void look(const char *what) {
    answer(what);
    printf("\n");
    read_words();
    for (int i = 0; i < word_count; i++) printf("words\t%.3f\t%.3f\t%s\n", (double)words[i].x, (double)words[i].y, words[i].text);
    const Seen seen = render_seen();
    for (uint32_t i = 0; i < seen.count; i++) {
        const Draw *d = &seen.draws[i];
        const char *name = name_of(d->mesh);
        if (!shown(d) || !*name) continue;
        float x = -1, y = -1;
        if (!project(d->model.d.x, d->model.d.y, d->model.d.z, &x, &y)) x = y = -1;
        printf("thing\t%s\t%.2f\t%.2f\t%.2f\t%.3f\t%.3f\n", name, (double)d->model.d.x, (double)d->model.d.y, (double)d->model.d.z, (double)x, (double)y);
    }
    for (int k = 0; k < SOUNDS && heard[k].count; k++) printf("sound\t%s\t%d\n", heard[k].name, heard[k].count);
    memset(heard, 0, sizeof heard);
}

static int compare(char how, int a, int b) { return how == '<' ? a <= b : how == '>' ? a >= b : a == b; }

// Runs one step of the list. Returns 0 when what it waits for does not come.
static int run(char **part, int n) {
    const char *what = part[1];
    const float a = n > 2 ? strtof(part[2], NULL) : 0, b = n > 3 ? strtof(part[3], NULL) : 0;
    float x = 0, y = 0;
    if (!strcmp(what, "wait")) wait((long)a);
    else if (!strcmp(what, "later")) { began += atol(part[2]); step(); }
    else if (!strcmp(what, "tap")) tap(a, b);
    else if (!strcmp(what, "tap_words")) {
        const Words *found = find_words(part[2]);
        for (int i = 0; i < PATIENCE && !found; i++) { step(); found = find_words(part[2]); }
        if (!found) return 0;
        // A sign may still be moving in.
        for (int i = 0; i < PATIENCE && found; i++) {
            x = found->x; y = found->y;
            step();
            found = find_words(part[2]);
            if (found && fabsf(found->x - x) < 0.001f && fabsf(found->y - y) < 0.001f) break;
        }
        tap(x, y);
    } else if (!strcmp(what, "tap_thing")) {
        int found = find_thing(part[2], (int)b, &x, &y);
        for (int i = 0; i < PATIENCE && !found; i++) { step(); found = find_thing(part[2], (int)b, &x, &y); }
        if (!found) return 0;
        tap(x, y);
    } else if (!strcmp(what, "tap_place")) {
        if (!project(a, b, strtof(part[4], NULL), &x, &y) || x < 0 || x > 1 || y < 0 || y > 1) return 0;
        tap(x, y);
    } else if (!strcmp(what, "drag")) {
        const float to_x = strtof(part[4], NULL), to_y = strtof(part[5], NULL);
        const int steps = atoi(part[6]);
        touch(0, a, b);
        for (int i = 1; i <= steps; i++) touch(1, a + (to_x - a) * (float)i / (float)steps, b + (to_y - b) * (float)i / (float)steps);
        touch(2, to_x, to_y);
    } else if (!strcmp(what, "keys")) {
        engine_keys(scene, a, b);
        check("engine_keys");
        wait(atol(part[4]));
        engine_keys(scene, 0, 0);
        check("engine_keys");
    } else if (!strcmp(what, "zoom")) {
        engine_zoom(scene, a);
        check("engine_zoom");
        step();
    } else if (!strcmp(what, "back")) {
        const uint32_t used = engine_back(scene);
        check("engine_back");
        if (!used) { answer("unused"); printf("\n"); }
        step();
    } else if (!strcmp(what, "type")) {
        for (int i = 0; i < PATIENCE && !*asked; i++) step();
        if (!*asked) return 0;
        *asked = 0;
        engine_text(scene, (const uint8_t *)part[2], strlen(part[2]), 1);
        check("engine_text");
        step();
    } else if (!strcmp(what, "see") || !strcmp(what, "gone")) {
        const int want = *what == 's';
        for (long left = (long)a; (find_words(part[3]) != NULL) != want; left--) { if (left <= 0) return 0; step(); }
        answer("met");
        printf("\n");
    } else if (!strcmp(what, "count")) {
        int many;
        for (long left = (long)a; !compare(*part[3], many = count_things(part[5]), atoi(part[4])); left--) {
            if (left > 0) { step(); continue; }
            answer("counted");
            printf("\t%d\n", many);
            return 0;
        }
        answer("met");
        printf("\n");
    } else if (!strcmp(what, "look")) look("look");
    else if (!strcmp(what, "photo")) { look("look"); if (!photograph()) return 0; }
    else { snprintf(error, sizeof error, "unknown step %s", what); broken(); }
    return 1;
}

int main(int count, char **args) {
    args = begin(count, args);
    if (count != 6) return fail("usage: play <folder of the game> <steps file> <width> <height> <start of the picture files>");
    folder = args[1];
    width = atoi(args[3]);
    height = atoi(args[4]);
    prefix = args[5];
    if (width < 16 || height < 16 || width > LARGEST_SIDE || height > LARGEST_SIDE) return fail("a side of the picture must be from 16 to 2048");
    aspect = (float)width / (float)height;
    size_t size = 0;
    char *steps = (char *)read_all(args[2], &size);
    if (!steps) return fail("cannot read the steps");
    steps[size] = 0;
    // The first line says how the game starts: a touch screen or not, the language, the hour.
    int touch_screen = 1, language = 0, used = 0;
    if (sscanf(steps, "%d\t%d\t%f\n%n", &touch_screen, &language, &render_hour, &used) != 3) return fail("the steps have no beginning");
#ifdef _WIN32
    _putenv("TZ=UTC");
#else
    setenv("TZ", "UTC", 1);
#endif
    scene = calloc(1, engine_state_size());
    if (!scene) return fail("out of memory");
    if (!open_gl()) return fail(NO_GL);
    engine_open(scene, (uint32_t)touch_screen, (uint32_t)language);
    check("engine_open");
    const char *from = getenv("PLAY_FROM"), *to = getenv("PLAY_TO");
    if (from && *from && !resume(from)) return fail("cannot go on from that saved game");
    check("engine_load");
    if (!render_open(read_asset, NULL, error, sizeof error) || !render_stage(scene, read_asset, NULL, error, sizeof error)) broken();
    if (!render_aside(width * 2, height * 2)) return fail("this graphics driver cannot draw a picture of this size");
    step();
    look("start"); // to tell later what has moved
    for (char *at = steps + used, *next; *at; at = next) {
        next = strchr(at, '\n');
        if (!next) return fail("the steps break off");
        *next++ = 0;
        char *part[8] = {0};
        int n = 0;
        for (char *p = at; p && n < 8; n++) { part[n] = p; if ((p = strchr(p, '\t'))) *p++ = 0; }
        if (n < 2) return fail("a step is not complete");
        line = atoi(part[0]);
        if (run(part, n)) continue;
        look("failed");
        if (!photograph()) return fail(error);
        break;
    }
    if (to && *to && !keep(to)) return fail("cannot write the saved game");
    check("engine_save");
    return 0;
}
