# Plan R: real static port with ReXGlue (decided 2026-12-07)

Goal: no interpreter, no hybrid. ReXGlue recompiles the decrypted XEX ahead of
time into C++; we compile that C++ for Android arm64 and port ReXGlue's runtime
to Android.

Facts checked in the ReXGlue SDK docs/source (`rexglue/rexglue-sdk`, 2026-12-05):
- `rexglue init` + `rexglue codegen` turn a XEX into C++ (function discovery from
  `.pdata`, VMX128 via simde, jump tables as `switch`).
- Its CI builds Linux **arm64**, so the codegen tool should build in the proot
  Ubuntu. Docs say Clang 18+ (20 recommended), CMake 3.25+, Ninja.
- Its runtime is a desktop one: HLE kernel/XAM, the **Xenos GPU command
  processor** (PM4 command stream -> Vulkan or D3D12), SDL3 audio, GTK/SDL
  window. **No Android support exists.** ReXGlue consumes the Xenos command
  stream directly; there is no host graphics-API translation layer.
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

## R5a. Android cross-build inside proot (status 2026-12-08, phone)

Proven on the phone (proot Ubuntu arm64, clang-20 20.1.8, PATH must not contain
Termux dirs): SDK v0.13.1 + `patches/rexglue-sdk-android.patch` applied; host
`rexglue` built (`~/rexglue-sdk/out/linux-arm64/Release/rexglue`); `init` +
`codegen` of `decrypted_default.xex` gave 207 `rottr_recomp.N.cpp`, 218 MB,
14.8 s, same as the laptop run.

Problem found: `android/proot-android-arm64.toolchain.cmake` makes CMake think
the target is **Linux** (`CMAKE_SYSTEM_NAME Linux`). The configure "succeeds" but
SDL3 then builds Linux backends (X11/Wayland, host pkg-config libs from
`/usr/lib/aarch64-linux-gnu`). That is wrong for an Android library. The target
must be **Android** (`CMAKE_SYSTEM_NAME Android`, `ANDROID` set by CMake itself).

Task for the agent (iterate on the toolchain; the user cannot debug cmake):
1. Unzip more of the NDK into `~/ndk` (the zip is `~/downloads/android-ndk-r29-linux.zip`):
   `build/cmake/*`, `build/core/*`, `source.properties`, `meta/*` (not the x86 binaries).
2. Make a wrapper toolchain that sets `ANDROID_ABI=arm64-v8a ANDROID_PLATFORM=android-28
   ANDROID_STL=c++_static`, the compilers to `/usr/bin/clang-20`/`clang++-20`,
   `CMAKE_AR/RANLIB/STRIP` to `/usr/bin/llvm-*-20`, and then includes the NDK's
   `build/cmake/android.toolchain.cmake`. Do not run any x86 NDK binary.
