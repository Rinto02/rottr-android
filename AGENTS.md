# ROTTR Recompiled — Agent Instructions

**Project name:** ROTTR Recompiled

ROTTR Recompiled is an Android port of *Rise of the Tomb Raider* via recompilation. Experimental; not yet fully booting.

## Naming rule

Always use **ROTTR Recompiled** as the project name in code comments, documentation, app-facing labels, logs, workflow names/descriptions, and future commits where a project name is needed. Never call the project “Rise Recompiled”. Use *Rise of the Tomb Raider* only when referring to the original game title. Do not rename technical identifiers, package IDs, repository paths, or binary names unless a task explicitly requires it.

## Rules for the agent
- Run the `repo-recon` skill first in a new session and keep the results in this file.
- Never add game assets, keys, or copyrighted data to git (see `asset-and-legal-safety`).
- Make small changes, build after each, and report exactly what you ran and what it printed.
- Never claim something works unless you ran it. If you cannot test on a device, say so.
- Prefer fixing root causes over adding workarounds that hide crashes.

## Repo facts (from repo-recon, 2026-12-07)
- Languages: C++17 (runtime/, tools/, tests/), Python 3 (tools/), Kotlin
  (android/src/main/java/com/rottr/android). Build: CMake >= 3.20 + Ninja for the
  host part; Gradle/AGP lives in `android/` for the APK.
- Build command (host): `cmake -S . -B ~/build-host -G Ninja -DCMAKE_BUILD_TYPE=Debug
  && cmake --build ~/build-host -j4 && ctest --test-dir ~/build-host`.
  Build OUTSIDE the repo: this checkout lives on a mount where binaries built in
  `build/` cannot be executed (ctest reports BAD_COMMAND / permission denied).
- Entry point / main loop: guest entry `0x82b00790` (RVA `0x00b00790`, image base
  `0x82000000`); the old `MainActivity`/`NativeBridge` path is gone. The app is
  SDL3's `org.libsdl.app.SDLActivity`, which loads `libmain.so` and calls its
  exported `SDL_main`. There is no boot loop yet (TODO D1).
- Target ABI: `arm64-v8a` only; the app module uses minSdk 28 and targetSdk 36,
  compiled against the highest installed platform (36 here). The ReXGlue runtime itself needs API 28 (`iconv` in bionic) and a Clang >=
  20 NDK (r29 for the cross-build).
- ReXGlue track (Plan R): codegen is complete and the desktop runtime links and
  loads (see `docs/REX_LOG.md`). R5a is done: the Android arm64 cross-build now
  targets Android for real via `android/proot-android-arm64.toolchain.cmake`
  (NDK r29, `arm64-v8a`, `android-28`) plus `patches/rexglue-sdk-android.patch`,
  and `librexbase.so` links for arm64 with bionic-only dependencies in
  `~/rexglue-sdk/out/android-arm64`. R5b is done (build side): every module,
  `libmain.so` (exported `SDL_main`) and the debug APK build for arm64. Still
  open: install and the first device run.
- Graphics backend: the recompiled guest emits a Xenos GPU command stream;
  ReXGlue's `rexgpu` command processor presents it through Vulkan. Do not add a
  host graphics-API translation layer; the runtime is not an emulator.
- Test / run steps: 13 ctest binaries; `XEX=/abs/decrypted_default.xex ctest
  --test-dir ~/build-host` also runs the real-image checks. Decode audit:
  `python3 tools/decode_audit.py <decrypted> --dump ~/build-host/rottr_decode_dump`.
- Build (Plan R, one command): `bash android/setup-proot.sh` applies the SDK
  patch, unpacks the NDK pieces, builds the host tool, cross-builds arm64 and
  runs `bash android/build-apk.sh`. Output: `android/build/rottr-debug.apk`
  (arm64, debug-signed, `MANAGE_EXTERNAL_STORAGE`, game image
  `/storage/emulated/0/ROTTR/rottr.iso`, `title.update_root` empty).
- APK note: Google's SDK build-tools/aapt2 and the NDK are linux-x86_64 only, so
  Gradle's `assembleDebug` cannot run on this arm64 host. A debug APK can still
  be assembled natively: Ubuntu's arm64 `aapt2` (`android-sdk-build-tools`)
  links the manifest, `lib/d8.jar` dexes Kotlin+stdlib, the .so is built with
  Termux `clang++ --target=aarch64-linux-android24`, then `zipalign` +
  `apksigner` with a debug keystore.
- Game files in this checkout: `default.xex`, `decrypted_default.xex` and `Rise/`
  are present locally for testing and are all git-ignored. Never commit them.
- Object format: this repository is **SHA-1** (the normal git format). Do not set
  `init.defaultObjectFormat sha256`. Old SHA-256 copy: `Rinto02/rottr-android-old`
  (to be deleted; everything in it is already merged here).
- Emitter ABI (A7): `void block(PpcContext *x0, uint8_t *membase x1)`, scratch
  x9-x15, ends in `ret`, `ctx->pc` = next guest pc. Check it without a phone:
  `pip install unicorn`, build `rottr_emit_vectors`, then
  `python3 tools/arm64_unicorn_check.py ~/build-host/rottr_emit_vectors 5000`.
  Any change to `arm64_emit.cpp` must keep that at 0 differences.
- There is no VMX128 decoder yet (an empty placeholder was removed); see TODO B3.

## Build rules (mandatory for every agent)

- NEVER build the app or any native code in Termux, proot or on the phone. Do not run `android/setup-proot.sh`,
  cmake, ninja or `android/build-apk.sh` locally, and do not suggest it to the user. The only place the app is built
  is the GitHub Actions workflow "ReXGlue Android APK". A change is built and ready only when that run finishes green
  and the APK is published.
- Local work is limited to reading logs, editing files, small syntax checks (`bash -n`, YAML parse) and git commit/push.
- Batch related fixes into one push so each Actions run tests as much as possible; do not push after every small edit.
- After a push, wait for the run, report its result and the APK release name, then wait for the user's next logs.
