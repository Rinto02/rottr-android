# ROTTR Recompiled — Agent Contract

## Fixed architecture

This is a native Android arm64 port using **ReXGlue static recompilation** and **Android Vulkan**.

- ReXGlue codegen turns the supplied game XEX into generated C++ ahead of time.
- The Android NDK compiles that C++ into native arm64 libraries.
- ReXGlue supplies the game runtime and Xenos command processor; its Vulkan backend presents through Android's native Vulkan WSI.
- SDL3 supplies Android activity/window/input integration.
- The user supplies the game ISO. Game data is never packaged in the APK.

Original game source code is not required. Do not create a parallel game runtime.

## Hard prohibitions

Do not implement, document, recommend, or build a PPC interpreter, dynamic PPC translator, custom Xbox 360 CPU/OS runtime, Box64, Wine, Proton, DXVK, a D3D shim, or a second Xenos graphics backend.

ReXGlue owns the recompiled guest runtime, Xbox kernel/XAM compatibility modules, and Xenos command processor. If a real device log proves a required SDK function is missing, trace the pinned SDK source and make the smallest evidence-based Android integration fix. Do not create a replacement Xbox runtime.

Never bind unresolved imports to fake pointers such as `0x1`. Never return fabricated success. Never force Vulkan feature bits to true: query the selected device and enable only supported features. Do not create a second Vulkan instance or competing Android surface path.

## Active work sequence

Follow only these four guides, in order:

1. `docs/01-ANDROID-BUILD.md`
2. `docs/02-NATIVE-VULKAN.md`
3. `docs/03-REXGLUE-BOOT.md`
4. `docs/04-GAME-VALIDATION.md`

The active native project is `android/project`. CI checks out generated game C++ from private `Rinto02/ROTTR-PPC`. Do not introduce an alternative runtime.

## Repository and verification rules

- Inspect `git status`, the repository tree, `README.md`, this file, and the relevant guide before editing.
- Keep XEX, ISO, title-update data, keys, generated game code, and game-derived binaries out of the public repository.
- Make the smallest root-cause change. No unrelated refactors or dependencies.
- Build the APK through `.github/workflows/rexglue-android.yml`. Claim success only when that workflow is green.
- CI success is not device success. Vulkan and boot changes require fresh device logs and guide acceptance evidence.
- Never claim the game boots or renders without observing it on a device.
- Preserve private repository contents and generated artifacts unless explicitly asked to change them.

## Required report

Files changed; diff summary; exact commands/workflows and results; device evidence or **not run**; remaining blocker and next ordered guide step.
