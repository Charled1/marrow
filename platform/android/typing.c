// SPDX-License-Identifier: MPL-2.0
// The phone's own keyboard. A window made only of C has no text field, so this opens a small dialog of the
// system with one in it. Android's windows belong to the main thread: the game leaves a note, a callback on
// that thread's looper opens the dialog, and a timer looks in until it is closed. (Hearing about it at once
// would take a class of our own, and there is no Java in the package.)
#include "typing.h"
#include <android/configuration.h>
#include <android/log.h>
#include <android/looper.h>
#include <jni.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <unistd.h>

#define LONGEST 60 // letters, as on Windows; a game can keep fewer

static ALooper *home;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static ANativeActivity *activity;
static char question[256], text[256];
static int asked, fresh, over; // `fresh`: the text is news to the game; `over`: the keyboard has closed
static int note = -1, timer = -1;
static jobject dialog, field; // only the main thread touches these

// Android loads a native activity's library on the main thread, so its looper is found here.
__attribute__((constructor)) static void find_home(void) {
    home = ALooper_forThread();
    if (home) ALooper_acquire(home);
}

static int trouble(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return 0;
    (*env)->ExceptionDescribe(env);
    (*env)->ExceptionClear(env);
    return 1;
}

static void look_in_every(int milliseconds) {
    struct itimerspec t = {{0, milliseconds * 1000000L}, {0, milliseconds * 1000000L}};
    timerfd_settime(timer, 0, &t, NULL);
}

static void hand_over(const char *now, int closed) {
    pthread_mutex_lock(&lock);
    if (now && strcmp(now, text)) { strncpy(text, now, sizeof text - 1); fresh = 1; }
    if (closed) over = fresh = 1;
    pthread_mutex_unlock(&lock);
}

static void forget(JNIEnv *env) {
    look_in_every(0);
    if (dialog) (*env)->DeleteGlobalRef(env, dialog);
    if (field) (*env)->DeleteGlobalRef(env, field);
    dialog = field = NULL;
}

static void show(JNIEnv *env, jobject screen, const char *title, const char *now, int edge) {
    jclass fields = (*env)->FindClass(env, "android/widget/EditText");
    jclass builders = (*env)->FindClass(env, "android/app/AlertDialog$Builder");
    jclass dialogs = (*env)->FindClass(env, "android/app/AlertDialog");
    jclass windows = (*env)->FindClass(env, "android/view/Window");
    jclass filters = (*env)->FindClass(env, "android/text/InputFilter");
    jclass lengths = (*env)->FindClass(env, "android/text/InputFilter$LengthFilter");
    if (trouble(env)) return;
    jobject builder = (*env)->NewObject(env, builders, (*env)->GetMethodID(env, builders, "<init>", "(Landroid/content/Context;I)V"),
                                        screen, 0x010302D2 /* Theme_DeviceDefault_Light_Dialog_Alert */);
    if (trouble(env)) return;
    // The dialog's own context gives the field the colours of the dialog.
    jobject themed = (*env)->CallObjectMethod(env, builder, (*env)->GetMethodID(env, builders, "getContext", "()Landroid/content/Context;"));
    jobject edit = (*env)->NewObject(env, fields, (*env)->GetMethodID(env, fields, "<init>", "(Landroid/content/Context;)V"), themed);
    if (trouble(env)) return;
    (*env)->CallVoidMethod(env, edit, (*env)->GetMethodID(env, fields, "setSingleLine", "()V"));
    (*env)->CallVoidMethod(env, edit, (*env)->GetMethodID(env, fields, "setInputType", "(I)V"), 0x2001 /* text, words begin large */);
    (*env)->CallVoidMethod(env, edit, (*env)->GetMethodID(env, fields, "setImeOptions", "(I)V"), 0x12000006 /* done; never over the whole screen */);
    jobjectArray limit = (*env)->NewObjectArray(env, 1, filters, (*env)->NewObject(env, lengths, (*env)->GetMethodID(env, lengths, "<init>", "(I)V"), LONGEST));
    (*env)->CallVoidMethod(env, edit, (*env)->GetMethodID(env, fields, "setFilters", "([Landroid/text/InputFilter;)V"), limit);
    (*env)->CallVoidMethod(env, edit, (*env)->GetMethodID(env, fields, "append", "(Ljava/lang/CharSequence;)V"), (*env)->NewStringUTF(env, now));
    if (trouble(env)) return;
    // The question stands inside the empty field: on a phone held sideways the keyboard leaves room for the field and
    // the button only, and a title above them would squeeze the field to nothing.
    (*env)->CallVoidMethod(env, edit, (*env)->GetMethodID(env, fields, "setHint", "(Ljava/lang/CharSequence;)V"), (*env)->NewStringUTF(env, title));
    (*env)->CallObjectMethod(env, builder, (*env)->GetMethodID(env, builders, "setPositiveButton",
                             "(ILandroid/content/DialogInterface$OnClickListener;)Landroid/app/AlertDialog$Builder;"), 0x0104000A /* android.R.string.ok */, NULL);
    jobject made = (*env)->CallObjectMethod(env, builder, (*env)->GetMethodID(env, builders, "create", "()Landroid/app/AlertDialog;"));
    if (trouble(env)) return;
    (*env)->CallVoidMethod(env, made, (*env)->GetMethodID(env, dialogs, "setView", "(Landroid/view/View;IIII)V"), edit, edge, edge / 2, edge, 0);
    jobject window = (*env)->CallObjectMethod(env, made, (*env)->GetMethodID(env, dialogs, "getWindow", "()Landroid/view/Window;"));
    (*env)->CallVoidMethod(env, window, (*env)->GetMethodID(env, windows, "setSoftInputMode", "(I)V"), 5 /* the keyboard is always there */);
    (*env)->CallBooleanMethod(env, edit, (*env)->GetMethodID(env, fields, "requestFocus", "()Z"));
    (*env)->CallVoidMethod(env, made, (*env)->GetMethodID(env, dialogs, "show", "()V"));
    if (trouble(env)) return;
    dialog = (*env)->NewGlobalRef(env, made);
    field = (*env)->NewGlobalRef(env, edit);
}

