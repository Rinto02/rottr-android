---
name: repo-recon
description: Use at the start of a session or when you do not know the repo layout. Maps languages, build system, entry points, and open blockers, then records them in AGENTS.md.
---

# Repo recon

1. List the top-level tree and read README.md, any docs/ folder, and open TODO/FIXME notes.
2. Identify the build system: look for `build.gradle(.kts)`, `settings.gradle`, `CMakeLists.txt`, `Android.mk`, `Makefile`, `meson.build`.
3. Identify languages and rough size (C/C++, Kotlin/Java, shaders, scripts).
4. Find the entry points: Android `Activity`/`NativeActivity`, JNI `JNI_OnLoad`, `android_main`, and the native `main` loop.
5. Find the subsystems: CPU/recompiled code, memory mapping, graphics (Vulkan/GL), audio, input, file system/asset loading, threading.
6. Find third-party code (submodules, `third_party/`, `external/`) and note versions.
7. Check `git log -20 --oneline` to see current activity and focus.
8. Write a short summary into the "Repo facts" section of AGENTS.md. Mark anything you could not confirm as UNKNOWN.

Do not modify source code during recon.
