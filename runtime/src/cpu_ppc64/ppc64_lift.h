// ppc64_lift.h - lift decoded PPC64 instructions to a simple, testable IR.
//
// The static recompilation strategy (XenonRecomp/Rosetta style): decode a
// basic block of PPC64, lift each instruction to a target-neutral IR, then a
// later stage emits arm64. Keeping an IR makes the lifter host-testable and
// lets us verify semantics without an arm64 toolchain.
#pragma once

#include "cpu_ppc64/ppc64_decode.h"

#include <cstdint>
#include <string>
#include <vector>

namespace rottr {

enum class IrOp {
    Nop = 0,
    MovImm,   // rd = imm
    MovReg,   // rd = ra
    Add,      // rd = ra + rb
    AddImm,   // rd = ra + imm
    SubFrom,  // rd = rb - ra   (subf)
    Neg,      // rd = -ra
    Mul,      // rd = ra * rb
    And, Or, Xor, Nor,
    AndImm, OrImm, XorImm,
    Load,     // rd = mem[ra + imm]  (8-byte)
    Load8,    // rd = zero-extended byte
    Load16,   // rd = zero-extended half
    Store,    // mem[ra + imm] = rd (8-byte)
    Store8,   // mem[ra + imm] = low byte
    Store16,  // mem[ra + imm] = low half
    CmpImm,   // compare ra vs imm -> cr
    CmpReg,   // compare ra vs rb -> cr
    RotMask,  // rd = rotl32(ra, sh) & mask(mb,me)
    RotInsert, // ra = (ra & ~mask) | (rotl32(rb,sh) & mask)
    Srawi,    // rd = ra >> imm (arithmetic, 32-bit)
    Extsw,    // rd = sign-extend low 32 of ra
    Branch,   // pc = pc + imm
    BranchCond, // conditional branch (bo/bi/bd)
    BranchLink, // bclr/bcctr (return)
    // floating point
    FArith,   // fd = fa <op> fb  (op in imm: 0 add,1 sub,2 mul,3 div)
    FUnary,   // fd = f(ra)      (imm: 0 mr,1 neg,2 abs)
    FCompare, // fcmpu ra, rb -> cr
    FLoad,    // fd = float mem[ra+imm]
    FStore,   // mem[ra+imm] = float fd
    Unknown,
};

struct IrInst {
    IrOp op = IrOp::Nop;
    int rd = 0, ra = 0, rb = 0;
    int64_t imm = 0;
    int bo = 0, bi = 0; // branch condition fields
    uint32_t sh = 0, mb = 0, me = 0; // rotate-mask fields
    uint32_t pc = 0;    // guest PC of the originating PPC instruction
};

// Lift one decoded PPC instruction to IR.
IrInst ppc_lift(const PpcInsn &in, uint32_t pc);

// Lift a basic block (array of big-endian words) until an unconditional branch
// or `count` instructions. Returns the IR plus the number of words consumed.
std::vector<IrInst> ppc_lift_block(const uint32_t *words, size_t count);

const char *ir_op_name(IrOp op);

} // namespace rottr