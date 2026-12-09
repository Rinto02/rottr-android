# 3. ReXGlue game boot

**Goal:** load the user's base-game data and reach the recompiled game's real entry point through ReXGlue on Android arm64.

## Runtime ownership

ReXGlue consumes the generated C++ produced from the XEX and supplies its loader, recompiled PPC execution, Xbox kernel/XAM compatibility modules, filesystem, threading, and game runtime. The Android project configures the title and platform integration; it must not grow a parallel Xbox runtime.

The recorded entry point for this executable is `0x82b00790`. Confirm it against current generated project metadata before relying on it.

## Ordered implementation

1. Confirm Guides 1 and 2 are proven on the target device.
2. Confirm the launcher-selected ISO path is readable and points to the correct base-game image.
3. Configure ReXGlue's title/game root and app-private writable root. Keep the initial update root empty.
4. Confirm ReXGlue recognizes and mounts the game image and opens the expected executable and base-game archives.
5. Confirm all SDK modules initialize on Android. Record module names and the first failing result.
6. Trace guest-memory reservation and mapping through ReXGlue's Android memory implementation. Verify address-space size, alignment, protection, and allocation failures. Never use destructive fixed mappings without proving the address range is free.
7. Trace the generated title entry and confirm ReXGlue dispatches the real entry point at `0x82b00790`.
8. On the first startup failure, capture the earliest error, call stack, module/function, arguments, and relevant guest address.
9. Determine whether the failure is app configuration, Android platform integration, missing game data, or a demonstrated ReXGlue SDK defect.
10. Fix only the proven cause. Prefer a small Android integration patch or upstream ReXGlue fix. Do not create a custom Xbox kernel/XAM implementation.
11. Repeat from a clean launch and verify execution advances beyond the previous failing operation.

## Runtime correctness rules

Use ReXGlue's existing Xbox kernel/XAM implementations. Never bind unresolved imports to fake pointers such as `0x1`, null-callable placeholders, or arbitrary host functions. Never return success for an operation that did not happen. Do not skip required initialization or alter game checks to manufacture a milestone. Implement only a missing Android platform service when a device log proves it is required. Keep title updates deferred until base-game boot is stable.

## Acceptance evidence

A fresh device log must show the selected ISO opened and base-game filesystem mounted, required ReXGlue modules initialized, guest memory initialized, the generated title entry point dispatched, and execution progressing through real game initialization without unresolved required imports or fabricated success.

Reaching the entry point is not the same as reaching the menu. Continue to Guide 4.
