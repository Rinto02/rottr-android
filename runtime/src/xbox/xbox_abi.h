// xbox_abi.h - Xbox 360 PowerPC64 calling-convention helpers.
//
// The 360 uses the PowerPC64 ELF v1 ABI in big-endian: arguments in r3..r10,
// return in r3, the link register holds the return address, and the CR/LR are
// part of guest state. These helpers are pure and host-testable.
#pragma once

#include <cstdint>
#include "cpu_ppc64/ppc_context.h"

namespace rottr {

// Guest general register file (r0..r31) plus PC/LR/CR, big-endian values.
struct Ppc64Regs {
    uint64_t r[32] = {};
    uint64_t pc = 0;
    uint64_t lr = 0;
    uint32_t cr = 0;
};

// Map the first integer/pointer argument of a guest call (r3 is arg0).
inline uint64_t ppc_arg(const Ppc64Regs &regs, int index) {
    int reg = 3 + index; // r3..r10 hold up to 8 args
    if (reg > 10)
        return 0; // stack args are not modelled yet
    return regs.r[reg];
}

// Overload for PpcContext (which has r[32] as first member)
inline uint64_t ppc_arg(const PpcContext &ctx, int index) {
    int reg = 3 + index; // r3..r10 hold up to 8 args
    if (reg > 10)
        return 0; // stack args are not modelled yet
    return ctx.r[reg];
}

// Set the integer return value (r3).
inline void ppc_set_ret(Ppc64Regs &regs, uint64_t value) { regs.r[3] = value; }

// Overload for PpcContext
inline void ppc_set_ret(PpcContext &ctx, uint64_t value) { ctx.r[3] = value; }

// The 360 ABI passes the first 8 integer args in r3..r10. Returns how many
// register slots are available before spilling to the stack.
int ppc_register_arg_slots();

} // namespace rottr