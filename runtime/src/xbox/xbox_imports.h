// xbox_imports.h - bind a decrypted XEX's import table to the Xbox OS layer.
//
// A retail XEX is decrypted (M0) and its import table deobfuscated (see
// tools/xex_analyze.py --decrypted). This module parses that import table from
// the decrypted image bytes and binds every imported function thunk to a
// registered handler in the Xbox OS layer. Unresolved functions are logged
// "UNIMPL module!function" and bound to a documented failure stub, matching the
// boot-loop method (MASTER_PLAN section 7). Pure and host-testable.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace rottr {

// One imported function: the guest thunk RVA and the resolved handler VA.
// handler == 0 means "unresolved" (logged UNIMPL, calls return failure).
struct BoundImport {
    uint32_t thunk_rva = 0;   // guest RVA of the import thunk slot
    uint64_t handler_va = 0;  // guest VA to branch to (0 = failure stub)
    std::string module;       // owning library, e.g. "xboxkrnl.exe"
    int ordinal = -1;         // index within the module, or -1
};

// Result of binding an image's imports.
struct ImportBinding {
    std::vector<BoundImport> bound;
    std::vector<std::string> unimpl;   // "UNIMPL module!ordinal"
    uint32_t total = 0;                // thunks seen
    uint32_t resolved = 0;             // thunks bound to a real handler
};

// A resolver maps (module, ordinal) -> guest handler VA. Returning 0 leaves the
// import unresolved (logged UNIMPL). The default resolver binds nothing.
using ImportResolver = uint64_t (*)(const std::string &module, int ordinal,
                                   void *ctx);

// Parse the import table of a decrypted XEX2 byte buffer and bind each thunk.
// `image_base` is added to each thunk RVA to form the guest VA the loader will
// patch. `resolver`/`ctx` decide the handler VA (0 => UNIMPL failure stub).
ImportBinding bind_imports(const std::vector<uint8_t> &bytes,
                           uint32_t image_base, ImportResolver resolver,
                           void *ctx);

// The fixed XEX import-table deobfuscation key.
constexpr uint32_t kImportKey = 0x1844u;

} // namespace rottr