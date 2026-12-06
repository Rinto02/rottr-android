// ppc64_interp.h - PPC64 reference interpreter over lifted IR.
//
// Executes the IR produced by ppc64_lift against a guest register file and a
// flat guest memory. This is the semantic reference the arm64 emitter is
// cross-checked against. Pure and host-testable.
#pragma once

#include "cpu_ppc64/ppc64_lift.h"

#include <cstdint>
#include <vector>

namespace rottr {

// Flat little-endian guest memory addressed by 64-bit guest pointers.
struct GuestMemory {
    std::vector<uint8_t> bytes;

    void resize(uint64_t n) { bytes.assign(size_t(n), 0); }

    uint64_t load(uint64_t addr, int size) const {
        uint64_t v = 0;
        for (int i = 0; i < size; ++i)
            v |= uint64_t(bytes[size_t(addr + i)]) << (8 * i);
        return v;
    }
    void store(uint64_t addr, int size, uint64_t v) {
        for (int i = 0; i < size; ++i)
            bytes[size_t(addr + i)] = uint8_t(v >> (8 * i));
    }
};

struct InterpState {
    uint64_t r[32] = {};
    double f[32] = {};   // FP register file (stored as double)
    uint64_t pc = 0;
    uint32_t cr = 0; // condition register (only LT/GT/EQ of cr0 modelled)
    bool halted = false;
};

// Execute one IR instruction. Returns false on an unknown/unsupported op.
bool interp_step(InterpState &st, GuestMemory &mem, const IrInst &ir);

// Execute a lifted block. Stops at Branch/BranchLink (not taken) or halt.
void interp_run(InterpState &st, GuestMemory &mem,
                const std::vector<IrInst> &block);

} // namespace rottr