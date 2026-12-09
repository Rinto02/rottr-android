# 1. Android build and game artifacts

**Goal:** produce a reproducible arm64 APK containing the ReXGlue runtime and statically recompiled game code. This stage does not claim that the game boots.

## Inputs and ownership

The original game source code is not needed. ReXGlue works from the game executable and data:

- Private repository `Rinto02/ROTTR-PPC`: decrypted game XEX and generated ReXGlue C++ source tree.
- Public repository `Rinto02/rottr-android`: Android app, ReXGlue project configuration, SDK patches, and CI.
- Device storage: user's game ISO and later any supported update data.

ReXGlue codegen has already produced the generated C++ translation units. Do not write a replacement decoder, interpreter, or recompiler. Regenerate only when the input executable or codegen configuration intentionally changes.

## Ordered implementation

1. Confirm the public branch and private generated-source revision.
2. Confirm the private XEX matches the generated C++ revision. Never copy either into the public repository.
3. Confirm `android/project/rottr_manifest.toml` points to the private XEX during CI and writes generated files under `generated/decrypted_default`.
4. Confirm the ReXGlue SDK version and Android patches are pinned and reproducibly applied.
5. Build the ReXGlue project with the Android NDK for `arm64-v8a` and the project's verified minimum Android API.
6. Reuse the private native-library cache only when its fingerprint matches the generated source tree, SDK revision, Android project, patches, compiler, and ABI settings.
7. Package native libraries and SDL3 Android activity into the APK. Verify ABI, signature, alignment, and required libraries.
8. Publish the APK and generated native cache only to the private repository's release channel.

## Game files on device

The base-game ISO is selected in the launcher or placed at `/storage/emulated/0/ROTTR/rottr.iso`. Do not bundle the ISO, XEX, title update, or other game data in the APK. Keep first boot base-game-only; title-update support is later.

## Acceptance evidence

- CI checks out private generated source and XEX.
- ReXGlue Android native build succeeds for `arm64-v8a`.
- APK verification succeeds and the APK contains `libmain.so` plus required ReXGlue/SDL3 libraries.
- Private cache validation proves a hit before claiming native compilation was skipped.

An APK build is only a packaging milestone. Continue to Guide 2 for device-side Vulkan proof.
