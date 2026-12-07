# Plan R: real static port with ReXGlue (decided 2026-12-07)

Goal: no interpreter, no hybrid. ReXGlue recompiles the decrypted XEX ahead of
time into C++; we compile that C++ for Android arm64 and port ReXGlue's runtime
to Android.

Facts checked in the ReXGlue SDK docs/source (`rexglue/rexglue-sdk`, 2026-12-05):
- `rexglue init` + `rexglue codegen` turn a XEX into C++ (function discovery from
  `.pdata`, VMX128 via simde, jump tables as `switch`).
- Its CI builds Linux **arm64**, so the codegen tool should build in the proot
  Ubuntu. Docs say Clang 18+ (20 recommended), CMake 3.25+, Ninja.
- Its runtime is a desktop one: HLE kernel/XAM, **Xenos GPU emulation** (PM4
  command stream -> Vulkan or D3D12), SDL3 audio, GTK/SDL window. **No Android
  support exists.** Our DXVK/D3D9 plan does not apply: ReXGlue translates the
  Xenos command stream, not D3D9 calls.
- The SDK is early development; its API may change.

What we still have to do ourselves (the real size of the job):
1. Android windowing/input through SDL3's Android backend; no GTK.
2. Vulkan presentation on Android for ReXGlue's Vulkan driver.
3. Guest memory: reserve a 4 GiB address range (`mmap`), storage paths in app dirs.
4. Compile the generated C++ with the NDK (very large; expect long builds, split
   into many files, build in CI, not on the phone).
5. Performance on a mobile GPU/CPU. Unknown until it runs.
6. Game-specific fixes found at boot (hooks in `*_hooks.cpp`).

## Steps (agent works top to bottom, reports proof)

R1. In proot: `git clone --recursive https://github.com/rexglue/rexglue-sdk.git`,
    install Clang >= 18 (`apt install clang lld cmake ninja-build libgtk-3-dev
    libx11-xcb-dev libxss-dev libwayland-dev libwayland-bin wayland-protocols
    libxkbcommon-dev libdecor-0-dev libasound2-dev libpulse-dev
    libpipewire-0.3-dev`), `cmake --preset linux-arm64`, build only the
    `rexglue` target. Done when: `rexglue --help` runs. Report errors verbatim.
R2. `rexglue init --project-name rottr --xex-path <decrypted_default.xex> --project-root ~/rottr-rex`.
    (If it rejects the file, try the original `default.xex` with its key.) Done
    when the manifest exists. Never commit it: it contains game paths.
R3. `rexglue codegen` on it. Done when it writes C++ and prints the function
    count. Record function count, time, output size, and every analysis warning
    in `docs/REX_LOG.md`. Output stays local (git-ignored). **Done 2026-12-08.**
R4. Build the generated project on the host (desktop runtime). Done when it
    links. Running it needs a GPU; on the phone this stops at Vulkan.
    **Done 2026-12-08:** links and loads its modules on x86_64 (GPU-less).
R5. Android port of the runtime (items 1-3 above), then NDK build in CI, then
    first phone log. Details after R1-R4 show what the generated code needs.
    **In progress 2026-12-08:** `arm64-v8a` configures at API 28 with NDK r29
    after the fixes in `patches/rexglue-sdk-android.patch`; `librexbase.so`
    links; the build was stopped at 82/294 steps. No APK, nothing on device.

Our own decoder/emitter work (A1-A7, B) stays as tests and tools; it is no longer
on the critical path. Sections C-E of `TODO.md` are replaced by R1-R5 until R3 works.
