// xbox_import_resolver.h - Xbox kernel/XAM import resolver and handlers.
//
// Provides actual implementations for the Xbox 360 kernel and XAM imports
// that the game uses during startup. Each handler is called with the
// PpcContext and guest memory base, matching the emitter ABI.

#pragma once

#include <cstdint>
#include <string>

namespace rottr {

struct PpcContext;

// Import resolver function signature.
// Returns a guest VA (handler address) for the given module and ordinal.
// Return 0 to leave the import unresolved (will be logged as UNIMPL).
using ImportResolver = uint64_t (*)(const std::string &module, int ordinal, void *ctx);

// The default import resolver that provides handlers for known imports.
// Pass this to bind_imports() as the resolver.
uint64_t xbox_import_resolver(const std::string &module, int ordinal, void *ctx);

// Handler functions for Xbox kernel (XBOXKRNL) imports.
// These are called with (PpcContext* ctx, uint8_t* membase).
// Return value goes in r3 (guest).

// Memory management
uint64_t handler_MmAllocatePhysicalMemory(PpcContext*, uint8_t*);
uint64_t handler_MmFreePhysicalMemory(PpcContext*, uint8_t*);
uint64_t handler_MmMapIoSpace(PpcContext*, uint8_t*);
uint64_t handler_MmUnmapIoSpace(PpcContext*, uint8_t*);

// Thread/synchronization
uint64_t handler_KeDelayExecutionThread(PpcContext*, uint8_t*);
uint64_t handler_KeSetEvent(PpcContext*, uint8_t*);
uint64_t handler_KeWaitForSingleObject(PpcContext*, uint8_t*);
uint64_t handler_InitializeCriticalSection(PpcContext*, uint8_t*);
uint64_t handler_DeleteCriticalSection(PpcContext*, uint8_t*);
uint64_t handler_EnterCriticalSection(PpcContext*, uint8_t*);
uint64_t handler_LeaveCriticalSection(PpcContext*, uint8_t*);

// Exception handling
uint64_t handler_RtlAddVectoredExceptionHandler(PpcContext*, uint8_t*);
uint64_t handler_RtlRemoveVectoredExceptionHandler(PpcContext*, uint8_t*);
uint64_t handler_RtlDispatchException(PpcContext*, uint8_t*);

// Time
uint64_t handler_KeQueryPerformanceCounter(PpcContext*, uint8_t*);
uint64_t handler_KeQuerySystemTime(PpcContext*, uint8_t*);

// XAM (xam.xex) handlers
// User/profile
uint64_t handler_XUserGetSigninState(PpcContext*, uint8_t*);
uint64_t handler_XUserGetName(PpcContext*, uint8_t*);
uint64_t handler_XUserGetXUID(PpcContext*, uint8_t*);

// Storage
uint64_t handler_XStorageGetDeviceList(PpcContext*, uint8_t*);
uint64_t handler_XStorageOpenContainer(PpcContext*, uint8_t*);

// Input
uint64_t handler_XInputGetState(PpcContext*, uint8_t*);
uint64_t handler_XInputSetState(PpcContext*, uint8_t*);

} // namespace rottr