---
name: crash-triage
description: Use when the app crashes, hangs, shows a black screen, or fails to boot on a device. Collects logs, symbolizes native crashes, and narrows the cause.
---

# Crash triage

## Collect
- Clear and capture: `adb logcat -c` then `adb logcat -v threadtime > crash.log`
- Filter: `grep -E "DEBUG|FATAL|AndroidRuntime|libc|Vulkan" crash.log`
- Native crash dump: look for `*** *** ***` and `backtrace:` blocks, or use `adb bugreport`.

## Symbolize
- `ndk-stack -sym <dir-with-unstripped-.so> -dump crash.log`
- Or `llvm-addr2line -e <lib.so> -f -C <addr>` using the unstripped library from `app/build/intermediates/cxx/...`.

## Classify the failure
- SIGSEGV near address 0 or a small value: null pointer or unmapped guest memory.
- SIGSEGV on a large address: bad guest-to-host address translation or endian/pointer-size bug.
- SIGILL: unsupported instruction or code executed from data.
- SIGABRT: assertion, `std::terminate`, or Vulkan validation failure.
- Hang with no crash: look for a deadlock and for missing signals or events.
- UnsatisfiedLinkError: wrong ABI, missing library, or JNI signature mismatch.

## Report
State the failing thread, the top 5 frames, the likely class of bug, and ONE next experiment. Add logging at the suspected point instead of guessing fixes.
