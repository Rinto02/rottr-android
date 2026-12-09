// test_xbox_import_resolver.cpp - test the Xbox import resolver

#include "xbox/xbox_import_resolver.h"
#include "xbox/xbox_imports.h"
#include "test_common.h"

#include <string>

using namespace rottr;

static void run() {
    // Test the resolver with known modules
    uint64_t va;
    
    // XBOXKRNL imports
    va = xbox_import_resolver("XBOXKRNL", 0, nullptr);  // MmAllocatePhysicalMemory
    CHECK(va != 0);
    CHECK(va >= 0x90000000);
    
    va = xbox_import_resolver("XBOXKRNL", 10, nullptr); // KeDelayExecutionThread
    CHECK(va != 0);
    
    va = xbox_import_resolver("XBOXKRNL", 99, nullptr); // Unknown ordinal
    CHECK(va == 0);
    
    // xam.xex imports
    va = xbox_import_resolver("xam.xex", 0, nullptr);   // XUserGetSigninState
    CHECK(va != 0);
    
    va = xbox_import_resolver("xam.xex", 20, nullptr);  // XInputGetState
    CHECK(va != 0);
    
    va = xbox_import_resolver("xam.xex", 99, nullptr);  // Unknown ordinal
    CHECK(va == 0);
    
    // D3D9LTCG
    va = xbox_import_resolver("D3D9LTCG", 0, nullptr);
    CHECK(va != 0);
    
    // Unknown module
    va = xbox_import_resolver("UNKNOWN_MODULE", 0, nullptr);
    CHECK(va == 0);
    
    // Test that handler functions can be called without crashing
    // (We can't easily test the actual handlers without a full PpcContext setup)
    std::printf("All import resolver tests passed\n");
}

TEST_MAIN("xbox_import_resolver")