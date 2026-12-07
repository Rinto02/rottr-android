---
name: android-native-build
description: Use when building, configuring the NDK/CMake/Gradle toolchain, fixing compile or link errors, or adding native source files for Android.
---

# Android native build

## Detect first
- Read `app/build.gradle*` for `ndkVersion`, `abiFilters`, `externalNativeBuild`, `cmake { arguments }`, `minSdk`, `compileSdk`.
- Read the top-level `CMakeLists.txt` for C++ standard, flags, and library targets.

## Build commands (adapt to what the repo uses)
- Debug APK: `./gradlew assembleDebug`
- Native only: `./gradlew externalNativeBuildDebug`
- Verbose errors: `./gradlew assembleDebug --stacktrace --info 2>&1 | tail -200`
- Install and run: `adb install -r app/build/outputs/apk/debug/*.apk`

## Rules
- Target arm64-v8a unless the repo says otherwise.
- Do not bump NDK, AGP, or Gradle versions to fix an error without telling the user why.
- If the Android SDK/NDK is missing, say so and give the install steps. Never fake a successful build.
- Link errors: check the library is in `target_link_libraries`, the symbol is not C++-mangled when it should be `extern "C"`, and the ABI matches.
- Huge generated sources can make builds slow or run out of memory: check split compilation units, `-O` level, and Gradle `org.gradle.jvmargs`.
- After any change, run the build and paste the last relevant lines of output.