3. Pass `-nostdinc++ -isystem <ndk>/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include/c++/v1`
   (proot's own libc++ headers use another `__config_site`/namespace) and make sure
   the Android builtins/unwind/atomic libs are found (see the current file).
4. Fallback if 1-3 fail: `apt install qemu-user-static binfmt-support` and use the
   NDK's own x86 clang under qemu-user (slow).

Done when (paste the output):
- the SDL3 summary of the configure says `Platform: Android` and lists no Wayland/X11/pipewire;
- `grep -c aarch64-linux-gnu ~/rottr-rex/out/build/android-arm64/build.ninja` prints 0;
- `ninja rexbase` makes `librexbase.so` and `readelf -d` on it lists only bionic libs
  (`libc.so libm.so libdl.so liblog.so`), not `libc.so.6`/`libstdc++.so.6`.

**Done 2026-12-08** in proot (see `docs/REX_LOG.md`, R5a): SDL3 reports
`Platform: Android-1` with ALSA/PipeWire/PulseAudio/Wayland/X11 all OFF; the
glibc-path count is 0; `ninja rexbase` links `librexbase.so` (ELF64 AArch64,
NEEDED `libdl.so liblog.so libm.so libc.so`). `android/proot-android-arm64.toolchain.cmake`
is the wrapper toolchain (targets Android through the NDK's own toolchain, with
the NDK `bin` directory symlinked to the proot's clang-20). Four further SDK
fixes went into `patches/rexglue-sdk-android.patch`: no X11/wayland pkg-config
on Android, `REX_PLATFORM=android-arm64` and a separate `out/android-arm64`
output dir, `renameat2` via syscall, and `REXGLUE_HOST_TOOL` so a cross build
runs the host codegen tool instead of its own bionic `rexglue`.

## R5b. First run on the phone (2026-12-08) and the APK

Proven on the phone (Termux, not proot, files copied to `~/rr`):
`LD_LIBRARY_PATH=$PWD ./rottr --help` loads all 12 SDK modules (rexfilesystem,
rexhid, rexapu, rexui, rexgpu, rexxam, rexxbdm, rexkernel, rexapu-sdl3,
rexhid-sdl3, rexui-sdl3, rexgpu-xenos-vulkan), raises the file limit, then stops:
`SDL: failed to init events subsystem: Application didn't initialize properly, did
you include SDL_main.h`. That is expected: SDL on Android must be started by its
Java activity, not by a plain executable. So the Android build links and starts;
it has NOT run any game code.

Next, for the agent (proot, then APK build):
1. Build the game program as a shared library `libmain.so` that exports `SDL_main`
   (include `<SDL3/SDL_main.h>` in the file that defines `main`; on Android build
   the `rottr` target as SHARED/MODULE named `main`), linked against `libSDL3.so`
   and the `librex*.so`. Done when `readelf -d libmain.so` lists only those and
   bionic libs and `nm -D libmain.so | grep SDL_main` shows the symbol.
2. APK: use SDL3's own Java glue (`thirdparty/sdl3/android-project`: `SDLActivity`,
   `SDLSurface`, ...) as the Activity; replace the old `NativeBridge`/`MainActivity`
   (they load `rottr_android`, which no longer exists). Package all `.so` into
   `jniLibs/arm64-v8a/` (local only, never commit). minSdk 28.
3. Game files: the program needs the game root folder. Use
   `/storage/emulated/0/ROTTR/` with `MANAGE_EXTERNAL_STORAGE` (all-files access) or
   an app-private folder the user fills with a file manager; log the path it uses.
   The folder holds `default.xex` (the original, not the decrypted file, if the SDK
   needs it - check the log) and the game data. Never bundle game files in the APK.
4. Build the APK locally (Termux has gradle/aapt2) or with CI using the `.so` files
   as an uploaded artifact; never commit `.so` or game data.

Done when: the APK installs, opens a window, and the app log shows the SDK
starting and the first game log lines. Report the log. Nothing boots until then.

### Game file locations on the phone (decided 2026-12-08)

The user keeps the game on shared storage:
- `/storage/emulated/0/ROTTR/rottr.iso` (7.30 GB, GDFX disc image) -> `title.game_root`
  (the app picks the first `*.iso` in `/storage/emulated/0/ROTTR/` if `rottr.iso` is absent).
- `/storage/emulated/0/ROTTR/tu00000003_00000000` (656 MB, one file) is the title
  update package. `title.update_root` is documented as a FOLDER, so extract it once:
  `rexglue vfs dump /storage/emulated/0/ROTTR/tu00000003_00000000 /storage/emulated/0/ROTTR/update`
  and set `title.update_root=/storage/emulated/0/ROTTR/update`. If `vfs dump` rejects
  the file, report its exact message; do not guess.
- The app needs all-files access (`MANAGE_EXTERNAL_STORAGE`) to read `/storage/emulated/0/ROTTR/`.
- Before the APK: prove the SDK can read the ISO in proot (shared storage is
  `/sdcard` or `/storage/emulated/0` there if bound; else copy a test):
  `rexgluerd vfs dump /storage/emulated/0/ROTTR/rottr.iso ~/iso-test` must print the
  container type (GDFX), node count and total size. Report that output.
- Never copy these files into the repo or the APK. The repo `.gitignore` already ignores them.

### Base game vs title update (checked 2026-12-08 with `tools/xex_info.py`)

- ISO `default.xex`: title 53510823, media 0A657B25, version 0.0.0.3 (base 0.0.0.3).
  The user's `decrypted_default.xex` has the same ids/version: it is the **unpatched
  base executable**. The recompiled C++ is therefore the base game.
- TU3 (`update/default.xexp`, 2.4 MB): `module_flags=0x50` = a delta patch (no
  execution-info header; only optional headers 0x3ff and 0x5ff). `rexglue codegen`
  reads a single XEX; its docs have no option to apply an XEXP. The SDK *runtime*
  can apply one (`XEXImage::ApplyHeaderDelta`, `LZXApplyDelta`).
- Decision: **first boot uses the base game only** (leave `title.update_root` empty).
  Do not mount `/storage/emulated/0/ROTTR/update` until the base game boots.
- Later task P1 (only after the base game boots): produce the patched executable
  (apply `default.xexp` to `default.xex` using the SDK's patch code, write the
  result), recompile that, and mount the update folder. Report the SDK functions
  used and the new function count before any claim.

**Done 2026-12-08 (build side):** `libmain.so` links for arm64-v8a with an
exported `SDL_main` and only SDL3/ReXGlue/bionic dependencies
(`docs/REX_LOG.md`, R5b). The APK is SDL3's `SDLActivity` plus the 18 arm64
libraries, minSdk 28, `MANAGE_EXTERNAL_STORAGE`; the game root is
`/storage/emulated/0/ROTTR/rottr.iso` and `title.update_root` stays empty. Built
by `bash android/build-apk.sh` (and end-to-end by `bash android/setup-proot.sh`)
to `android/build/rottr-debug.apk`, 76,470,045 bytes, signed with the debug key.
Device install/run (window, Vulkan, first game log) is still unverified.
