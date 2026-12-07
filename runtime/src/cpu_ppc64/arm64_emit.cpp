#include "cpu_ppc64/arm64_emit.h"

#include "cpu_ppc64/ppc_context.h"

#include <cstddef>

namespace rottr {

namespace {

// ---- Calling convention (see arm64_emit.h) --------------------------------
// x28 holds the PpcContext pointer for the whole block and is callee-saved, so
// the host only has to preserve it once. Guest rN lives at
// offsetof(PpcContext, r) + N*8 and is only ever touched through memory.
// x9..x11 are caller-saved scratch.
constexpr int kCtx = 28;
constexpr int kEa = 9;   // effective address / first operand
constexpr int kTmp = 10; // second operand
constexpr int kVal = 11; // result
constexpr uint32_t kNop = 0xD503201Fu;
constexpr uint32_t kRet = 0xD65F03C0u;

static_assert(offsetof(PpcContext, r) == 0,
              "guest GPRs must stay at the start of PpcContext");

// ---- Encoders (little-endian 32-bit AArch64 words) ------------------------
// MOVZ/MOVK Xd, #imm16, LSL #(16*hw)
uint32_t enc_movz(int rd, uint16_t imm16, int hw = 0) {
    return 0xD2800000u | (uint32_t(hw) << 21) | (uint32_t(imm16) << 5) | uint32_t(rd);
}
uint32_t enc_movk(int rd, uint16_t imm16, int hw = 0) {
    return 0xF2800000u | (uint32_t(hw) << 21) | (uint32_t(imm16) << 5) | uint32_t(rd);
}
// ADD/SUB (shifted register) Xd, Xn, Xm
uint32_t enc_add_reg(int rd, int rn, int rm) {
    return 0x8B000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t enc_sub_reg(int rd, int rn, int rm) {
    return 0xCB000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// ORR/EOR/AND (shifted register) Xd, Xn, Xm
uint32_t enc_orr_reg(int rd, int rn, int rm) {
    return 0xAA000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t enc_eor_reg(int rd, int rn, int rm) {
    return 0xCA000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t enc_and_reg(int rd, int rn, int rm) {
    return 0x8A000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// MUL Xd, Xn, Xm  (MADD Xd, Xn, Xm, XZR)
uint32_t enc_mul(int rd, int rn, int rm) {
    return 0x9B007C00u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
// CMP (shifted register) Xn, Xm  (SUBS XZR, Xn, Xm)
uint32_t enc_cmp_reg(int rn, int rm) {
    return 0xEB000000u | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | 31u;
}
// LDR/STR Xt, [Xn, #byte_off]  (unsigned offset, scaled by 8)
uint32_t enc_ldr_x(int rt, int rn, uint32_t byte_off) {
    return 0xF9400000u | ((byte_off / 8) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
uint32_t enc_str_x(int rt, int rn, uint32_t byte_off) {
    return 0xF9000000u | ((byte_off / 8) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// LDR/STR Wt, [Xn, #byte_off]  (unsigned offset, scaled by 4)
uint32_t enc_ldr_w(int rt, int rn, uint32_t byte_off) {
    return 0xB9400000u | ((byte_off / 4) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
uint32_t enc_str_w(int rt, int rn, uint32_t byte_off) {
    return 0xB9000000u | ((byte_off / 4) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// LDRB/LDRH/STRB/STRH Wt, [Xn, #byte_off]
uint32_t enc_ldrb(int rt, int rn, uint32_t byte_off) {
    return 0x39400000u | (byte_off << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
uint32_t enc_strb(int rt, int rn, uint32_t byte_off) {
    return 0x39000000u | (byte_off << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
uint32_t enc_ldrh(int rt, int rn, uint32_t byte_off) {
    return 0x79400000u | ((byte_off / 2) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
uint32_t enc_strh(int rt, int rn, uint32_t byte_off) {
    return 0x79000000u | ((byte_off / 2) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// REV/REV16 Wd, Wn ; REV Xd, Xn
uint32_t enc_rev_w(int rd, int rn) {
    return 0x5AC00800u | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t enc_rev16_w(int rd, int rn) {
    return 0x5AC00400u | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t enc_rev_x(int rd, int rn) {
    return 0xDAC00C00u | (uint32_t(rn) << 5) | uint32_t(rd);
}
// SXTH/SXTW Xd, Wn  (SBFM Xd, Xn, #0, #15 / #31)
uint32_t enc_sxth(int rd, int rn) {
    return 0x93403C00u | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t enc_sxtw(int rd, int rn) {
    return 0x93407C00u | (uint32_t(rn) << 5) | uint32_t(rd);
}
// EXTR Wd, Wn, Wn, #lsb  (ROR Wd, Wn, #lsb)
uint32_t enc_ror_w(int rd, int rn, uint32_t lsb) {
    return 0x13800000u | (uint32_t(rn) << 16) | (uint32_t(rn) << 5) |
           ((lsb & 31u) << 10) | uint32_t(rd);
}

// ---- PpcContext access helpers -------------------------------------------
bool gpr_off(int guest_reg, uint32_t &byte_off) {
    if (guest_reg < 0 || guest_reg > 31)
        return false;
    byte_off = uint32_t(offsetof(PpcContext, r) + size_t(guest_reg) * sizeof(uint64_t));
    return true;
}

// Load a guest GPR into host register `host`.
bool emit_ldr_gpr(std::vector<uint32_t> &out, int host, int guest_reg) {
    uint32_t off = 0;
    if (!gpr_off(guest_reg, off))
        return false;
    out.push_back(enc_ldr_x(host, kCtx, off));
    return true;
}

// Store host register `host` into a guest GPR.
bool emit_str_gpr(std::vector<uint32_t> &out, int host, int guest_reg) {
    uint32_t off = 0;
    if (!gpr_off(guest_reg, off))
        return false;
    out.push_back(enc_str_x(host, kCtx, off));
    return true;
}

// Materialise a 64-bit constant in a host register.
void emit_load_imm(std::vector<uint32_t> &out, int rd, uint64_t v) {
    bool first = true;
    for (int hw = 0; hw < 4; ++hw) {
        const uint16_t part = uint16_t(v >> (16 * hw));
        if (!part)
            continue;
        out.push_back(first ? enc_movz(rd, part, hw) : enc_movk(rd, part, hw));
        first = false;
    }
    if (first) // v == 0
        out.push_back(enc_movz(rd, 0, 0));
}

// Effective address ra + imm into x9 (the guest addressing rule the
// interpreter uses).
void emit_ea(std::vector<uint32_t> &out, const IrInst &ir) {
    emit_ldr_gpr(out, kEa, ir.ra);
    if (ir.imm) {
        emit_load_imm(out, kTmp, uint64_t(ir.imm));
        out.push_back(enc_add_reg(kEa, kEa, kTmp));
    }
}

// Emit `op x11, x9, x10` plus store the result into guest rd: the shape of
// every two-source integer op.
bool emit_binop(std::vector<uint32_t> &out, const IrInst &ir, uint32_t op) {
    if (!emit_ldr_gpr(out, kEa, ir.ra) || !emit_ldr_gpr(out, kTmp, ir.rb))
        return false;
    out.push_back(op | (uint32_t(kTmp) << 16) | (uint32_t(kEa) << 5) | uint32_t(kVal));
    return emit_str_gpr(out, kVal, ir.rd);
}

} // namespace

bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out) {
    // The emitter does not model the record bit (CR updates) or the load/store
    // update forms yet. Refuse rather than emit code with other semantics.
    if (ir.rc || ir.update)
        return false;

    std::vector<uint32_t> local; // emitted atomically: `out` untouched on failure
    std::vector<uint32_t> &o = local;

    switch (ir.op) {
    case IrOp::Nop:
        o.push_back(kNop);
        break;
    case IrOp::MovImm: {
        emit_load_imm(o, kVal, uint64_t(ir.imm));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    }
    case IrOp::MovReg:
        if (!emit_ldr_gpr(o, kVal, ir.ra) || !emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Add:
        if (!emit_binop(o, ir, enc_add_reg(0, 0, 0)))
            return false;
        break;
    case IrOp::AddImm:
        if (!emit_ldr_gpr(o, kEa, ir.ra))
            return false;
        emit_load_imm(o, kTmp, uint64_t(ir.imm));
        o.push_back(enc_add_reg(kVal, kEa, kTmp));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::SubFrom: // rd = rb - ra
        if (!emit_ldr_gpr(o, kEa, ir.ra) || !emit_ldr_gpr(o, kTmp, ir.rb))
            return false;
        o.push_back(enc_sub_reg(kVal, kTmp, kEa));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Neg: // rd = -ra
        if (!emit_ldr_gpr(o, kEa, ir.ra))
            return false;
        o.push_back(enc_sub_reg(kVal, 31, kEa)); // sub x11, xzr, x9
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Mul:
        if (!emit_binop(o, ir, enc_mul(0, 0, 0)))
            return false;
        break;
    case IrOp::And:
        if (!emit_binop(o, ir, enc_and_reg(0, 0, 0)))
            return false;
        break;
    case IrOp::Or:
        if (!emit_binop(o, ir, enc_orr_reg(0, 0, 0)))
            return false;
        break;
    case IrOp::Xor:
        if (!emit_binop(o, ir, enc_eor_reg(0, 0, 0)))
            return false;
        break;

    // ---- memory: big-endian guest order, byte-swapped in the emitter -------
    case IrOp::Load: // 8 bytes
        emit_ea(o, ir);
        o.push_back(enc_ldr_x(kVal, kEa, 0));
        o.push_back(enc_rev_x(kVal, kVal));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Load8:
        emit_ea(o, ir);
        o.push_back(enc_ldrb(kVal, kEa, 0));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Load16:
        emit_ea(o, ir);
        o.push_back(enc_ldrh(kVal, kEa, 0));
        o.push_back(enc_rev16_w(kVal, kVal));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Load16S:
        emit_ea(o, ir);
        o.push_back(enc_ldrh(kVal, kEa, 0));
        o.push_back(enc_rev16_w(kVal, kVal));
        o.push_back(enc_sxth(kVal, kVal));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Load32:
        emit_ea(o, ir);
        o.push_back(enc_ldr_w(kVal, kEa, 0));
        o.push_back(enc_rev_w(kVal, kVal));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Load32S:
        emit_ea(o, ir);
        o.push_back(enc_ldr_w(kVal, kEa, 0));
        o.push_back(enc_rev_w(kVal, kVal));
        o.push_back(enc_sxtw(kVal, kVal));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::Store: // 8 bytes
        emit_ea(o, ir);
        if (!emit_ldr_gpr(o, kVal, ir.rd))
            return false;
        o.push_back(enc_rev_x(kVal, kVal));
        o.push_back(enc_str_x(kVal, kEa, 0));
        break;
    case IrOp::Store8:
        emit_ea(o, ir);
        if (!emit_ldr_gpr(o, kVal, ir.rd))
            return false;
        o.push_back(enc_strb(kVal, kEa, 0));
        break;
    case IrOp::Store16:
        emit_ea(o, ir);
        if (!emit_ldr_gpr(o, kVal, ir.rd))
            return false;
        o.push_back(enc_rev16_w(kVal, kVal));
        o.push_back(enc_strh(kVal, kEa, 0));
        break;
    case IrOp::Store32:
        emit_ea(o, ir);
        if (!emit_ldr_gpr(o, kVal, ir.rd))
            return false;
        o.push_back(enc_rev_w(kVal, kVal));
        o.push_back(enc_str_w(kVal, kEa, 0));
        break;

    case IrOp::CmpImm:
        // CR is not modelled in emitted code yet (no conditional branch is
        // emitted either); compute the comparison without storing a result.
        if (!emit_ldr_gpr(o, kEa, ir.ra))
            return false;
        emit_load_imm(o, kTmp, uint64_t(ir.imm));
        o.push_back(enc_cmp_reg(kEa, kTmp));
        break;
    case IrOp::CmpReg:
        if (!emit_ldr_gpr(o, kEa, ir.ra) || !emit_ldr_gpr(o, kTmp, ir.rb))
            return false;
        o.push_back(enc_cmp_reg(kEa, kTmp));
        break;
    case IrOp::RotMask: {
        // 32-bit rotate then mask; accepting only "all 32 bits" for now.
        if (ir.mb != 0 || ir.me != 31)
            return false;
        if (!emit_ldr_gpr(o, kEa, ir.ra))
            return false;
        o.push_back(enc_ror_w(kVal, kEa, ir.sh));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    }
    case IrOp::Srawi: { // arithmetic 32-bit shift, sign-extended to 64
        if (!emit_ldr_gpr(o, kEa, ir.ra))
            return false;
        o.push_back(0x13000000u | ((ir.sh & 31u) << 16) | (31u << 10) |
                    (uint32_t(kEa) << 5) | uint32_t(kVal)); // sbfm w11, w9, #sh, #31
        o.push_back(enc_sxtw(kVal, kVal));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    }
    case IrOp::Extsw:
        if (!emit_ldr_gpr(o, kEa, ir.ra))
            return false;
        o.push_back(enc_sxtw(kVal, kEa));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;

    // ---- special registers live in PpcContext too --------------------------
    case IrOp::MovFromLr: // rd = LR
        o.push_back(enc_ldr_x(kVal, kCtx, uint32_t(offsetof(PpcContext, lr))));
        if (!emit_str_gpr(o, kVal, ir.rd))
            return false;
        break;
    case IrOp::MovToLr: // LR = ra
        if (!emit_ldr_gpr(o, kVal, ir.ra))
            return false;
        o.push_back(enc_str_x(kVal, kCtx, uint32_t(offsetof(PpcContext, lr))));
        break;
    case IrOp::MovToCtr: // CTR = ra
        if (!emit_ldr_gpr(o, kVal, ir.ra))
            return false;
        o.push_back(enc_str_x(kVal, kCtx, uint32_t(offsetof(PpcContext, ctr))));
        break;

    case IrOp::Branch:
        // A plain relative b maps to a single arm64 B. A link branch needs the
        // guest LR in context plus a block runner that follows the call, and
        // AA targets are absolute: both refused.
        if (ir.link || ir.absolute)
            return false;
        o.push_back(0x14000000u | (uint32_t((ir.imm / 4) & 0x3FFFFFF)));
        break;
    case IrOp::BranchReg:
        // Only a plain bclr (blr, BO = 20) is a return: the guest LR is the
        // host return address, so the block returns to its caller.
        if (ir.link || ir.from_ctr || (ir.bo & 0x1F) != 20)
            return false;
        o.push_back(kRet);
        break;

    case IrOp::RotInsert:
    case IrOp::ExtSb: case IrOp::ExtSh:
    case IrOp::ClzW: case IrOp::ShlW: case IrOp::ShrW:
    case IrOp::DivU: case IrOp::MulImm: case IrOp::SubFromImm:
    case IrOp::SubfeCarry:
    case IrOp::Load32X: case IrOp::Store32X:
    case IrOp::Load8X: case IrOp::Store8X:
    case IrOp::CmpImmU: case IrOp::CmpRegU:
    case IrOp::Nor: case IrOp::AndImm: case IrOp::OrImm: case IrOp::XorImm:
    case IrOp::AddCarry: case IrOp::SubfcCarry:
    case IrOp::BranchCond:
    case IrOp::FArith: case IrOp::FUnary: case IrOp::FCompare:
    case IrOp::FLoad: case IrOp::FStore: case IrOp::FLoadX: case IrOp::StoreFX:
    case IrOp::FArithSP:
    case IrOp::VMX128:
    case IrOp::Unknown:
    default:
        return false; // deferred: interpreter covers these
    }

    out.insert(out.end(), o.begin(), o.end());
    return true;
}

bool arm64_emit_block(const std::vector<IrInst> &block, std::vector<uint32_t> &out) {
    std::vector<uint32_t> code;
    code.push_back(enc_orr_reg(kCtx, 31, 0)); // mov x28, x0  (ctx pointer)
    for (const IrInst &ir : block) {
        if (!arm64_emit_ir(ir, code))
            return false;
    }
    code.push_back(kRet); // block returns to the host runner
    out.insert(out.end(), code.begin(), code.end());
    return true;
}

} // namespace rottr
