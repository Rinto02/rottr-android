---
name: recomp-porting-triage
description: Use when deciding what blocks the port from booting, or when planning the next milestone for the recompilation work.
---

# Porting triage

Work through the boot pipeline in order and find the FIRST stage that fails:

1. Build: does the native library compile and link for arm64-v8a?
2. Load: does the app start, load the library, and reach the native entry point?
3. Assets: can the game data be found and opened from user-provided files in app storage?
4. Memory: is guest address space reserved and mapped correctly (page size, alignment, pointer size)?
5. CPU: does recompiled code run? Check endianness, calling conventions, and vector instruction handling.
6. OS layer: are required system calls and library functions implemented, or stubbed with logging?
7. Graphics: does a swapchain exist and does a first frame present?
8. Audio and input: sound output and controller/touch mapping.
9. Performance: profile with `simpleperf` only after it boots.

Output a table: stage | status (pass/fail/unknown) | evidence | next step.
Make unimplemented-function stubs LOUD (log name and arguments) so the next missing piece is obvious from a single run.
