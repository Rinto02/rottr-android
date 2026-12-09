# Android boot status and next steps

Single source of truth for getting the recompiled game to boot on the phone.
Update this file every time a log changes the picture.

## How the build works (do not change without reason)

- GitHub Actions workflow `.github/workflows/rexglue-android.yml` builds in the container
  `ghcr.io/rinto02/rottr-android-builder` (x86_64, NDK r29, clang-20, preloaded ReXGlue SDK v0.13.1).
- `android/setup-proot.sh` does the native build. It applies `patches/rexglue-sdk-android.patch`
  (already in the image) and then `patches/rexglue-sdk-android-surface.patch` (applied by the script).
  New SDK fixes go in a NEW delta patch applied the same way, so the image never needs rebuilding.
- ccache is saved to the Actions cache (even on failure), so only changed files recompile.
  Prebuilt libraries are reused when the fingerprint matches (generated PPC tree, SDK, native build files).
  App-only changes (Java, `android/src/main/res`, manifest) only repackage the APK.
- Java/res changes: `android/src/main/java/com/rottr/android/*`, `android/src/main/res/*`, built by `android/build-apk.sh`.
- Launcher options are written to `files/rottr.toml` (read by the SDK as `{app.root}/rottr.toml`).
- Never commit game files (XEX, ISO, TU, keys), `*.so`, `*.apk`.

## Log files on the phone

- `/storage/emulated/0/ROTTR/rottr_log.txt` - SDK log (needs "All files access").
- `/storage/emulated/0/Download/rottr_crash_log.txt` - previous exit reason, native crash text, app logcat, library load results.
  Open the game twice after a crash; the second launch writes the first one's exit reason.

## Boot progress (newest first)

| Stage | Status |
|---|---|
| APK installs on HyperOS | done (CI-built APK) |
| Launcher UI, icon, options | done |
| SDK modules load (all 19 libs) | done |
| SDL window + Vulkan instance (VK_KHR_android_surface) | done (surface patch) |
| Vulkan device Adreno 825, swapchain 2772x1280 | done (seen in log) |
| Guest memory: reserve 4 GB address space | FIXED in main.cpp (calls `rex::memory::AndroidInitialize()` and `rex::platform::AndroidInitialize()`); verify in next log |
| Guest fiber state race (Android backend) | FIXED in `patches/rexglue-sdk-android-fiber.patch`; verify in next log |
| Private native cache hit (Milestone 1) | pending: a no-native-change run must restore all 19 Android `.so` libraries and skip the native build |
| Load XEX, mount ISO as `game:` | not reached yet |
| Kernel/XAM imports, threads, first guest code | not reached yet |
| First frame from the game | not reached yet |
| Title update (TU3, default.xexp) | later (P1) |

## Known source-level facts (not yet seen in a device log)

- The XEX import table has exactly two libraries: `xboxkrnl.exe` (311 function slots) and
  `xam.xex` (230). ReXGlue v0.13.1 provides both, plus `xbdm`; there are no unknown import
  libraries to stub.
- The other library names sometimes seen in the header (XAPILIB, XNET, XONLINE, ...) are
  **static-link metadata**, not imports. Their code is linked into the guest image and is already
  part of the recompiled program.
- Graphics is the Xenos command stream: the recompiled guest emits it, ReXGlue's `rexgpu`
  command processor consumes it, and Vulkan presents it on the Android surface. There is no host
  graphics-API translation layer.

## Known facts from logs

- GPU: Adreno 825, Vulkan 1.3.284, `dynamicRendering`, `nullDescriptor`, `customBorderColors` available.
- Screen reports 2772x1280 landscape. The Xbox video mode comes from `ui.video_mode_width/height` (launcher option).
- `gamecontrollerdb.txt` missing is only a warning.
- The game image is `/storage/emulated/0/ROTTR/rottr.iso` (base game, title 53510823 media 0A657B25, unpatched).

## Per-iteration procedure

1. Read the newest `rottr_log.txt` and `rottr_crash_log.txt` (error lines are marked `E`; the last `E` line is the blocker).
2. Find the cause in the SDK source (`/opt/rexglue-sdk` in the container; docs under `docs/site/pages`).
3. Fix in this repo: project code (`android/project/main.cpp`, `src/rottr_hooks.cpp`), a new delta patch in `patches/`, or Java/res.
4. Commit, push, wait for the workflow, install the APK, run, collect logs, update the table above.

## Build rules (mandatory for every agent)

- NEVER build the app or any native code in Termux, proot or on the phone. Do not run `android/setup-proot.sh`,
  cmake, ninja or `android/build-apk.sh` locally, and do not suggest it to the user. The only place the app is built
  is the GitHub Actions workflow "ReXGlue Android APK". A change is built and ready only when that run finishes green
  and the APK is published.
- Local work is limited to reading logs, editing files, small syntax checks (`bash -n`, YAML parse) and git commit/push.
- Batch related fixes into one push so each Actions run tests as much as possible; do not push after every small edit.
- After a push, wait for the run, report its result and the APK release name, then wait for the user's next logs.
