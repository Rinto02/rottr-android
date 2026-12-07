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
    uint64_t lr = 0;    // link register
    uint64_t ctr = 0;   // count register
    CrField cr[8] = {}; // condition register fields CR0..CR7 (LT/GT/EQ/SO)
    PpcXer xer = {};    // CA (carry) is modelled; SO/OV are carried, always 0 today
    bool halted = false;
};

// Execute one IR instruction. Returns false on an unknown/unsupported op.
bool interp_step(InterpState &st, GuestMemory &mem, const IrInst &ir);

// Execute a lifted block. Stops when control leaves the block (pc changed by a
// branch), when an op is unsupported, or when execution halts. Returns the
// number of instructions executed.
size_t interp_run(InterpState &st, GuestMemory &mem,
                  const std::vector<IrInst> &block);

// Why a run over guest memory stopped.
struct InterpRun {
    uint64_t steps = 0;    // instructions executed
    bool halted = false;   // the program ended on its own (a branch to 0)
    const char *reason = "ok"; // "max_steps", "no code at pc", "undecodable"
};

// Fetch -> lift -> execute, from st.pc until it leaves [origin, origin+size).
// The caller maps guest code at `origin` inside `mem` (the reference model has
// no MMU yet, so addresses are offsets into the guest image plus `origin`).
InterpRun interp_run_mem(InterpState &st, GuestMemory &mem, uint64_t origin,
                         uint64_t max_steps = 1000000);

} // namespace rottr