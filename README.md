# ROTTR Recompiled

**ROTTR Recompiled** is an Android-native recompilation project for *Rise of the Tomb Raider* (2015, `default.xex`, original PE `IntermediateTR2.exe`), targeting **Android arm64**.

This is **not** an emulator and **not** a dynamic binary translator. The current implementation uses ReXGlue to recompile and run the game's generated code on Android.

See [docs/ANDROID_COMPLETION_ROADMAP.md](docs/ANDROID_COMPLETION_ROADMAP.md) for the current completion roadmap and [docs/REXGLUE_PLAN.md](docs/REXGLUE_PLAN.md) for the active ReXGlue implementation plan.

## Project naming

The project name and Android app display name are **ROTTR Recompiled**. Use this exact name in new documentation, user-facing labels, logs, and project references. The original game title, *Rise of the Tomb Raider*, is used only when referring to the game itself. Do not use “Rise Recompiled” as the project name.

## Android build

The ReXGlue Android build is in `.github/workflows/rexglue-android.yml`. It runs manually from **Actions -> ReXGlue Android APK -> Run workflow** on an ARM64 GitHub-hosted runner, using the Android project in this public repository and generated C++/XEX from the private `Rinto02/ROTTR-PPC` repository.

The workflow reads private generated sources and XEX, builds the arm64-v8a libraries and APK, then uploads the APK as a prerelease asset in the private repository. Game-derived binaries are not published in this public repository.

The APK is experimental. Device installation, Vulkan presentation, and game boot require runtime verification. The app expects the user's game image at `/storage/emulated/0/ROTTR/rottr.iso`; no game data is bundled in the APK.

## Legal

No game files, keys, or copyrighted assets are committed. Users must supply their own game files. This repository contains project code and build configuration only.
