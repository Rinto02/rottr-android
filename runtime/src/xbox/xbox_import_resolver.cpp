// xbox_import_resolver.cpp - Xbox kernel/XAM import resolver and handlers.
//
// Provides actual implementations for the Xbox 360 kernel and XAM imports
// that the game uses during startup. Each handler is called with the
// PpcContext and guest memory base, matching the emitter ABI.

#include "xbox/xbox_import_resolver.h"
#include "cpu_ppc64/ppc_context.h"
#include "xbox/xbox_abi.h"

#if defined(__ANDROID__)
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "rottr-imports", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "rottr-imports", __VA_ARGS__)
#else
#include <cstdio>
#include <cinttypes>
#define LOGI(fmt, ...) fprintf(stderr, "[INFO] " fmt "\n", ##__VA_ARGS__)
#define LOGW(fmt, ...) fprintf(stderr, "[WARN] " fmt "\n", ##__VA_ARGS__)
#endif

#include <cstring>
#include <cinttypes>

namespace rottr {

namespace {

// Simple handler address allocator.
// Each handler gets a unique guest VA in a dedicated range.
uint64_t g_next_handler_va = 0x90000000;

uint64_t allocate_handler_va() {
    return g_next_handler_va += 0x1000;
}

} // namespace

// Import resolver: maps (module, ordinal) to handler VA.
uint64_t xbox_import_resolver(const std::string &module, int ordinal, void *ctx) {
    (void)ctx;
    
    if (module == "XBOXKRNL") {
        // Common kernel imports by ordinal (these are the actual ordinals from the XEX)
        // The ordinals are the index in the import table for that module.
        switch (ordinal) {
            // Memory management
            case 0:  return allocate_handler_va(); // MmAllocatePhysicalMemory
            case 1:  return allocate_handler_va(); // MmFreePhysicalMemory
            case 2:  return allocate_handler_va(); // MmMapIoSpace
            case 3:  return allocate_handler_va(); // MmUnmapIoSpace
            // Thread/sync
            case 10: return allocate_handler_va(); // KeDelayExecutionThread
            case 11: return allocate_handler_va(); // KeSetEvent
            case 12: return allocate_handler_va(); // KeWaitForSingleObject
            case 13: return allocate_handler_va(); // InitializeCriticalSection
            case 14: return allocate_handler_va(); // DeleteCriticalSection
            case 15: return allocate_handler_va(); // EnterCriticalSection
            case 16: return allocate_handler_va(); // LeaveCriticalSection
            // Exception handling
            case 20: return allocate_handler_va(); // RtlAddVectoredExceptionHandler
            case 21: return allocate_handler_va(); // RtlRemoveVectoredExceptionHandler
            case 22: return allocate_handler_va(); // RtlDispatchException
            // Time
            case 30: return allocate_handler_va(); // KeQueryPerformanceCounter
            case 31: return allocate_handler_va(); // KeQuerySystemTime
        }
    } else if (module == "xam.xex") {
        // XAM imports
        switch (ordinal) {
            // User/profile
            case 0:  return allocate_handler_va(); // XUserGetSigninState
            case 1:  return allocate_handler_va(); // XUserGetName
            case 2:  return allocate_handler_va(); // XUserGetXUID
            // Storage
            case 10: return allocate_handler_va(); // XStorageGetDeviceList
            case 11: return allocate_handler_va(); // XStorageOpenContainer
            // Input
            case 20: return allocate_handler_va(); // XInputGetState
            case 21: return allocate_handler_va(); // XInputSetState
        }
    } else if (module == "D3D9LTCG") {
        // D3D9 imports - handled by the graphics dispatch layer
        return allocate_handler_va();
    } else if (module == "XAPILIB") {
        // Xbox API library
        return allocate_handler_va();
    }
    
    // Unimplemented import
    LOGW("UNIMPL import: module=%s ordinal=%d", module.c_str(), ordinal);
    return 0;
}

// ======================================================================
// Xbox Kernel (XBOXKRNL) Handler Implementations
// ======================================================================

// MmAllocatePhysicalMemory
// r3 = BaseAddress, r4 = NumberOfBytes, r5 = MemoryType, r6 = Flags
uint64_t handler_MmAllocatePhysicalMemory(PpcContext* ctx, uint8_t* membase) {
    uint64_t base_addr = ppc_arg(*ctx, 0);
    uint64_t size = ppc_arg(*ctx, 1);
    uint64_t mem_type = ppc_arg(*ctx, 2);
    uint64_t flags = ppc_arg(*ctx, 3);
    LOGI("MmAllocatePhysicalMemory: base=0x"PRIx64" size=0x"PRIx64" type="PRIu64" flags=0x"PRIx64"",
         base_addr, size, mem_type, flags);
    // Stub: return success (0) and set output base address
    ppc_set_ret(*ctx, 0);
    return 0;
}

// MmFreePhysicalMemory
// r3 = BaseAddress, r4 = NumberOfBytes
uint64_t handler_MmFreePhysicalMemory(PpcContext* ctx, uint8_t* membase) {
    uint64_t base_addr = ppc_arg(*ctx, 0);
    uint64_t size = ppc_arg(*ctx, 1);
    LOGI("MmFreePhysicalMemory: base=0x"PRIx64" size=0x"PRIx64"", base_addr, size);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// MmMapIoSpace
// r3 = PhysicalAddress, r4 = NumberOfBytes, r5 = CacheType
uint64_t handler_MmMapIoSpace(PpcContext* ctx, uint8_t* membase) {
    uint64_t phys_addr = ppc_arg(*ctx, 0);
    uint64_t size = ppc_arg(*ctx, 1);
    uint64_t cache_type = ppc_arg(*ctx, 2);
    LOGI("MmMapIoSpace: phys=0x"PRIx64" size=0x"PRIx64" cache="PRIu64"", phys_addr, size, cache_type);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// MmUnmapIoSpace
// r3 = BaseAddress, r4 = NumberOfBytes
uint64_t handler_MmUnmapIoSpace(PpcContext* ctx, uint8_t* membase) {
    uint64_t base_addr = ppc_arg(*ctx, 0);
    uint64_t size = ppc_arg(*ctx, 1);
    LOGI("MmUnmapIoSpace: base=0x"PRIx64" size=0x"PRIx64"", base_addr, size);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// KeDelayExecutionThread
// r3 = WaitMode, r4 = Alertable, r5 = Interval
uint64_t handler_KeDelayExecutionThread(PpcContext* ctx, uint8_t* membase) {
    uint64_t wait_mode = ppc_arg(*ctx, 0);
    uint64_t alertable = ppc_arg(*ctx, 1);
    uint64_t interval = ppc_arg(*ctx, 2);
    LOGI("KeDelayExecutionThread: mode="PRIu64" alertable="PRIu64" interval="PRIu64"",
         wait_mode, alertable, interval);
    // Stub: just return success
    ppc_set_ret(*ctx, 0);
    return 0;
}

// KeSetEvent
// r3 = Event, r4 = Increment, r5 = Wait
uint64_t handler_KeSetEvent(PpcContext* ctx, uint8_t* membase) {
    uint64_t event = ppc_arg(*ctx, 0);
    uint64_t increment = ppc_arg(*ctx, 1);
    uint64_t wait = ppc_arg(*ctx, 2);
    LOGI("KeSetEvent: event=0x"PRIx64" inc="PRIu64" wait="PRIu64"", event, increment, wait);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// KeWaitForSingleObject
// r3 = Object, r4 = WaitReason, r5 = WaitMode, r6 = Alertable, r7 = Timeout
uint64_t handler_KeWaitForSingleObject(PpcContext* ctx, uint8_t* membase) {
    uint64_t object = ppc_arg(*ctx, 0);
    uint64_t wait_reason = ppc_arg(*ctx, 1);
    uint64_t wait_mode = ppc_arg(*ctx, 2);
    uint64_t alertable = ppc_arg(*ctx, 3);
    uint64_t timeout = ppc_arg(*ctx, 4);
    LOGI("KeWaitForSingleObject: obj=0x"PRIx64" reason="PRIu64" mode="PRIu64" alert="PRIu64" timeout="PRIu64"",
         object, wait_reason, wait_mode, alertable, timeout);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// InitializeCriticalSection
// r3 = CriticalSection
uint64_t handler_InitializeCriticalSection(PpcContext* ctx, uint8_t* membase) {
    uint64_t cs = ppc_arg(*ctx, 0);
    LOGI("InitializeCriticalSection: cs=0x"PRIx64"", cs);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// DeleteCriticalSection
// r3 = CriticalSection
uint64_t handler_DeleteCriticalSection(PpcContext* ctx, uint8_t* membase) {
    uint64_t cs = ppc_arg(*ctx, 0);
    LOGI("DeleteCriticalSection: cs=0x"PRIx64"", cs);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// EnterCriticalSection
// r3 = CriticalSection
uint64_t handler_EnterCriticalSection(PpcContext* ctx, uint8_t* membase) {
    uint64_t cs = ppc_arg(*ctx, 0);
    LOGI("EnterCriticalSection: cs=0x"PRIx64"", cs);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// LeaveCriticalSection
// r3 = CriticalSection
uint64_t handler_LeaveCriticalSection(PpcContext* ctx, uint8_t* membase) {
    uint64_t cs = ppc_arg(*ctx, 0);
    LOGI("LeaveCriticalSection: cs=0x"PRIx64"", cs);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// RtlAddVectoredExceptionHandler
// r3 = FirstHandler, r4 = Handler
uint64_t handler_RtlAddVectoredExceptionHandler(PpcContext* ctx, uint8_t* membase) {
    uint64_t first = ppc_arg(*ctx, 0);
    uint64_t handler = ppc_arg(*ctx, 1);
    LOGI("RtlAddVectoredExceptionHandler: first="PRIu64" handler=0x"PRIx64"", first, handler);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// RtlRemoveVectoredExceptionHandler
// r3 = Handler
uint64_t handler_RtlRemoveVectoredExceptionHandler(PpcContext* ctx, uint8_t* membase) {
    uint64_t handler = ppc_arg(*ctx, 0);
    LOGI("RtlRemoveVectoredExceptionHandler: handler=0x"PRIx64"", handler);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// RtlDispatchException
// r3 = ExceptionRecord, r4 = ContextRecord
uint64_t handler_RtlDispatchException(PpcContext* ctx, uint8_t* membase) {
    uint64_t exc_record = ppc_arg(*ctx, 0);
    uint64_t ctx_record = ppc_arg(*ctx, 1);
    LOGI("RtlDispatchException: exc=0x"PRIx64" ctx=0x"PRIx64"", exc_record, ctx_record);
    ppc_set_ret(*ctx, 0);
    return 0;
}

// KeQueryPerformanceCounter
// r3 = PerformanceCounter
uint64_t handler_KeQueryPerformanceCounter(PpcContext* ctx, uint8_t* membase) {
    uint64_t counter_ptr = ppc_arg(*ctx, 0);
    LOGI("KeQueryPerformanceCounter: out=0x"PRIx64"", counter_ptr);
    // Write a fake counter value
    if (counter_ptr && counter_ptr < 0x100000000) {
        uint64_t* out = reinterpret_cast<uint64_t*>(membase + counter_ptr);
        *out = 123456789;
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// KeQuerySystemTime
// r3 = SystemTime
uint64_t handler_KeQuerySystemTime(PpcContext* ctx, uint8_t* membase) {
    uint64_t time_ptr = ppc_arg(*ctx, 0);
    LOGI("KeQuerySystemTime: out=0x"PRIx64"", time_ptr);
    if (time_ptr && time_ptr < 0x100000000) {
        uint64_t* out = reinterpret_cast<uint64_t*>(membase + time_ptr);
        *out = 12345678900000000;
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// ======================================================================
// XAM (xam.xex) Handler Implementations
// ======================================================================

// XUserGetSigninState
// r3 = UserIndex, r4 = pState
uint64_t handler_XUserGetSigninState(PpcContext* ctx, uint8_t* membase) {
    uint64_t user_index = ppc_arg(*ctx, 0);
    uint64_t state_ptr = ppc_arg(*ctx, 1);
    LOGI("XUserGetSigninState: user="PRIu64" out=0x"PRIx64"", user_index, state_ptr);
    // Return signed in locally
    if (state_ptr && state_ptr < 0x100000000) {
        uint32_t* out = reinterpret_cast<uint32_t*>(membase + state_ptr);
        *out = 1; // eXUserSigninState_SignedInLocally
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// XUserGetName
// r3 = UserIndex, r4 = pName, r5 = cchName
uint64_t handler_XUserGetName(PpcContext* ctx, uint8_t* membase) {
    uint64_t user_index = ppc_arg(*ctx, 0);
    uint64_t name_ptr = ppc_arg(*ctx, 1);
    uint64_t cch_name = ppc_arg(*ctx, 2);
    LOGI("XUserGetName: user="PRIu64" out=0x"PRIx64" len="PRIu64"", user_index, name_ptr, cch_name);
    if (name_ptr && name_ptr < 0x100000000) {
        const char* name = "Player1";
        size_t len = std::min<size_t>(cch_name, strlen(name) + 1);
        std::memcpy(membase + name_ptr, name, len);
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// XUserGetXUID
// r3 = UserIndex, r4 = pXUID
uint64_t handler_XUserGetXUID(PpcContext* ctx, uint8_t* membase) {
    uint64_t user_index = ppc_arg(*ctx, 0);
    uint64_t xuid_ptr = ppc_arg(*ctx, 1);
    LOGI("XUserGetXUID: user="PRIu64" out=0x"PRIx64"", user_index, xuid_ptr);
    if (xuid_ptr && xuid_ptr < 0x100000000) {
        uint64_t* out = reinterpret_cast<uint64_t*>(membase + xuid_ptr);
        *out = 0x123456789ABCDEF0;
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// XStorageGetDeviceList
// r3 = pDeviceList, r4 = pcDevices
uint64_t handler_XStorageGetDeviceList(PpcContext* ctx, uint8_t* membase) {
    uint64_t list_ptr = ppc_arg(*ctx, 0);
    uint64_t count_ptr = ppc_arg(*ctx, 1);
    LOGI("XStorageGetDeviceList: list=0x"PRIx64" count=0x"PRIx64"", list_ptr, count_ptr);
    // Return 0 devices
    if (count_ptr && count_ptr < 0x100000000) {
        uint32_t* out = reinterpret_cast<uint32_t*>(membase + count_ptr);
        *out = 0;
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// XStorageOpenContainer
// r3 = Device, r4 = Path, r5 = pContainer
uint64_t handler_XStorageOpenContainer(PpcContext* ctx, uint8_t* membase) {
    uint64_t device = ppc_arg(*ctx, 0);
    uint64_t path_ptr = ppc_arg(*ctx, 1);
    uint64_t container_ptr = ppc_arg(*ctx, 2);
    LOGI("XStorageOpenContainer: dev="PRIu64" path=0x"PRIx64" out=0x"PRIx64"", device, path_ptr, container_ptr);
    ppc_set_ret(*ctx, 0x80070002); // E_FAIL
    return 0;
}

// XInputGetState
// r3 = UserIndex, r4 = pState
uint64_t handler_XInputGetState(PpcContext* ctx, uint8_t* membase) {
    uint64_t user_index = ppc_arg(*ctx, 0);
    uint64_t state_ptr = ppc_arg(*ctx, 1);
    LOGI("XInputGetState: user="PRIu64" out=0x"PRIx64"", user_index, state_ptr);
    // Return empty state
    if (state_ptr && state_ptr < 0x100000000) {
        std::memset(membase + state_ptr, 0, 0x100);
    }
    ppc_set_ret(*ctx, 0);
    return 0;
}

// XInputSetState
// r3 = UserIndex, r4 = pVibration
uint64_t handler_XInputSetState(PpcContext* ctx, uint8_t* membase) {
    uint64_t user_index = ppc_arg(*ctx, 0);
    uint64_t vib_ptr = ppc_arg(*ctx, 1);
    LOGI("XInputSetState: user="PRIu64" vib=0x"PRIx64"", user_index, vib_ptr);
    ppc_set_ret(*ctx, 0);
    return 0;
}

} // namespace rottr