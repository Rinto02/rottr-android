# 1. Android build and game artifacts

**Goal:** produce a reproducible arm64-v8a APK containing the ReXGlue runtime and the game's statically recompiled native code. This step ends at a verified APK; it does not claim the game boots.

## Required inputs and repository boundaries

The original game source code is not required.

- Public repository `Rinto02/rottr-android`: Android launcher/activity, ReXGlue project configuration, Android SDK patches, cross-toolchain, APK packager and CI workflow.
- Private repository `Rinto02/ROTTR-PPC`: `decrypted_default.xex` and the complete generated C++ output under `rottr-rex/generated/decrypted_default/`.
- Device: user's legally obtained base-game ISO. The ISO is not part of either build input and is never bundled in the APK.
- ReXGlue SDK: pinned to v0.13.1 in the current builder image. Android-specific SDK patches are applied by the build script.

Do not regenerate PPC C++ during an ordinary APK build. The generated files are already present in the private repository. ReXGlue's CMake codegen target consumes the staged generated output and should leave it unchanged when its stamp and inputs match.

## Step-by-step build

1. **Check repository revisions.** Confirm the public branch is the intended commit and the private generated-source tree is present. The workflow checks out both repositories independently. Never copy XEX or generated C++ into the public Git tree.
2. **Stage the private generated output.** CI copies `private-source/rottr-rex/generated/decrypted_default` to `android/project/generated/decrypted_default`. This directory is ignored by Git because it contains game-derived code.
3. **Validate the manifest.** `android/project/rottr_manifest.toml` must contain:
   - `[project].name = "rottr"`
   - `[project].game_root = "../../private-source"`
   - `[entrypoint].file_path = "../../private-source/decrypted_default.xex"`
   - `[entrypoint].out_directory_path = "generated/decrypted_default"`
   Paths are relative to `android/project/rottr_manifest.toml`. CI verifies that both the XEX and generated code exist before invoking CMake.
4. **Verify the pinned toolchain.** The builder image supplies Clang 20, CMake 3.25+, Ninja, Java 17, Android SDK platform/build-tools 36, Android NDK r29, the ReXGlue v0.13.1 SDK and its host codegen tool. The Android target is `arm64-v8a`, API 28, Release.
5. **Apply Android SDK integration patches.** `android/setup-proot.sh` verifies the pre-applied Android platform patch, then applies the Android Vulkan-surface and fiber fixes once. It must not copy the project into a legacy `src/` tree; `android/project` is the source project.
6. **Configure and build.** CMake configures `android/project` with `android/proot-android-arm64.toolchain.cmake`, `REXSDK_DIR`, and the private generated output. Ninja builds `libmain.so` and the ReXGlue runtime/driver modules for Android arm64.
7. **Use caches safely.** The GitHub Actions ccache accelerates compilation of unchanged translation units. The private prebuilt-library release cache is accepted only when its fingerprint matches the generated-source tree, SDK revision, Android CMake/main/manifest, patches, setup/toolchain scripts, compiler, NDK, ABI and API. A cache hit must validate all 23 expected shared libraries, including non-empty `libmain.so` and libadrenotools’ four hook libraries (`libhook_impl.so`, `libmain_hook.so`, `libfile_redirect_hook.so`, `libgsl_alloc_hook.so`). A miss performs the native build and saves a new private cache. Never report a cache hit unless the workflow says so.
8. **Package the APK.** `android/build-apk.sh` compiles Android resources and Java/SDL activity, copies the arm64 native libraries, stores `resources.arsc` uncompressed, zip-aligns and signs the APK. The output is `android/build/rottr-debug.apk`.
9. **Verify and publish.** CI checks APK signature, zip alignment, resource-table storage and `lib/arm64-v8a/libmain.so`, then publishes the APK and game-derived native cache only to private `Rinto02/ROTTR-PPC` releases.

## Local build invocation

With the pinned SDK, Android NDK, host ReXGlue tool, private XEX checkout and generated source tree available:

```bash
export REXSDK_DIR=/path/to/rexglue-sdk-v0.13.1
export NDK_ROOT=/path/to/android-ndk-r29
export ROTTR_PROJECT="$PWD/android/project"
export ROTTR_XEX=/path/to/private-source/decrypted_default.xex
export ROTTR_NATIVE_BUILD="$ROTTR_PROJECT/out/build/android-arm64"
bash android/setup-proot.sh
```

The script fails early with a specific missing-input message if the manifest, XEX, generated CMake source list, generated entry header, SDK patch state or toolchain is incomplete.

## Game files on device

The launcher expects the base-game ISO at `/storage/emulated/0/ROTTR/rottr.iso`, or an ISO selected through the file picker. The app must have the required storage access. The ISO is opened at runtime; it is not copied into the APK or checked into Git.

Keep first boot base-game-only. Do not add title updates until the base game has repeatable boot and menu operation.

## Step 1 acceptance checklist

- [ ] Public and private repository checkouts both succeed.
- [ ] Private XEX exists and the generated source tree is staged.
- [ ] `sources.cmake` and `rottr_init.h` exist in the staged generated folder.
- [ ] Manifest paths resolve to the private XEX and the staged generated output.
- [ ] SDK v0.13.1, Android patches, Clang 20, NDK r29 and API 28 are verified.
- [ ] CMake configure and complete Ninja native build pass.
- [ ] All 19 required arm64 shared libraries exist and are non-empty.
- [ ] APK packages SDL activity, `libmain.so` and all required native libraries.
- [ ] APK signature and zip alignment checks pass.
- [ ] APK is published only to the private release.

**Not proof of game operation:** a successful native build or APK package does not prove Android Vulkan presentation or game boot. Those are Guides 2 and 3.
