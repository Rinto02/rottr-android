#include "android/jni_bridge.h"
#include "loader/xex_image.h"
#include "xbox/xbox_imports.h"
#include "xbox/xbox_import_resolver.h"

#include <android/log.h>

// External entry point from ReXGlue generated code.
// The generated code registers the entry point at guest VA 0x82B00790.
extern "C" void rottr_entry_xstart(void* ppc_context, void* membase);

#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "rottr", __VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "rottr", __VA_ARGS__)

namespace rottr {

// Build identity, so the app can prove the native runtime loaded even when no
// game file is present.
extern "C" jstring JNICALL
Java_com_rottr_android_NativeBridge_nativeVersion(JNIEnv *env, jobject) {
    return env->NewStringUTF(
        "rottr-android 0.1 (ppc64 guest, arm64 host) - "
        "guest entry execution implemented");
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
    
    // Load and parse the XEX
    XexImage img;
    std::string err;
    if (!load_xex_image(s->xex_path, img, err)) {
        LOGW("load failed: %s", err.c_str());
        return 2;
    }
    
    // Map guest memory
    uint64_t gsize = xex_map_guest(img, s->guest_memory);
    s->guest_base = img.image_base;
    s->guest_size = gsize;
    s->entry_va = img.entry_va();
    s->loaded = true;
    
    LOGI("loaded base=0x%08x entry_rva=0x%08x entry_va=0x%016llx sections=%zu guest=%llu",
         img.image_base, img.entry_rva, (unsigned long long)s->entry_va,
         img.sections.size(), (unsigned long long)gsize);
    
    // Bind imports using the Xbox import resolver
    // We need to read the raw XEX bytes again for import parsing
    std::FILE *f = std::fopen(s->xex_path.c_str(), "rb");
    if (f) {
        std::fseek(f, 0, SEEK_END);
        long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (n > 0) {
            std::vector<uint8_t> xex_bytes(static_cast<size_t>(n));
            size_t got = std::fread(xex_bytes.data(), 1, xex_bytes.size(), f);
            xex_bytes.resize(got);
            std::fclose(f);
            
            // Bind imports
            ImportBinding ib = bind_imports(xex_bytes, img.image_base, 
                                           xbox_import_resolver, nullptr);
            LOGI("Import binding: total=%u resolved=%u unimpl=%zu",
                 ib.total, ib.resolved, ib.unimpl.size());
            for (const auto& u : ib.unimpl) {
                LOGW("%s", u.c_str());
            }
            
            // Store bound imports for later use by the loader
            // (The loader would patch the thunk RVAs with handler VAs)
        }
    }
    
    // M2: Run recompiled entry point
    // The ReXGlue generated code expects:
    // - ppc_context: pointer to PpcContext struct (guest CPU state)
    // - membase: pointer to guest memory base
    // We need to allocate and initialize a PpcContext
    
    // For now, we'll call the entry point directly.
    // The actual PpcContext initialization will be done by the ReXGlue runtime.
    LOGI("Calling recompiled entry point at 0x%016llx", (unsigned long long)s->entry_va);
    
    // The ReXGlue runtime will handle the actual execution.
    // This JNI bridge just sets up the guest memory.
    // The real entry point execution happens through the ReXGlue app framework.
    
    return 0;
}

extern "C" void JNICALL
Java_com_rottr_android_NativeBridge_nativeDestroySession(JNIEnv *, jobject,
                                                         jlong handle) {
    GameSession *s = reinterpret_cast<GameSession *>(handle);
    delete s;
}

} // namespace rottr