static int on_note(int file, int events, void *data) {
    uint64_t n;
    char title[sizeof question], now[sizeof text];
    (void)events; (void)data;
    if (read(file, &n, sizeof n) != sizeof n) return 1;
    pthread_mutex_lock(&lock);
    ANativeActivity *a = activity;
    strcpy(title, question);
    strcpy(now, text);
    pthread_mutex_unlock(&lock);
    if (!a || dialog) return 1;
    JNIEnv *env = a->env;
    if ((*env)->PushLocalFrame(env, 64)) { trouble(env); return 1; }
    AConfiguration *phone = AConfiguration_new();
    AConfiguration_fromAssetManager(phone, a->assetManager);
    show(env, a->clazz, title, now, AConfiguration_getDensity(phone) * 20 / 160);
    AConfiguration_delete(phone);
    (*env)->PopLocalFrame(env, NULL);
    if (dialog) look_in_every(100);
    else { __android_log_print(ANDROID_LOG_INFO, "Marrow", "no keyboard"); hand_over(NULL, 1); }
    return 1;
}

static int on_timer(int file, int events, void *data) {
    uint64_t n;
    (void)events; (void)data;
    if (read(file, &n, sizeof n) != sizeof n || !dialog) return 1;
    pthread_mutex_lock(&lock);
    ANativeActivity *a = activity;
    pthread_mutex_unlock(&lock);
    if (!a) { look_in_every(0); return 1; }
    JNIEnv *env = a->env;
    if ((*env)->PushLocalFrame(env, 16)) { trouble(env); return 1; }
    jobject written = (*env)->CallObjectMethod(env, field, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, field), "getText", "()Landroid/text/Editable;"));
    jstring string = written ? (*env)->CallObjectMethod(env, written, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, written), "toString", "()Ljava/lang/String;")) : NULL;
    int open = (*env)->CallBooleanMethod(env, dialog, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, dialog), "isShowing", "()Z"));
    const char *letters = !trouble(env) && string ? (*env)->GetStringUTFChars(env, string, NULL) : NULL;
    hand_over(letters, !open);
    if (letters) (*env)->ReleaseStringUTFChars(env, string, letters);
    if (!open) forget(env);
    (*env)->PopLocalFrame(env, NULL);
    return 1;
}

void typing_open(ANativeActivity *a) {
    pthread_mutex_lock(&lock);
    activity = a;
    pthread_mutex_unlock(&lock);
    if (!home || note >= 0) return;
    note = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    timer = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    ALooper_addFd(home, note, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, on_note, NULL);
    ALooper_addFd(home, timer, ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, on_timer, NULL);
}

// The system waits for the game's thread before it lets the activity go, so nobody uses it after this.
void typing_close(void) {
    pthread_mutex_lock(&lock);
    activity = NULL;
    asked = fresh = over = 0;
    pthread_mutex_unlock(&lock);
}

void typing_ask(const char *wish) {
    uint64_t one = 1;
    const char *line = strchr(wish, '\n');
    size_t length = line ? (size_t)(line - wish) : strlen(wish);
    if (length >= sizeof question) length = sizeof question - 1;
    pthread_mutex_lock(&lock);
    memcpy(question, wish, length);
    question[length] = 0;
    strncpy(text, line ? line + 1 : "", sizeof text - 1);
    asked = 1;
    fresh = over = 0;
    pthread_mutex_unlock(&lock);
    if (note < 0 || write(note, &one, sizeof one) != sizeof one) hand_over(NULL, 1);
}

int typing_news(char *out, size_t size, int *done) {
    pthread_mutex_lock(&lock);
    int news = asked && fresh;
    if (news) {
        strncpy(out, text, size - 1);
        out[size - 1] = 0;
        *done = over;
        if (over) asked = 0;
        fresh = over = 0;
    }
    pthread_mutex_unlock(&lock);
    return news;
}
