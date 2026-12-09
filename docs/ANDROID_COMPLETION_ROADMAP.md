# ROTTR Recompiled — Android Completion Roadmap

**Project name:** ROTTR Recompiled  
**Repository:** `Rinto02/rottr-android`  
**Game:** *Rise of the Tomb Raider*  
**Target:** Android `arm64-v8a`  
**Status:** Experimental. The APK build is proven; complete game boot and gameplay are not.

## Naming requirement

The project name is **ROTTR Recompiled**. All future code contributions, documentation, app-facing labels, logs, workflow descriptions, and release notes must use this exact project name. Do not call the project “Rise Recompiled”. The original title *Rise of the Tomb Raider* may be used only to identify the game itself. Keep technical identifiers such as package names and library names unchanged unless explicitly requested.

This roadmap follows the current ReXGlue implementation documented in [REXGLUE_PLAN.md](REXGLUE_PLAN.md), [REX_LOG.md](REX_LOG.md), and [AGENT_GUIDE.md](AGENT_GUIDE.md). It contains no host graphics-API translation layer and no emulator: the recompiled guest emits a Xenos command stream, and `rexgpu` presents it through Vulkan.

## Verified starting point

- ReXGlue code generation from the decrypted base-game XEX is complete: 207 generated recompilation translation units and approximately 218 MB of generated C++.
- The desktop ReXGlue project links and its modules load on the host; this was not a successful game boot.
- The Android cross-build targets `arm64-v8a` at API 28 using NDK r29.
- The Android `libmain.so` exports `SDL_main`; the APK packages SDL3's Android activity and the native libraries.
- GitHub Actions Android APK workflow #22 passed APK build/signing/alignment and uploaded the APK to the private `ROTTR-PPC` release.
- A private native-library cache package has been created. A subsequent cache-hit build is still required to prove restoration and PPC-build skipping.
- The supplied device log shows SDL selecting the Android video driver and ReXGlue failing while initializing its Vulkan graphics provider:
  ```text
  The Vulkan instance doesn't support surface types used by ReXGlue
  modules failed: module 'rexgpu' failed to init, Unable to create graphics provider
  ```
- The log does **not** establish the exact missing extension, invalid handle, or surface-creation cause. Those must be traced in source before changing code.
- The game ISO is expected at `/storage/emulated/0/ROTTR/rottr.iso`. Game files and title-update data are supplied by the user and must remain outside Git and the APK.
- First boot is intentionally base-game-only. Do not mount TU3 until the base game boots.

## Milestone 1 — Prove the private native cache

1. Run the Android APK workflow again without changing the cache fingerprint.
2. Inspect the restore step and confirm that the private archive is downloaded and validated.
3. Confirm that all 19 expected arm64 `.so` files are restored, including a non-empty `libmain.so`.
4. Confirm the workflow reports a cache hit and skips the full ReXGlue/PPC native build.
5. Confirm APK packaging, signing, alignment, and private release upload still succeed.

**Acceptance evidence:** workflow log showing the cache-hit message, 19 restored libraries, skipped native build, and successful APK packaging. A first-run cache save is not proof of a cache hit.

**Status:** ⏳ IN PROGRESS — Current CI run (f830c73) is a cache MISS (rottr_hooks.cpp changed). Waiting for completion to populate cache, then will trigger cache-hit verification.

## Milestone 2 — Fix Android Vulkan initialization

1. Search the ReXGlue SDK source and Android patch for the exact error string:
   `The Vulkan instance doesn't support surface types used by ReXGlue`.
2. Trace the caller and determine what ReXGlue means by its supported surface types.
3. Inspect SDL3's Android Vulkan path and determine which instance extensions SDL requires and enables.
4. Compare the enabled instance extensions with the extensions required by ReXGlue before instance creation.
5. Trace Vulkan instance, physical-device, logical-device, queue, and surface ownership. All handles passed between SDL and ReXGlue must belong to compatible Vulkan objects and the same instance where required.
6. Check Android `ANativeWindow` acquisition/lifetime and the SDL-created Vulkan surface path.
7. Fix the root cause with the smallest targeted change. Do not create a second Vulkan instance or mix handles from different instances.
8. Add diagnostic logging for Vulkan API version, enabled instance extensions, selected physical device, surface creation result, supported present modes/formats, and swapchain creation result.
9. Build through GitHub Actions and install the APK on the device.
10. Test initial launch, pause/resume, and surface recreation after app backgrounding or rotation.

