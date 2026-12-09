# ROTTR Recompiled

**ROTTR Recompiled** is a native Android arm64 port of *Rise of the Tomb Raider* built with ReXGlue static recompilation and Android Vulkan.

The original game source code is not required. ReXGlue analyzes the supplied XEX and generates C++ translation units; the Android NDK compiles those into native arm64 libraries. ReXGlue supplies the game runtime and Xenos command processor, using Vulkan directly for Android presentation.

The XEX and generated game-derived sources remain private. The public repository contains the Android app, ReXGlue project configuration, Android SDK patches, and build workflow. The user supplies the game ISO on device; game data is never bundled into the APK.

## Four implementation guides — follow in order

1. [Android build and game artifacts](docs/01-ANDROID-BUILD.md)
2. [Native Android Vulkan](docs/02-NATIVE-VULKAN.md)
3. [ReXGlue game boot](docs/03-REXGLUE-BOOT.md)
4. [First frame through full gameplay](docs/04-GAME-VALIDATION.md)

These four guides are the complete active implementation sequence. Do not use old plans or create a second runtime.

## Build

GitHub Actions workflow: [ReXGlue Android APK](.github/workflows/rexglue-android.yml)

CI checks out this public project and private `Rinto02/ROTTR-PPC`, stages the generated C++ sources, builds for `arm64-v8a`, verifies the APK, and publishes it to the private repository.

Required secret: `ROTTR_PPC_TOKEN`, with Contents read/write access to `Rinto02/ROTTR-PPC`.

The APK is experimental. A green CI build proves compilation and packaging only. Vulkan presentation, game boot, first frame, menu operation, and gameplay require device evidence.

## Game data

Place the user's legally obtained game data at `/storage/emulated/0/ROTTR/rottr.iso`, or select another ISO in the launcher. The base game is the first boot target; title updates are deferred until base-game boot is stable.

## Repository boundaries

- Public: Android app, ReXGlue Android project, SDK patches, build workflow, and these guides.
- Private: XEX, generated C++ translation units, and game-derived native build cache.
- Never commit XEX, ISO, title-update data, keys, generated game code, or game-derived binaries to this public repository.
