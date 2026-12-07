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
    Load16S,  // rd = sign-extended half            (lha)
    Load32,   // rd = zero-extended word            (lwz)
    Load32S,  // rd = sign-extended word            (lwa)
    Store,    // mem[ra + imm] = rd (8-byte)
    Store8,   // mem[ra + imm] = low byte
    Store16,  // mem[ra + imm] = low half
    Store32,  // mem[ra + imm] = low word           (stw)
    // Indexed loads/stores (X-form): EA = ra + rb, no immediate
    Load32X,  // rd = zero-extended mem32[ra + rb]  (lwzx)
    Store32X, // mem32[ra + rb] = rd                (stwx)
    Load8X,   // rd = zero-extended mem8[ra + rb]   (lbzx)
    Store8X,  // mem8[ra + rb] = rd                 (stbx)
    CmpImm,   // signed compare ra vs imm -> CR[crf]
    CmpImmU,  // unsigned compare ra vs imm -> CR[crf]
    CmpReg,   // signed compare ra vs rb -> CR[crf]
    CmpRegU,  // unsigned compare ra vs rb -> CR[crf]
    AddCarry, // rd = ra + imm, sets XER.CA         (addic)
    SubfcCarry, // rd = ~ra + rb + 1 = rb - ra, sets XER.CA
    RotMask,  // rd = rotl32(ra, sh) & mask(mb,me)
    RotInsert, // ra = (ra & ~mask) | (rotl32(rb,sh) & mask)
    Srawi,    // rd = ra >> imm (arithmetic, 32-bit)
    Extsw,    // rd = sign-extend low 32 of ra
    // Extended sign / shifts / divide
    ExtSb,    // rd = sign-extend low 8 bits of ra       (extsb)
    ExtSh,    // rd = sign-extend low 16 bits of ra      (extsh)
    ClzW,     // rd = count-leading-zeros_32(ra)         (cntlzw)
    ShlW,     // rd = ra << rb (32-bit logical)          (slw)
    ShrW,     // rd = ra >> rb (32-bit logical)          (srw)
    DivU,     // rd = ra / rb (32-bit unsigned)          (divwu)
    // D-form immediate arithmetic
    MulImm,   // rd = ra * imm (32-bit)                  (mulli)
    SubFromImm, // rd = imm - ra (32-bit)               (subfic)
    // XO-form subtract from extended
    SubfeCarry, // rd = rb - ra + CA - 1 (32-bit)       (subfe)
    // Control flow. `imm` is a byte displacement from pc, or an absolute
    // address when `absolute` (the AA bit) is set; `link` stores pc+4 in LR.
    Branch,     // b/bl                            (bc's unconditional siblings)
    BranchCond, // bc: BO/BI condition, may decrement CTR
    BranchReg,  // bclr/bcctr: target from LR or CTR
    // Special-purpose register moves (only LR/CTR are modelled).
    MovFromLr,  // rd = LR        (mflr)
    MovToLr,    // LR = ra        (mtlr)
    MovToCtr,   // CTR = ra       (mtctr)
    // floating point
    FArith,   // fd = fa <op> fb  (op in imm: 0 add,1 sub,2 mul,3 div)
    FUnary,   // fd = f(ra)      (imm: 0 mr,1 neg,2 abs)
    FCompare, // fcmpu ra, rb -> cr
    FLoad,    // fd = float mem[ra+imm]
    FStore,   // mem[ra+imm] = float fd
        FLoadX,   // rd = float mem32[ra+rb]  (lfsx)
    StoreFX,  // mem32[ra+rb] = rd      (stfsx)
    // Single-precision arithmetic (primary 59)
    FArithSP, // fd = fa <op> fb  (imm: 0=fadds,1=fmuls,2=fdivs,3=fmadds)
    VMX128, // vector instructions (unliftable without llvm-mc)
    Unknown,
};

struct IrInst {
    IrOp op = IrOp::Nop;
    int rd = 0, ra = 0, rb = 0;
    int64_t imm = 0;
    int bo = 0, bi = 0; // branch condition fields
    uint32_t sh = 0, mb = 0, me = 0; // rotate-mask fields
    uint32_t pc = 0;    // guest PC of the originating PPC instruction
    // A5 semantics. `rc` is the record bit (Rc=1 in the encoding): the
    // instruction also writes CR[crf] from its result. `update` is the
    // load/store update form: rA is written back with the effective address.
    // `is64` selects the 64-bit operand size of a compare (the L bit).
    bool rc = false;
    bool update = false;
    bool is64 = false;
    int crf = 0;
    // Control flow: branch-and-link, absolute addressing (AA), and whether a
    // register-indirect branch takes its target from CTR rather than LR.
    bool link = false;
    bool absolute = false;
    bool from_ctr = false;
};

// Lift one decoded PPC instruction to IR.
IrInst ppc_lift(const PpcInsn &in, uint32_t pc);

// Lift a basic block (array of big-endian words) until an unconditional branch
// or `count` instructions. Returns the IR plus the number of words consumed.
std::vector<IrInst> ppc_lift_block(const uint32_t *words, size_t count,
                                   uint32_t base_pc = 0);

const char *ir_op_name(IrOp op);

} // namespace rottr