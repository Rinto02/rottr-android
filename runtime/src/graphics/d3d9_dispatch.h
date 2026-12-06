// d3d9_dispatch.h - DirectX 9 (D3D9LTCG) -> DXVK d3d9 dispatch.
//
// The game imports D3D9LTCG. These host functions mirror the D3D9 COM surface
// the game reaches; each forwards to DXVK's libd3d9.so. Unimplemented methods
// log UNIMPL and return a documented failure (no fake success). Android-only.
#pragma once

#include <cstdint>

namespace rottr {

// D3D9 error codes.
constexpr uint32_t D3D_OK = 0;
constexpr uint32_t D3DERR_NOTAVAILABLE = 0x80070490u;
constexpr uint32_t D3DERR_OUTOFVIDEOMEMORY = 0x8876017Cu;

// Direct3DCreate9(UINT SDKVersion) -> IDirect3D9* (guest proxy).
// Returns 0 on failure (logged).
uint64_t rottr_direct3d_create9(uint32_t sdk_version);

// IDirect3D9::CreateDevice(...) -> HRESULT. Forwards to DXVK d3d9.
uint32_t rottr_create_device(uint64_t d3d9, uint32_t adapter, uint32_t flags,
                             uint64_t present_params, uint64_t out_device);

} // namespace rottr