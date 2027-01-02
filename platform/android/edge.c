// SPDX-License-Identifier: MPL-2.0
// A window that fills the whole screen also lies under the camera hole. Only the window knows where that is.
#include "edge.h"
#include <android/api-level.h>
#include <jni.h>

// Only some games have it.
__attribute__((weak)) void engine_margin(void *scene, float side);

void edge_scene(void *scene, float side) { if (engine_margin) engine_margin(scene, side); }

static jobject get(JNIEnv *env, jobject from, const char *what, const char *type) {
    if (!from) return NULL;
    jmethodID call = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, from), what, type);
    jobject got = call ? (*env)->CallObjectMethod(env, from, call) : NULL;
    return (*env)->ExceptionCheck(env) ? NULL : got;
}

static int side(JNIEnv *env, jobject hole, const char *what) {
    jmethodID call = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, hole), what, "()I");
    return call ? (*env)->CallIntMethod(env, hole, call) : 0;
}

int edge_pixels(ANativeActivity *a) {
    JNIEnv *env;
    if (!engine_margin || android_get_device_api_level() < 28 || (*a->vm)->AttachCurrentThread(a->vm, &env, NULL) != JNI_OK) return 0;
    int most = 0;
    if (!(*env)->PushLocalFrame(env, 16)) {
        jobject window = get(env, a->clazz, "getWindow", "()Landroid/view/Window;");
        jobject view = get(env, window, "getDecorView", "()Landroid/view/View;");
        jobject all = get(env, view, "getRootWindowInsets", "()Landroid/view/WindowInsets;");
        jobject hole = get(env, all, "getDisplayCutout", "()Landroid/view/DisplayCutout;");
        if (hole) {
            int left = side(env, hole, "getSafeInsetLeft"), right = side(env, hole, "getSafeInsetRight");
            most = left > right ? left : right;
        }
        (*env)->PopLocalFrame(env, NULL);
    }
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); most = 0; }
    (*a->vm)->DetachCurrentThread(a->vm);
    return most;
}