**Acceptance evidence:** device log proving Android surface creation, presentation support, swapchain creation, and successful `rexgpu` initialization. An APK build alone does not pass this milestone.

**Status:** 🔧 PARTIAL — Diagnostic hooks implemented in `android/project/src/rottr_hooks.cpp`:
- `RottrHook_GetRequiredVulkanInstanceExtensions()` — returns VK_KHR_surface, VK_KHR_android_surface, VK_EXT_debug_utils
- `RottrHook_CreateVulkanSurface()` — uses SDL_Vulkan_CreateSurface
- `RottrHook_OnVulkanInstanceCreated()` — logs instance extensions, API version
- `RottrHook_OnPhysicalDeviceSelected()` — logs device properties, extensions, features
- `RottrHook_OnSurfaceCreated()` — logs surface capabilities, formats, present modes
- `RottrHook_GetPhysicalDeviceFeatures()` — enables Xenos-required features
- `RottrHook_ReserveGuestMemory()` — reserves 4 GiB at 0x82000000
- `RottrHook_ResolveXboxImport()` — stubs for kernel/XAM imports

Awaiting device logs from APK test to identify exact failure.

## Milestone 3 — Prove the base game reaches its entry point

1. Verify the app can read and enumerate the user's ISO without copying it into the repository or APK.
2. Verify the configured game root and app-private storage paths.
3. Verify all required ReXGlue modules initialize on the device.
4. Trace the generated entry point and confirm execution reaches guest entry address `0x82b00790`.
5. Add narrowly scoped diagnostics around XEX loading, guest memory mapping, entry-point dispatch, and first guest calls.
6. Fix the first actual startup failure at its source.
7. Repeat: capture log, identify first failing operation, implement one fix, rebuild, and retest.

**Acceptance evidence:** device log showing successful XEX loading, guest memory setup, entry-point dispatch, and execution beyond the first guest initialization calls.

**Status:** 🔧 PARTIAL — Infrastructure in place:
- `runtime/src/android/jni_bridge.cpp` — loads XEX, maps guest memory, binds imports via `xbox_import_resolver`
- `android/project/main.cpp` — `RottrApp` extends `rex::app::TitleApp`, configures game_root, log path
- `runtime/src/xbox/xbox_import_resolver.cpp` — 30 handler implementations for XBOXKRNL/xam.xex
- `android/project/src/rottr_hooks.cpp` — `RottrHook_ReserveGuestMemory()` reserves 4 GiB at 0x82000000

Awaiting Vulkan initialization (Milestone 2) to proceed to device testing.

## Milestone 4 — Complete runtime compatibility needed for boot

Implement and test only the functionality reached by the real boot path. Likely areas include:

- Guest virtual memory reservation and mapping, including the required address layout.
- Big-endian guest memory access and correct bounds/alignment behavior.
- Xbox kernel and XAM imports used during startup.
- Threading, synchronization, fibers, TLS, and timing.
- File-system and archive operations used by the game.
- Exception handling and useful crash diagnostics.
- Game-specific hooks when the logs demonstrate they are needed.

For every missing import or runtime function:

1. Record the module, function/ordinal, call site, and observed arguments.
2. Determine its documented or reverse-engineered behavior.
3. Implement the smallest correct host-side behavior.
4. Add a regression test where practical.
5. Log genuinely unimplemented functions explicitly. Never return fake success merely to get past a check.

**Acceptance evidence:** repeatable base-game startup without unresolved required imports or hidden failures.

## Milestone 5 — Render the first actual game frame

1. Verify Xenos command processor initialization.
2. Verify guest GPU memory/resource mapping.
3. Verify shader translation, compilation, and cache behavior.
4. Verify texture, buffer, render-target, and depth/stencil resource handling.
5. Verify graphics pipeline creation and descriptor/resource binding.
6. Verify command submission, fences, and synchronization.
7. Verify rendering into the Android swapchain and presentation.
8. Capture evidence that the frame comes from the game, not a diagnostic clear or placeholder screen.

**Acceptance evidence:** a device capture/log showing a game-generated frame presented successfully.

## Milestone 6 — Reach and operate the main menu

1. Resolve remaining base-game asset and archive loading issues.
2. Verify game initialization and menu state transitions.
3. Connect SDL3 Android touch events to the game's input layer.
4. Implement controller discovery, mapping, hot-plug, and button/axis input.
5. Verify menu navigation, selection, back/pause, and settings.
6. Verify input remains functional after pause/resume.

