// rottr_hooks.cpp - Android-specific hooks for ReXGlue SDK
//
// Provides custom initialization for Vulkan surface creation, guest memory
// mapping, and Xbox kernel/XAM import handling on Android.

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>
#include <android/native_window.h>
#include <android/log.h>
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <cerrno>
#include <sys/mman.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "rottr-hooks", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "rottr-hooks", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "rottr-hooks", __VA_ARGS__)

namespace rottr {

// Forward declarations for ReXGlue SDK hook entry points
extern "C" {

// Called by ReXGlue SDK before Vulkan instance creation.
// Allows us to specify required instance extensions for Android.
const char** RottrHook_GetRequiredVulkanInstanceExtensions(uint32_t* out_count);

// Called by ReXGlue SDK to create the Vulkan surface for Android.
// Receives the SDL window and Vulkan instance, returns VkSurfaceKHR.
VkSurfaceKHR RottrHook_CreateVulkanSurface(void* sdl_window, VkInstance instance);

// Called by ReXGlue SDK to get the physical device features/requirements.
void RottrHook_GetPhysicalDeviceFeatures(VkPhysicalDeviceFeatures* features);

// Called by ReXGlue SDK for guest memory reservation.
bool RottrHook_ReserveGuestMemory(void** out_base, size_t* out_size);

// Called by ReXGlue SDK to resolve Xbox kernel/XAM imports.
void* RottrHook_ResolveXboxImport(const char* module_name, const char* function_name, uint32_t ordinal);

// Diagnostic hook: called after Vulkan instance creation to log its properties.
void RottrHook_OnVulkanInstanceCreated(VkInstance instance);

// Diagnostic hook: called after physical device selection.
void RottrHook_OnPhysicalDeviceSelected(VkPhysicalDevice physical_device);

// Diagnostic hook: called after surface creation to log capabilities.
void RottrHook_OnSurfaceCreated(VkInstance instance, VkSurfaceKHR surface, VkPhysicalDevice physical_device);

} // extern "C"

// Required Vulkan instance extensions for Android.
// ReXGlue's rexgpu module needs VK_KHR_android_surface and VK_KHR_surface.
static const char* kRequiredInstanceExtensions[] = {
    "VK_KHR_surface",
    "VK_KHR_android_surface",
    "VK_EXT_debug_utils"
};

const char** RottrHook_GetRequiredVulkanInstanceExtensions(uint32_t* out_count) {
    *out_count = sizeof(kRequiredInstanceExtensions) / sizeof(kRequiredInstanceExtensions[0]);
    LOGI("GetRequiredVulkanInstanceExtensions: %u extensions", *out_count);
    for (uint32_t i = 0; i < *out_count; ++i) {
        LOGI("  Required extension[%u]: %s", i, kRequiredInstanceExtensions[i]);
    }
    return kRequiredInstanceExtensions;
}

VkSurfaceKHR RottrHook_CreateVulkanSurface(void* sdl_window, VkInstance instance) {
    if (!sdl_window || !instance) {
        LOGE("CreateVulkanSurface: null window or instance");
        return VK_NULL_HANDLE;
    }

    // SDL_Vulkan_CreateSurface expects an SDL_Window* and VkInstance
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    SDL_Window* window = static_cast<SDL_Window*>(sdl_window);
    
    LOGI("CreateVulkanSurface: window=%p instance=%p", window, static_cast<void*>(instance));
    
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface)) {
        LOGE("SDL_Vulkan_CreateSurface failed: %s", SDL_GetError());
        return VK_NULL_HANDLE;
    }

    LOGI("Created Vulkan surface: %p", static_cast<void*>(surface));
    return surface;
}

