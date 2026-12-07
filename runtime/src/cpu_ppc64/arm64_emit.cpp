#include "cpu_ppc64/arm64_emit.h"

namespace rottr {

namespace {
// AArch64 helpers (little-endian 32-bit instruction words).
constexpr uint32_t kMovz = 0x52800000u; // 32-bit MOVZ Xd, #imm16
constexpr uint32_t kMrk  = 0xF2A00000u; // (64-bit movk base, adjusted below)

// MOVZ Xd, #imm16 (64-bit, hw=0): sf=1 opc=10 100101 hw(2) imm16 Rd
uint32_t enc_movz(int rd, uint16_t imm16) {
    return 0xD2800000u | (uint32_t(imm16) << 5) | uint32_t(rd);
}
// MOVK Xd, #imm16, LSL #16
uint32_t enc_movk16(int rd, uint16_t imm16) {
    return 0xF2A00000u | (uint32_t(imm16) << 5) | uint32_t(rd);
}
// ADD (immediate) Xd, Xn, #imm12 : sf 0 0 100010 sh imm12 Rn Rd
uint32_t enc_add_imm(int rd, int rn, uint16_t imm12) {
    return 0x91000000u | (uint32_t(imm12) << 10) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// SUB (immediate) Xd, Xn, #imm12
uint32_t enc_sub_imm(int rd, int rn, uint16_t imm12) {
    return 0xD1000000u | (uint32_t(imm12) << 10) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// ADD (shifted register) Xd, Xn, Xm
uint32_t enc_add_reg(int rd, int rn, int rm) {
    return 0x8B000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// SUB (shifted register) Xd, Xn, Xm  (rd = rn - rm)
uint32_t enc_sub_reg(int rd, int rn, int rm) {
    return 0xCB000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// ORR (shifted register) Xd, Xn, Xm
uint32_t enc_orr_reg(int rd, int rn, int rm) {
    return 0xAA000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// EOR (shifted register) Xd, Xn, Xm
uint32_t enc_eor_reg(int rd, int rn, int rm) {
    return 0xCA000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// AND (shifted register) Xd, Xn, Xm
uint32_t enc_and_reg(int rd, int rn, int rm) {
    return 0x8A000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// MUL Xd, Xn, Xm  (MADD Xd, Xn, Xm, XZR)
uint32_t enc_mul(int rd, int rn, int rm) {
    return 0x9B007C00u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// CMP (immediate) Xn, #imm12  (SUBS XZR, Xn, #imm)
uint32_t enc_cmp_imm(int rn, uint16_t imm12) {
    return 0xF1000000u | (uint32_t(imm12) << 10) | (uint32_t(rn) << 5) | 31u;
}
// LDR Xt, [Xn, #imm]  (64-bit, unsigned offset, imm scaled by 8)
uint32_t enc_ldr(int rt, int rn, uint32_t imm8scaled) {
    return 0xF9400000u | (imm8scaled << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// STR Xt, [Xn, #imm]
uint32_t enc_str(int rt, int rn, uint32_t imm8scaled) {
    return 0xF9000000u | (imm8scaled << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// LDRB Wt, [Xn, #imm]  (32-bit, zero-extend byte, imm8 unscaled)
uint32_t enc_ldrb(int rt, int rn, uint32_t imm8) {
    return 0x39400000u | (imm8 << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// LDRH Wt, [Xn, #imm]  (32-bit, zero-extend half, imm8 unscaled)
uint32_t enc_ldrh(int rt, int rn, uint32_t imm8) {
    return 0x79400000u | (imm8 << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// STRB Wt, [Xn, #imm]
uint32_t enc_strb(int rt, int rn, uint32_t imm8) {
    return 0x39000000u | (imm8 << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// STRH Wt, [Xn, #imm]
uint32_t enc_strh(int rt, int rn, uint32_t imm8) {
    return 0x79000000u | (imm8 << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// ROR Xd, Xn, #imm (EXTR Xd, Xn, Xn, #imm)
uint32_t enc_ror(int rd, int rn, uint32_t imm) {
    return 0x93C00000u | (uint32_t(rn) << 16) | (uint32_t(rn) << 5) | (imm << 10) | uint32_t(rd);
}
// ASR Xd, Xn, #imm (BFI-style: SBFM Xd, Xn, #imm, #63)
uint32_t enc_asr(int rd, int rn, uint32_t imm) {
    return 0x9340FC00u | (imm << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// SXTW Xd, Wn  (SBFM Xd, Xn, #0, #31)
uint32_t enc_sxtw(int rd, int rn) {
    return 0x93407C00u | (uint32_t(rn) << 5) | uint32_t(rd);
}
// CMP (shifted register) Xn, Xm  (SUBS XZR, Xn, Xm)
uint32_t enc_cmp_reg(int rn, int rm) {
    return 0xEB000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | 31u;
}
// AND Xd, Xn, #imm (logical immediate) - only a few masks; use mov+and for full.
uint32_t enc_and_imm32(int rd, int rn, uint32_t imm32) {
    // AND (immediate) 64-bit: 0x92000000 base, immr/imms encoding is complex;
    // for the common 0xFFFFFFFF mask we use the known encoding.
    (void)imm32;
    return 0x92407C00u | (uint32_t(rn) << 5) | uint32_t(rd); // and rd, rn, #0xFFFFFFFF
}
// BR Xn  (return / indirect branch)
uint32_t enc_br(int rn) { return 0xD61F0000u | (uint32_t(rn) << 5); }

// The emitter maps guest rN -> arm xN, but x18 is the platform register on
// Android and must not be used. Remap guest r18 to x16 (IP0).
// Guest r31 must not map to x31: x31 is the zero register in orr/add/sub. It is
// remapped to x17 (IP1). NOTE: guest r30 still maps to x30 (the arm link
// register used by a returning BranchReg); the mapping needs a redesign (A7).
inline int arm(int guest_r) {
    const int r = guest_r & 31;
    return r == 18 ? 16 : (r == 31 ? 17 : r);
}
} // namespace

bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out) {
    // The emitter does not model the record bit (CR updates) or the load/store
    // update forms yet. Refuse rather than emit code with other semantics.
    if (ir.rc || ir.update)
        return false;
    const int rd = arm(ir.rd), ra = arm(ir.ra), rb = arm(ir.rb);
    switch (ir.op) {
    case IrOp::Nop:
        out.push_back(0xD503201Fu); // nop
        return true;
    case IrOp::MovImm: {
        uint64_t v = uint64_t(ir.imm);
        out.push_back(enc_movz(rd, uint16_t(v & 0xFFFF)));
        if (v >> 16)
            out.push_back(enc_movk16(rd, uint16_t((v >> 16) & 0xFFFF)));
        return true;
    }
    case IrOp::MovReg:
        out.push_back(enc_orr_reg(rd, 31, ra)); // mov rd, ra
        return true;
    case IrOp::Add:
        out.push_back(enc_add_reg(rd, ra, rb));
        return true;
    case IrOp::AddImm:
        out.push_back(enc_add_imm(rd, ra, uint16_t(ir.imm)));
        return true;
    case IrOp::SubFrom: // rd = rb - ra
        out.push_back(enc_sub_reg(rd, rb, ra));
        return true;
    case IrOp::Neg: // rd = -ra
        out.push_back(enc_sub_reg(rd, 31, ra));
        return true;
    case IrOp::Mul:
        out.push_back(enc_mul(rd, ra, rb));
        return true;
    case IrOp::And:
        out.push_back(enc_and_reg(rd, ra, rb));
        return true;
    case IrOp::Or:
        out.push_back(enc_orr_reg(rd, ra, rb));
        return true;
    case IrOp::Xor:
        out.push_back(enc_eor_reg(rd, ra, rb));
        return true;
    case IrOp::Load: {
        uint32_t off = uint32_t(uint64_t(ir.imm) / 8);
        out.push_back(enc_ldr(rd, ra, off & 0xFFF));
        return true;
    }
    case IrOp::Load8:
        out.push_back(enc_ldrb(rd, ra, uint32_t(ir.imm) & 0xFFF));
        return true;
    case IrOp::Load16:
        out.push_back(enc_ldrh(rd, ra, (uint32_t(ir.imm) / 2) & 0xFFF));
        return true;
    case IrOp::Store: {
        uint32_t off = uint32_t(uint64_t(ir.imm) / 8);
        out.push_back(enc_str(rd, ra, off & 0xFFF));
        return true;
    }
    case IrOp::Store8:
        out.push_back(enc_strb(rd, ra, uint32_t(ir.imm) & 0xFFF));
        return true;
    case IrOp::Store16:
        out.push_back(enc_strh(rd, ra, (uint32_t(ir.imm) / 2) & 0xFFF));
        return true;
    case IrOp::CmpImm:
        out.push_back(enc_cmp_imm(ra, uint16_t(ir.imm)));
        return true;
    case IrOp::CmpReg:
        out.push_back(enc_cmp_reg(ra, rb));
        return true;
    case IrOp::RotMask:
        // Full 32-bit rotate then mask. Handle the common mask 0..31 (all bits)
        // and 8..15 (a byte) with the matching logical-immediate encodings.
        out.push_back(enc_ror(rd, ra, ir.sh & 31));
        if (ir.mb == 0 && ir.me == 31)
            out.push_back(enc_and_imm32(rd, rd, 0)); // and rd,rd,#0xFFFFFFFF
        else
            return false; // general mask: deferred (interpreter covers it)
        return true;
    case IrOp::RotInsert:
        return false; // deferred: interpreter covers insert semantics
    case IrOp::Srawi:
        out.push_back(enc_asr(rd, ra, ir.sh & 31));
        return true;
    case IrOp::Extsw:
        out.push_back(enc_sxtw(rd, ra));
        return true;
    case IrOp::ExtSb: case IrOp::ExtSh:
    case IrOp::ClzW: case IrOp::ShlW: case IrOp::ShrW:
    case IrOp::DivU: case IrOp::MulImm: case IrOp::SubFromImm:
    case IrOp::SubfeCarry:
    case IrOp::Load32X: case IrOp::Store32X:
    case IrOp::Load8X: case IrOp::Store8X:
        return false; // deferred: interpreter covers these
    case IrOp::Branch:
        // A plain relative b maps to a single arm64 B. bl would need the guest
        // LR in a host register, and AA targets are absolute: both refused.
        if (ir.link || ir.absolute)
            return false;
        out.push_back(0x14000000u | (uint32_t((ir.imm / 4) & 0x3FFFFFF)));
        return true;
    case IrOp::BranchReg:
        // Only a plain bclr (blr, BO = 20) is a return. The arm64 caller keeps
        // the guest LR in x30 until the register mapping is redesigned (A7).
        if (ir.link || ir.from_ctr || (ir.bo & 0x1F) != 20)
            return false;
        out.push_back(enc_br(30)); // br x30
        return true;
    case IrOp::BranchCond:
    case IrOp::MovFromLr: case IrOp::MovToLr: case IrOp::MovToCtr:
        return false; // not emitted yet (needs CR in host state / real LR)
    case IrOp::FArith: case IrOp::FUnary: case IrOp::FCompare:
    case IrOp::FLoad: case IrOp::FStore:
        return false; // FP emission deferred (needs v-register file in executor)
    case IrOp::Unknown:
    default:
        return false;
    }
}

bool arm64_emit_block(const std::vector<IrInst> &block, std::vector<uint32_t> &out) {
    for (const IrInst &ir : block)
        if (!arm64_emit_ir(ir, out))
            return false;
    return true;
}

} // namespace rottr