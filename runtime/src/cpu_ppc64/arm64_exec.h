// arm64_exec.h - run emitted AArch64 blocks in-memory (aarch64 hosts only).
//
// An emitted block is a leaf function void(PpcContext *, uint8_t *membase), see
// arm64_emit.h. arm64_execute maps it executable, calls it, and unmaps it. Used
// by the tests to compare emitted code with the reference interpreter.
#pragma once

#include "cpu_ppc64/ppc_context.h"

#include <cstdint>
#include <vector>

namespace rottr {

// True when this build can execute AArch64 code (an aarch64 host).
constexpr bool arm64_exec_supported() {
#if defined(__aarch64__)
    return true;
#else
    return false;
#endif
}

// Run `code` with x0 = &ctx and x1 = membase. `code` must end in `ret`.
// Returns false if the host is not aarch64 or on mmap/mprotect failure.
bool arm64_execute(const std::vector<uint32_t> &code, PpcContext &ctx,
                   uint8_t *membase);

} // namespace rottr