void RottrHook_GetPhysicalDeviceFeatures(VkPhysicalDeviceFeatures* features) {
    if (!features) return;
    
    // Enable features required by the Xenos command processor
    features->geometryShader = VK_TRUE;
    features->tessellationShader = VK_TRUE;
    features->shaderInt64 = VK_TRUE;
    features->shaderFloat64 = VK_TRUE;
    features->vertexPipelineStoresAndAtomics = VK_TRUE;
    features->fragmentStoresAndAtomics = VK_TRUE;
    features->shaderStorageImageExtendedFormats = VK_TRUE;
    features->shaderStorageImageReadWithoutFormat = VK_TRUE;
    features->shaderStorageImageWriteWithoutFormat = VK_TRUE;
    features->shaderUniformBufferArrayDynamicIndexing = VK_TRUE;
    features->shaderSampledImageArrayDynamicIndexing = VK_TRUE;
    features->shaderStorageBufferArrayDynamicIndexing = VK_TRUE;
    features->shaderStorageImageArrayDynamicIndexing = VK_TRUE;
    features->shaderClipDistance = VK_TRUE;
    features->shaderCullDistance = VK_TRUE;
    features->shaderInt16 = VK_TRUE;
    features->shaderResourceResidency = VK_TRUE;
    features->shaderResourceMinLod = VK_TRUE;
    features->sparseBinding = VK_TRUE;
    features->variableMultisampleRate = VK_TRUE;
    features->inheritedQueries = VK_TRUE;
    
    LOGI("Physical device features configured for the Xenos command processor");
}

// Diagnostic hook: called after Vulkan instance creation
void RottrHook_OnVulkanInstanceCreated(VkInstance instance) {
    if (!instance) {
        LOGE("OnVulkanInstanceCreated: null instance");
        return;
    }
    
    LOGI("OnVulkanInstanceCreated: instance=%p", static_cast<void*>(instance));
    
    // Log enabled instance extensions
    uint32_t ext_count = 0;
    VkResult res = vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, nullptr);
    if (res == VK_SUCCESS && ext_count > 0) {
        std::vector<VkExtensionProperties> ext_props(ext_count);
        res = vkEnumerateInstanceExtensionProperties(nullptr, &ext_count, ext_props.data());
        if (res == VK_SUCCESS) {
            LOGI("Instance extensions (%u):", ext_count);
            for (uint32_t i = 0; i < ext_count; ++i) {
                LOGI("  %s (spec version %u)", ext_props[i].extensionName, ext_props[i].specVersion);
            }
        }
    }
    
    // Log Vulkan API version
    uint32_t api_version = 0;
    res = vkEnumerateInstanceVersion(&api_version);
    if (res == VK_SUCCESS) {
        LOGI("Vulkan API version: %u.%u.%u",
             VK_VERSION_MAJOR(api_version),
             VK_VERSION_MINOR(api_version),
             VK_VERSION_PATCH(api_version));
    }
}

// Diagnostic hook: called after physical device selection
void RottrHook_OnPhysicalDeviceSelected(VkPhysicalDevice physical_device) {
    if (!physical_device) {
        LOGE("OnPhysicalDeviceSelected: null physical device");
        return;
    }
    
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physical_device, &props);
    
    LOGI("OnPhysicalDeviceSelected: device=%p", static_cast<void*>(physical_device));
    LOGI("  Device name: %s", props.deviceName);
    LOGI("  API version: %u.%u.%u",
         VK_VERSION_MAJOR(props.apiVersion),
         VK_VERSION_MINOR(props.apiVersion),
         VK_VERSION_PATCH(props.apiVersion));
    LOGI("  Driver version: %u", props.driverVersion);
    LOGI("  Vendor ID: 0x%04x", props.vendorID);
    LOGI("  Device ID: 0x%04x", props.deviceID);
    LOGI("  Device type: %u", props.deviceType);
    
    // Log device extensions
    uint32_t ext_count = 0;
    VkResult res = vkEnumerateDeviceExtensionProperties(physical_device, nullptr, &ext_count, nullptr);
    if (res == VK_SUCCESS && ext_count > 0) {
        std::vector<VkExtensionProperties> ext_props(ext_count);
        res = vkEnumerateDeviceExtensionProperties(physical_device, nullptr, &ext_count, ext_props.data());
        if (res == VK_SUCCESS) {
            LOGI("  Device extensions (%u):", ext_count);
            for (uint32_t i = 0; i < ext_count; ++i) {
                LOGI("    %s (spec version %u)", ext_props[i].extensionName, ext_props[i].specVersion);
            }
        }
    }
    
    // Log device features
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physical_device, &features);
    LOGI("  Device features: geometryShader=%u tessellationShader=%u shaderInt64=%u",
         features.geometryShader, features.tessellationShader, features.shaderInt64);
}