**Acceptance evidence:** main menu displayed and fully navigable using supported Android input.

## Milestone 7 — Audio, video, and title-update support

1. Initialize and verify the Android audio output path.
2. Implement/fix the audio APIs actually used by the game.
3. Verify music, effects, mixing, and audio lifecycle during pause/resume.
4. Verify cutscene/video decoding and playback.
5. Keep the initial base-game path working throughout.
6. Only after base-game boot and menu operation are stable, investigate TU3.
7. Apply the TU3 executable delta using the SDK's actual patch implementation; do not treat the update package as an ordinary directory or assume codegen applies it automatically.
8. Recompile the patched executable if required and verify the patched executable and update data together.

**Acceptance evidence:** working in-game audio/video and a separately verified title-update path. TU3 is not a prerequisite for first base-game boot.

## Milestone 8 — Complete gameplay and progression

Test and fix, in order:

1. New game and opening sequence.
2. Player movement, camera, jumping, climbing, and traversal.
3. Combat, weapons, aiming, and animations.
4. Interactions, scripted events, and mission triggers.
5. Level/area loading and transitions.
6. Inventory, upgrades, menus, and settings.
7. Checkpoints, save, and load.
8. Death, restart, and recovery paths.
9. Major gameplay systems and campaign areas.
10. A complete campaign playthrough.

**Acceptance evidence:** a documented full playthrough with no progression-blocking crashes or missing required functionality. Clearly list any remaining limitations.

## Milestone 9 — Performance and stability

1. Profile CPU, GPU, memory, storage I/O, and frame pacing on the target Android device.
2. Optimize only measured bottlenecks.
3. Cache shaders and other expensive resources where correct.
4. Reduce memory pressure and handle allocation failures.
5. Test thermal throttling and sustained sessions.
6. Test low-memory conditions and Android process recreation.
7. Test repeated pause/resume and display-surface recreation.
8. Verify saves persist across app restarts and upgrades.
9. Run extended play sessions and regression tests.

**Acceptance evidence:** stable extended gameplay with measured performance, no critical memory leaks/crashes, and reliable save/load.

## Milestone 10 — Release

1. Keep debug diagnostics available in development builds.
2. Verify storage permission flow and user-provided game-file discovery.
3. Verify clean install, upgrade, and uninstall/reinstall behavior.
4. Verify APK ABI, minimum Android API, package metadata, signing, and native dependencies.
5. Build the release APK through the reproducible GitHub Actions workflow.
6. Install and test that exact release APK on a clean device.
7. Run final gameplay and save/load regression tests.
8. Publish only the APK to the intended private release channel unless distribution permissions explicitly allow otherwise.

**Acceptance evidence:** reproducible release build, successful clean-device installation, and completed campaign test.

## Working rules for every implementation

- Read `AGENTS.md`, this roadmap, `docs/REXGLUE_PLAN.md`, `docs/REX_LOG.md`, and the relevant source before editing.
- Inspect repository status and current branch/head before every commit. Never overwrite unrelated changes.
- Make one minimal, logically isolated change at a time.
- Show the exact diff and identify every changed file.
- Run relevant tests/builds and quote actual output. If a test cannot be run, mark it **not run**.
- For runtime changes, obtain a new Android device log; CI success is not runtime proof.
- Keep generated game code, XEX files, keys, ISO files, title-update data, and game-derived native binaries out of the public repository.
- Do not edit, repack, or redistribute the user's game data.
- Do not fake licence, signature, profile, online, or other game checks.
- Do not claim a milestone is complete without its stated acceptance evidence.
- Update this roadmap and the detailed engineering logs when a milestone changes status.

## Required implementation report

For each task, report:

1. **Root cause:** exact failing code path and evidence.
2. **Files changed:** paths and reason.
3. **Diff:** actual patch.
4. **Commands and results:** exact relevant output.
5. **CI:** workflow run URL and conclusion.
6. **Device test:** device/runtime log evidence, or **not run**.
7. **Status:** milestone passed, partially passed, blocked, or unverified.
8. **Next blocker:** one concrete next action.

## Current next action

Start with **Milestone 1 cache-hit verification** if a new workflow can be run without changing the fingerprint. Then work on **Milestone 2 Vulkan initialization**. Do not start broad gameplay implementation until Vulkan initialization and guest entry execution are proven.
