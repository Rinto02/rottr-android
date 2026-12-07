---
name: cpp-android-coding
description: Use when writing or reviewing C/C++ or JNI code for this repo. Coding standards for safe, portable native Android code.
---

# C/C++ for Android

- Follow the existing style in the file you are editing (naming, braces, includes).
- Use fixed-width types (`uint32_t`) for anything touching guest data. Never assume `long` or pointer size.
- Handle endianness explicitly when reading guest data, through helper functions rather than scattered byte swaps.
- Check return values and log failures with context via `__android_log_print` or the repo's logger.
- JNI: cache `jclass` and `jmethodID` in `JNI_OnLoad`, use global refs for objects kept across calls, detach threads you attach, and never call JNI from a thread you did not attach.
- No allocation in hot paths. No exceptions across JNI or recompiled-code boundaries.
- Guard platform code with `#ifdef __ANDROID__`.
- Keep functions short and comment only where the reason is not obvious.
- Build with `-Wall -Wextra` and fix any new warnings you introduce.
- Give each behavior change a minimal test or a clearly described manual test.
