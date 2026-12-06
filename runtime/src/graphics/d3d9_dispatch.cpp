#include "graphics/d3d9_dispatch.h"

#include <android/log.h>
#include <dlfcn.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "rottr-d3d9", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "rottr-d3d9", __VA_ARGS__)

namespace rottr {

namespace {
// Handle to DXVK's libd3d9.so, loaded lazily.
void *g_d3d9 = nullptr;

void *load_d3d9() {
    if (!g_d3d9)
        g_d3d9 = dlopen("libdxvk_d3d9.so", RTLD_NOW);
    if (!g_d3d9)
        LOGW("dlopen libdxvk_d3d9.so failed: %s", dlerror());
    return g_d3d9;
}
} // namespace

uint64_t rottr_direct3d_create9(uint32_t sdk_version) {
    void *h = load_d3d9();
    if (!h)
        return 0;
    using Fn = uint64_t (*)(uint32_t);
    Fn fn = reinterpret_cast<Fn>(dlsym(h, "Direct3DCreate9"));
    if (!fn) {
        LOGW("Direct3DCreate9 not found");
        return 0;
    }
    uint64_t d = fn(sdk_version);
    LOGI("Direct3DCreate9(%u) -> %p", sdk_version, (void *)d);
    return d;
}

uint32_t rottr_create_device(uint64_t d3d9, uint32_t adapter, uint32_t flags,
                             uint64_t present_params, uint64_t out_device) {
    if (!d3d9) {
        LOGW("CreateDevice on null IDirect3D9");
        return D3DERR_NOTAVAILABLE;
    }
    // The real path calls the COM vtable slot 16 (CreateDevice) through the
    // DXVK proxy. The thunk layer (com_proxy) fills this in; until then we log
    // UNIMPL rather than fake success.
    LOGW("UNIMPL IDirect3D9::CreateDevice (com_proxy pending)");
    return D3DERR_NOTAVAILABLE;
}

} // namespace rottr