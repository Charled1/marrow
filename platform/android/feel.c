// SPDX-License-Identifier: MPL-2.0
// Asks the window for the short vibrations every phone has for touches. They need no permission and stay away when the
// player has turned them off for the whole phone. Windows belong to the main thread, so the game only leaves a note.
#include "feel.h"
#include <android/api-level.h>
#include <android/log.h>
#include <android/looper.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/eventfd.h>
#include <unistd.h>

static ALooper *home;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static ANativeActivity *activity;
static unsigned wish;
static int note = -1;

// Android loads a native activity's library on the main thread, so its looper is found here.
__attribute__((constructor)) static void find_home(void) {
    home = ALooper_forThread();
    if (home) ALooper_acquire(home);
}

static int on_note(int file, int events, void *data) {
    uint64_t n;
    (void)events; (void)data;
    if (read(file, &n, sizeof n) != sizeof n) return 1;
    pthread_mutex_lock(&lock);
    ANativeActivity *a = activity;
    unsigned how = wish;
    wish = 0;
    pthread_mutex_unlock(&lock);
    if (!a || !how) return 1;
    JNIEnv *env = a->env;
    if ((*env)->PushLocalFrame(env, 16)) { (*env)->ExceptionClear(env); return 1; }
    // HapticFeedbackConstants: CLOCK_TICK, CONFIRM (CONTEXT_CLICK before Android 11), LONG_PRESS.
    int kind = how == 1 ? 4 : how == 2 ? (android_get_device_api_level() >= 30 ? 16 : 6) : 0;
    jobject window = (*env)->CallObjectMethod(env, a->clazz, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, a->clazz), "getWindow", "()Landroid/view/Window;"));
    jobject view = window ? (*env)->CallObjectMethod(env, window, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, window), "getDecorView", "()Landroid/view/View;")) : NULL;
    jboolean done = view ? (*env)->CallBooleanMethod(env, view, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, view), "performHapticFeedback", "(I)Z"), kind) : JNI_FALSE;
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); done = JNI_FALSE; }
    static unsigned told;
    if (!(told & 1u << how)) { told |= 1u << how; __android_log_print(ANDROID_LOG_INFO, "Marrow", "felt %u: %s", how, done ? "yes" : "no"); }
    (*env)->PopLocalFrame(env, NULL);
    return 1;
}

void feel_open(ANativeActivity *a) {
    pthread_mutex_lock(&lock);
    activity = a;
    pthread_mutex_unlock(&lock);
    if (!home || note >= 0) return;
    note = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    ALooper_addFd(home, note, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, on_note, NULL);
}

void feel_close(void) {
    pthread_mutex_lock(&lock);
    activity = NULL;
    wish = 0;
    pthread_mutex_unlock(&lock);
}

// Only some games have it: 0 nothing, 1 a tick, 2 a knock, 3 a jolt.
__attribute__((weak)) uint32_t engine_felt(void *scene);

void feel_scene(void *scene) {
    uint64_t one = 1;
    unsigned how = engine_felt ? engine_felt(scene) : 0;
    if (!how || how > 3 || note < 0) return;
    pthread_mutex_lock(&lock);
    if (how > wish) wish = how;
    pthread_mutex_unlock(&lock);
    if (write(note, &one, sizeof one) != sizeof one) return;
}
