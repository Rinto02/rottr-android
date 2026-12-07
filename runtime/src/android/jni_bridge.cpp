#include "android/jni_bridge.h"
#include "loader/xex_image.h"

#include <android/log.h>

#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "rottr", __VA_ARGS__)

namespace rottr {

// Build identity, so the app can prove the native runtime loaded even when no
// game file is present.
extern "C" jstring JNICALL
Java_com_rottr_android_NativeBridge_nativeVersion(JNIEnv *env, jobject) {
    return env->NewStringUTF(
        "rottr-android 0.1 (ppc64 guest, arm64 host) - "
        "loader only, the guest is not executed yet");
}

extern "C" jlong JNICALL
Java_com_rottr_android_NativeBridge_nativeCreateSession(JNIEnv *env, jobject,
                                                        jstring path) {
    const char *p = env->GetStringUTFChars(path, nullptr);
    GameSession *s = new GameSession();
    s->xex_path = p ? p : "";
    env->ReleaseStringUTFChars(path, p);
    LOGW("createSession %s", s->xex_path.c_str());
    return reinterpret_cast<jlong>(s);
}

extern "C" jint JNICALL
Java_com_rottr_android_NativeBridge_nativeRunSession(JNIEnv *, jobject,
                                                     jlong handle) {
    GameSession *s = reinterpret_cast<GameSession *>(handle);
    if (!s) return 1;
    XexImage img;
    std::string err;
    if (!load_xex_image(s->xex_path, img, err)) {
        LOGW("load failed: %s", err.c_str());
        return 2;
    }
    std::vector<uint8_t> guest;
    uint64_t gsize = xex_map_guest(img, guest);
    s->loaded = true;
    LOGW("loaded base=%08x entry=%08x sections=%zu guest=%llu",
         img.image_base, img.entry_rva, img.sections.size(),
         (unsigned long long)gsize);
    // M2: run recompiled entry here once the full pipeline is linked in.
    return 0;
}

extern "C" void JNICALL
Java_com_rottr_android_NativeBridge_nativeDestroySession(JNIEnv *, jobject,
                                                         jlong handle) {
    GameSession *s = reinterpret_cast<GameSession *>(handle);
    delete s;
}

} // namespace rottr