// Diagnostic hook: called after surface creation to log capabilities
void RottrHook_OnSurfaceCreated(VkInstance instance, VkSurfaceKHR surface, VkPhysicalDevice physical_device) {
    if (!instance || !surface || !physical_device) {
        LOGE("OnSurfaceCreated: null parameter (instance=%p surface=%p physical_device=%p)",
             static_cast<void*>(instance), static_cast<void*>(surface), static_cast<void*>(physical_device));
        return;
    }
    
    LOGI("OnSurfaceCreated: instance=%p surface=%p physical_device=%p",
         static_cast<void*>(instance), static_cast<void*>(surface), static_cast<void*>(physical_device));
    
    // Get surface capabilities
    VkSurfaceCapabilitiesKHR caps;
    VkResult res = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device, surface, &caps);
    if (res == VK_SUCCESS) {
        LOGI("  Surface capabilities:");
        LOGI("    minImageCount: %u", caps.minImageCount);
        LOGI("    maxImageCount: %u", caps.maxImageCount);
        LOGI("    currentExtent: %ux%u", caps.currentExtent.width, caps.currentExtent.height);
        LOGI("    minImageExtent: %ux%u", caps.minImageExtent.width, caps.minImageExtent.height);
        LOGI("    maxImageExtent: %ux%u", caps.maxImageExtent.width, caps.maxImageExtent.height);
        LOGI("    maxImageArrayLayers: %u", caps.maxImageArrayLayers);
        LOGI("    supportedTransforms: 0x%x", caps.supportedTransforms);
        LOGI("    currentTransform: 0x%x", caps.currentTransform);
        LOGI("    supportedCompositeAlpha: 0x%x", caps.supportedCompositeAlpha);
        LOGI("    supportedUsageFlags: 0x%x", caps.supportedUsageFlags);
    } else {
        LOGE("  vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed: %d", res);
    }
    
    // Get surface formats
    uint32_t format_count = 0;
    res = vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device, surface, &format_count, nullptr);
    if (res == VK_SUCCESS && format_count > 0) {
        std::vector<VkSurfaceFormatKHR> formats(format_count);
        res = vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device, surface, &format_count, formats.data());
        if (res == VK_SUCCESS) {
            LOGI("  Surface formats (%u):", format_count);
            for (uint32_t i = 0; i < format_count; ++i) {
                LOGI("    format=%u colorSpace=%u", formats[i].format, formats[i].colorSpace);
            }
        }
    } else {
        LOGE("  vkGetPhysicalDeviceSurfaceFormatsKHR failed: %d", res);
    }
    
    // Get present modes
    uint32_t present_mode_count = 0;
    res = vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device, surface, &present_mode_count, nullptr);
    if (res == VK_SUCCESS && present_mode_count > 0) {
        std::vector<VkPresentModeKHR> present_modes(present_mode_count);
        res = vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device, surface, &present_mode_count, present_modes.data());
        if (res == VK_SUCCESS) {
            LOGI("  Present modes (%u):", present_mode_count);
            for (uint32_t i = 0; i < present_mode_count; ++i) {
                LOGI("    %u", present_modes[i]);
            }
        }
    } else {
        LOGE("  vkGetPhysicalDeviceSurfacePresentModesKHR failed: %d", res);
    }
}

