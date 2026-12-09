# 2. Native Android Vulkan

**Goal:** make ReXGlue's Vulkan backend create and present through Android's real Vulkan WSI using SDL3's Android window. Do not add a graphics compatibility stack.

## Ownership and path

The Android surface path belongs in the ReXGlue Vulkan presenter and SDL3 Android integration. The Android SDK patch adds the Android native-window surface type and uses `VK_KHR_android_surface` with the SDL-provided `ANativeWindow`.

Use ReXGlue's Vulkan instance, physical device, logical device, queue, surface, swapchain, and presenter. Do not create a second instance or pass handles between unrelated instances.

## Ordered implementation

1. Trace the exact ReXGlue Android initialization path in the pinned SDK source and local Android patches.
2. Confirm SDL3 creates the Android window and exposes its `ANativeWindow` while the activity is foregrounded.
3. Enumerate available Vulkan instance extensions. Enable required surface extensions only when advertised by the loader.
4. Create the Vulkan instance once, then create the Android surface from the same instance and current native window.
5. Select a physical device and queue family that support graphics and presentation to that surface.
6. Query physical-device features and properties. Enable only supported features ReXGlue actually requires. Never write `VK_TRUE` into a requested feature structure without querying device support.
7. Query surface capabilities, formats, present modes, image counts, and usage flags. Select a supported combination.
8. Create the logical device, swapchain, image views, synchronization objects, and presentation path through the SDK's existing ownership model.
9. Handle `ANativeWindow` replacement, pause/resume, resize, rotation, out-of-date swapchains, and teardown without stale handles.
10. Enable Vulkan validation and targeted logging in development builds. Fix the first validation or initialization error at its source.

## Prohibited shortcuts

No DXVK, Box64, Wine, Proton, D3D translation layer, or second renderer. No fake Vulkan extension/feature support. No placeholder surface or fabricated present result counted as rendering. No custom surface path competing with ReXGlue's Android WSI.

## Acceptance evidence

A device log must prove SDL3 Android window/native-window lifetime, required instance extensions, Android surface creation, selected device and present-capable queue, supported surface format and present mode, swapchain creation, repeated acquire/submit/present, and clean pause/resume/surface recreation.

A successful APK build or Vulkan instance alone does not pass this guide.
