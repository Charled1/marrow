// SPDX-License-Identifier: MPL-2.0
// Asks the phone's own windows for a file, through the class Screen. Windows belong to the main thread, so the game
// only leaves a note. What comes back lies in the game's folder; see Screen.java.
#include "files.h"
#include <android/log.h>
#include <android/looper.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/eventfd.h>
#include <unistd.h>

#define MOST (1 << 16)
enum { NOTHING, GIVE, ASK, TAKE, LINK };          // what a game wants; a link has its own question
enum { GIVEN = 1, FAILED, OFFERED, TAKEN };       // what it hears

// Only some games have these. A name for the file goes to `name`.
__attribute__((weak)) uint32_t engine_file_wanted(void *scene, uint8_t *name, size_t room);
__attribute__((weak)) void engine_file_news(void *scene, uint32_t what, const uint8_t *file, size_t length);
// An address for another app; its length, or 0.
__attribute__((weak)) uint32_t engine_link_wanted(void *scene, uint8_t *out, size_t room);
extern uint32_t engine_save(void *scene, uint8_t *out, size_t room);

static ALooper *home;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static ANativeActivity *activity;
static int wish, note = -1;
static char title[512];
static char leaves[1024], arrives[1024], told[1024];
static unsigned char bytes[MOST + 1];
static size_t length; // of the file that was offered last

// Android loads a native activity's library on the main thread, so its looper is found here.
__attribute__((constructor)) static void find_home(void) {
    home = ALooper_forThread();
    if (home) ALooper_acquire(home);
}

static void tell(char what) {
    FILE *f = fopen(told, "wb");
    if (f) { fputc(what, f); fclose(f); }
}

static int on_note(int file, int events, void *data) {
    uint64_t n;
    char name[sizeof title];
    (void)events; (void)data;
    if (read(file, &n, sizeof n) != sizeof n) return 1;
    pthread_mutex_lock(&lock);
    ANativeActivity *a = activity;
    int how = wish;
    wish = NOTHING;
    strcpy(name, title);
    pthread_mutex_unlock(&lock);
    if (!a || !how) return 1;
    JNIEnv *env = a->env;
    if ((*env)->PushLocalFrame(env, 16)) { (*env)->ExceptionClear(env); tell('2'); return 1; }
    jclass screen = (*env)->GetObjectClass(env, a->clazz);
    jmethodID call = (*env)->GetMethodID(env, screen, how == GIVE ? "give" : how == LINK ? "link" : "take", how != ASK ? "(Ljava/lang/String;)V" : "()V");
    jstring text = call && how != ASK ? (*env)->NewStringUTF(env, name) : NULL;
    if (call && how != ASK) (*env)->CallVoidMethod(env, a->clazz, call, text);
    else if (call) (*env)->CallVoidMethod(env, a->clazz, call);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); tell('2'); }
    (*env)->PopLocalFrame(env, NULL);
    return 1;
}

void files_open(ANativeActivity *a, const char *folder) {
    snprintf(leaves, sizeof leaves, "%sfile.out", folder);
    snprintf(arrives, sizeof arrives, "%sfile.in", folder);
    snprintf(told, sizeof told, "%sfile.told", folder);
    length = 0;
    pthread_mutex_lock(&lock);
    activity = a;
    pthread_mutex_unlock(&lock);
    if (!home || note >= 0) return;
    note = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    ALooper_addFd(home, note, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, on_note, NULL);
}

void files_close(void) {
    pthread_mutex_lock(&lock);
    activity = NULL;
    wish = NOTHING;
    pthread_mutex_unlock(&lock);
}

static void ask(int how, const char *name) {
    uint64_t one = 1;
    pthread_mutex_lock(&lock);
    wish = how;
    snprintf(title, sizeof title, "%s", name);
    pthread_mutex_unlock(&lock);
    if (note < 0 || write(note, &one, sizeof one) != sizeof one) tell('2');
}

static int put_out(void *scene) {
    static unsigned char out[MOST];
    uint32_t n = engine_save(scene, out, sizeof out);
    FILE *f = n && n <= sizeof out ? fopen(leaves, "wb") : NULL;
    int ok = f && fwrite(out, 1, n, f) == n;
    if (f && fclose(f)) ok = 0;
    return ok;
}

const char *files_scene(void *scene, int *replaced) {
    static unsigned picture;
    uint8_t name[sizeof title] = "";
    if (engine_link_wanted) {
        uint32_t n = engine_link_wanted(scene, name, sizeof name - 1);
        if (n && n < sizeof name) { name[n] = 0; ask(LINK, (char *)name); return "engine_link_wanted"; }
    }
    if (!engine_file_wanted || !engine_file_news) return NULL;
    int want = (int)engine_file_wanted(scene, name, sizeof name - 1);
    if (want == GIVE) {
        if (put_out(scene)) ask(GIVE, (char *)name); else tell('2');
        return "engine_save";
    }
    if (want == ASK) ask(ASK, "");
    if (want == TAKE && length) {
        engine_file_news(scene, TAKEN, bytes, length);
        length = 0;
        *replaced = 1;
        return "engine_file_news";
    }
    // Looking once in a while is enough: a hand has just chosen a file.
    if (++picture % 10) return "engine_file_wanted";
    FILE *f = fopen(told, "rb");
    if (!f) return "engine_file_wanted";
    int what = fgetc(f) - '0';
    fclose(f);
    remove(told);
    if (what == OFFERED) {
        f = fopen(arrives, "rb");
        length = f ? fread(bytes, 1, sizeof bytes, f) : 0;
        if (f) fclose(f);
        remove(arrives);
        if (length > MOST) length = 0; // no game keeps that much
    }
    if (what == GIVEN) remove(leaves);
    __android_log_print(ANDROID_LOG_INFO, "Marrow", "file: %d, %zu bytes", what, what == OFFERED ? length : 0);
    if (what < GIVEN || what > OFFERED) return "engine_file_wanted";
    engine_file_news(scene, (uint32_t)what, bytes, what == OFFERED ? length : 0);
    return "engine_file_news";
}