// Guest memory: reserve 4 GiB address space at the Xbox 360 base address (0x82000000)
// This matches the XEX image base used by the game.
bool RottrHook_ReserveGuestMemory(void** out_base, size_t* out_size) {
    constexpr uint64_t kGuestBase = 0x82000000;
    constexpr size_t kGuestSize = 4ull * 1024 * 1024 * 1024; // 4 GiB
    
    // On Android, we use mmap with MAP_FIXED to reserve at the specific address
    // Note: This may fail if the address is not available; the runtime should handle fallback.
    void* addr = mmap(reinterpret_cast<void*>(kGuestBase), kGuestSize,
                      PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    
    if (addr == MAP_FAILED) {
        LOGE("Failed to reserve guest memory at 0x%lx: %s", kGuestBase, strerror(errno));
        // Try without MAP_FIXED as fallback
        addr = mmap(nullptr, kGuestSize, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (addr == MAP_FAILED) {
            LOGE("Failed to reserve guest memory (fallback): %s", strerror(errno));
            return false;
        }
        LOGW("Guest memory reserved at alternative address: %p", addr);
    } else {
        LOGI("Guest memory reserved at Xbox 360 base: 0x%lx", kGuestBase);
    }
    
    *out_base = addr;
    *out_size = kGuestSize;
    return true;
}

// Xbox kernel/XAM import resolution stubs.
// These are minimal implementations to get past initial import binding.
// Real implementations will be added as the game calls them.
void* RottrHook_ResolveXboxImport(const char* module_name, const char* function_name, uint32_t ordinal) {
    LOGI("ResolveXboxImport: module=%s func=%s ordinal=%u", 
         module_name ? module_name : "NULL",
         function_name ? function_name : "NULL",
         ordinal);
    
    // Kernel imports (xboxkrnl.exe)
    if (module_name && strcmp(module_name, "xboxkrnl.exe") == 0) {
        if (function_name) {
            // Memory management
            if (strcmp(function_name, "MmAllocatePhysicalMemory") == 0 ||
                strcmp(function_name, "MmFreePhysicalMemory") == 0 ||
                strcmp(function_name, "MmMapIoSpace") == 0 ||
                strcmp(function_name, "MmUnmapIoSpace") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
            // Thread/sync
            if (strcmp(function_name, "KeDelayExecutionThread") == 0 ||
                strcmp(function_name, "KeSetEvent") == 0 ||
                strcmp(function_name, "KeWaitForSingleObject") == 0 ||
                strcmp(function_name, "InitializeCriticalSection") == 0 ||
                strcmp(function_name, "DeleteCriticalSection") == 0 ||
                strcmp(function_name, "EnterCriticalSection") == 0 ||
                strcmp(function_name, "LeaveCriticalSection") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
            // Exception handling
            if (strcmp(function_name, "RtlAddVectoredExceptionHandler") == 0 ||
                strcmp(function_name, "RtlRemoveVectoredExceptionHandler") == 0 ||
                strcmp(function_name, "RtlDispatchException") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
            // Time
            if (strcmp(function_name, "KeQueryPerformanceCounter") == 0 ||
                strcmp(function_name, "KeQuerySystemTime") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
        }
        // Ordinal-based kernel imports
        if (ordinal != 0) {
            return reinterpret_cast<void*>(0x1); // Stub for any kernel ordinal
        }
    }
    
    // XAM imports (xam.xex)
    if (module_name && strcmp(module_name, "xam.xex") == 0) {
        if (function_name) {
            // User/profile
            if (strcmp(function_name, "XUserGetSigninState") == 0 ||
                strcmp(function_name, "XUserGetName") == 0 ||
                strcmp(function_name, "XUserGetXUID") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
            // Storage
            if (strcmp(function_name, "XStorageGetDeviceList") == 0 ||
                strcmp(function_name, "XStorageOpenContainer") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
            // Input
            if (strcmp(function_name, "XInputGetState") == 0 ||
                strcmp(function_name, "XInputSetState") == 0) {
                return reinterpret_cast<void*>(0x1); // Stub
            }
        }
        if (ordinal != 0) {
            return reinterpret_cast<void*>(0x1); // Stub for any XAM ordinal
        }
    }
    
    // Xenos GPU (xenos.xex) - handled by rexgpu module
    if (module_name && strcmp(module_name, "xenos.xex") == 0) {
        return reinterpret_cast<void*>(0x1); // Stub
    }
    
    // Unimplemented import - log and return null (will cause import binding to fail)
    LOGW("UNIMPL import: module=%s func=%s ordinal=%u",
         module_name ? module_name : "NULL",
         function_name ? function_name : "NULL",
         ordinal);
    return nullptr;
}

} // namespace rottr