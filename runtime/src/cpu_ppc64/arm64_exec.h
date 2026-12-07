// arm64_exec.h - run emitted AArch64 code in-memory and observe results.
//
// arm64_execute wraps an emitted block in a prologue/epilogue so the host can
// pass the guest CPU state in and read it back out:
//   * x0 = PpcContext*            (the block's own `mov x28, x0` picks it up)
//   * the block runs              (guest registers live only in memory)
//   * x28 is restored and we return to the host
// This makes emitted code observable and lets tests compare it against the
// reference interpreter, which works on the same guest state. Pure
// (mmap-based), host-testable.
#pragma once

#include "cpu_ppc64/ppc_context.h"

#include <cstdint>
#include <vector>

namespace rottr {

// Run `code` (an arm64_emit_block result) with `ctx` as the guest CPU state.
// Returns false on mmap/mprotect failure.
bool arm64_execute(const std::vector<uint32_t> &code, PpcContext &ctx);

} // namespace rottr
