package com.rottr.android

/**
 * JNI boundary to the native recompiled game. Keep method names in sync with
 * runtime/src/android/jni_bridge.cpp (Java_com_rottr_android_NativeBridge_*).
 */
object NativeBridge {
    init { System.loadLibrary("rottr_android") }

    /**
     * Build identity of the native runtime. Calling it proves the .so loaded,
     * even when no game file is present.
     */
    external fun nativeVersion(): String

    /** Returns an opaque session handle (jlong) for the given decrypted XEX. */
    external fun nativeCreateSession(xexPath: String): Long

    /** Runs the session. 0 = loaded ok, non-zero = milestone/error code. */
    external fun nativeRunSession(handle: Long): Int

    external fun nativeDestroySession(handle: Long)
}
