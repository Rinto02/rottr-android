// jni_bridge.h - JNI entry points for the Android app.
//
// The Kotlin/Java layer calls these to start a game session: load the decrypted
// XEX, map guest memory, and run the recompiled entry. This is the Android-only
// boundary; it is not compiled by the host test build.
#pragma once

#include <jni.h>
#include <string>
#include <vector>

namespace rottr {

// Opaque session handle returned to Java.
struct GameSession {
    std::string xex_path;
    bool loaded = false;
    std::vector<uint8_t> guest_memory;
    uint64_t guest_base = 0;
    uint64_t guest_size = 0;
    uint64_t entry_va = 0;
};

// JNI: nativeVersion() -> build identity string (proves the .so loaded)
extern "C" jstring JNICALL
Java_com_rottr_android_NativeBridge_nativeVersion(JNIEnv *env, jobject);

// JNI: nativeCreateSession(xexPath) -> jlong (pointer to GameSession)
extern "C" jlong JNICALL
Java_com_rottr_android_NativeBridge_nativeCreateSession(JNIEnv *env,
                                                        jobject, jstring path);

// JNI: nativeRunSession(handle) -> int (0 ok, non-zero milestone/err)
extern "C" jint JNICALL
Java_com_rottr_android_NativeBridge_nativeRunSession(JNIEnv *, jobject, jlong);

// JNI: nativeDestroySession(handle)
extern "C" void JNICALL
Java_com_rottr_android_NativeBridge_nativeDestroySession(JNIEnv *, jobject,
                                                         jlong);

} // namespace rottr