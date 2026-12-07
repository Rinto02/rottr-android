---
name: vulkan-graphics-debug
description: Use for black screen, corrupted rendering, shader compile failures, swapchain issues, or driver crashes in the Vulkan/GL graphics layer on Android.
---

# Graphics debugging

- Enable validation layers on debug builds (`VK_LAYER_KHRONOS_validation`) and read the first error only; later errors are often consequences.
- Check swapchain creation: surface format, present mode, `VK_ERROR_OUT_OF_DATE_KHR` handling on rotate/resume, and `ANativeWindow` lifetime across pause/resume.
- Log device info at startup: GPU name, driver version, API version, and the extensions and features the code requires. Mobile drivers often lack features desktop code assumes.
- Shader problems: compile offline with `glslangValidator` or `dxc`, validate with `spirv-val`, and check for unsupported SPIR-V capabilities.
- Compare against a known-good frame by capturing with RenderDoc or Android GPU Inspector when possible.
- Watch for: descriptor set limits, push constant size, 16-bit/64-bit support, and texture formats (BC formats are often missing on mobile; ASTC and ETC2 are common).
- Do not rewrite the renderer to fix one bug. Isolate with the smallest repro first.
