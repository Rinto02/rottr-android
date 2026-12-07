// ppc64_interp.h - PPC64 reference interpreter over lifted IR.
//
// Executes the IR produced by ppc64_lift against a guest register file and a
// flat guest memory. This is the semantic reference the arm64 emitter is
// cross-checked against. Pure and host-testable.
#pragma once

#include "cpu_ppc64/ppc64_lift.h"
#include "cpu_ppc64/ppc_context.h"
#include "cpu_ppc64/ppc_memory.h"

#include <cstdint>
#include <vector>

namespace rottr {

// Flat big-endian guest memory addressed by 64-bit guest pointers. Byte order
// and bounds checks live in BigEndianMem, the single guest access path.
struct GuestMemory {
    std::vector<uint8_t> bytes;

    void resize(uint64_t n) { bytes.assign(size_t(n), 0); }

    BigEndianMem view() {
        return BigEndianMem(bytes.data(), uint64_t(bytes.size()));
    }
    BigEndianMem view() const {
        return BigEndianMem(const_cast<uint8_t *>(bytes.data()),
                            uint64_t(bytes.size()));
    }

    uint64_t load(uint64_t addr, int size) const {
        return view().load(addr, unsigned(size));
    }
    void store(uint64_t addr, int size, uint64_t v) {
        view().store(addr, unsigned(size), v);
    }
};

struct InterpState {
    uint64_t r[32] = {};
    double f[32] = {};   // FP register file (stored as double)
    uint64_t pc = 0;
    CrField cr[8] = {}; // condition register fields CR0..CR7 (LT/GT/EQ/SO)
    PpcXer xer = {};    // CA (carry) is modelled; SO/OV are carried, always 0 today
    bool halted = false;
};

// Execute one IR instruction. Returns false on an unknown/unsupported op.
bool interp_step(InterpState &st, GuestMemory &mem, const IrInst &ir);

// Execute a lifted block. Stops at Branch/BranchLink (not taken) or halt.
void interp_run(InterpState &st, GuestMemory &mem,
                const std::vector<IrInst> &block);

} // namespace rottr