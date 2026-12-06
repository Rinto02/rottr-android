// arm64_exec.h - run emitted AArch64 code in-memory and observe results.
//
// arm64_execute wraps the emitted block in a small prologue/epilogue so the
// host can pass input registers and read output registers back:
//   * x0 = pointer to Arm64Regs (input x[0..30])
//   * the block runs
//   * x0..x15 are written back into the Arm64Regs struct
// This makes emitted code observable and lets tests compare it to the
// reference interpreter. Pure (mmap-based), host-testable.
#pragma once

#include <cstdint>
#include <vector>

namespace rottr {

struct Arm64Regs {
    uint64_t x[31] = {};
    uint32_t nzcv = 0;
};

// Run `code` (which must end in `br lr`) with the register file in `regs`.
// Input registers are loaded from `regs`; output registers x0..x15 are stored
// back into `regs`. Returns false on mmap/mprotect failure.
bool arm64_execute(const std::vector<uint32_t> &code, Arm64Regs &regs);

} // namespace rottr