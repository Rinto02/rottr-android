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
// BR Xn  (return / indirect branch)
uint32_t enc_br(int rn) { return 0xD61F0000u | (uint32_t(rn) << 5); }
} // namespace

bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out) {
    switch (ir.op) {
    case IrOp::Nop:
        out.push_back(0xD503201Fu); // nop
        return true;
    case IrOp::MovImm: {
        uint64_t v = uint64_t(ir.imm);
        out.push_back(enc_movz(ir.rd, uint16_t(v & 0xFFFF)));
        if (v >> 16)
            out.push_back(enc_movk16(ir.rd, uint16_t((v >> 16) & 0xFFFF)));
        return true;
    }
    case IrOp::MovReg:
        out.push_back(enc_orr_reg(ir.rd, 31, ir.ra)); // mov rd, ra (orr rd, xzr, ra)
        return true;
    case IrOp::Add:
        out.push_back(enc_add_reg(ir.rd, ir.ra, ir.rb));
        return true;
    case IrOp::AddImm:
        out.push_back(enc_add_imm(ir.rd, ir.ra, uint16_t(ir.imm)));
        return true;
    case IrOp::SubFrom: // rd = rb - ra
        out.push_back(enc_sub_reg(ir.rd, ir.rb, ir.ra));
        return true;
    case IrOp::Neg: // rd = -ra  => sub rd, xzr, ra
        out.push_back(enc_sub_reg(ir.rd, 31, ir.ra));
        return true;
    case IrOp::Mul:
        out.push_back(enc_mul(ir.rd, ir.ra, ir.rb));
        return true;
    case IrOp::And:
        out.push_back(enc_and_reg(ir.rd, ir.ra, ir.rb));
        return true;
    case IrOp::Or:
        out.push_back(enc_orr_reg(ir.rd, ir.ra, ir.rb));
        return true;
    case IrOp::Xor:
        out.push_back(enc_eor_reg(ir.rd, ir.ra, ir.rb));
        return true;
    case IrOp::Nor: { // rd = ~(ra|rb): orr rd,ra,rb ; orn via mvn not here; use orr then not
        out.push_back(enc_orr_reg(ir.rd, ir.ra, ir.rb));
        // mvn rd, rd  == orn rd, rd, xzr? encode ORN rd, xzr, rd
        out.push_back(0xAA2003E0u | uint32_t(ir.rd)); // orn rd, xzr, rd (rough)
        return true;
    }
    case IrOp::Load: {
        uint32_t off = uint32_t(uint64_t(ir.imm) / 8);
        out.push_back(enc_ldr(ir.rd, ir.ra, off & 0xFFF));
        return true;
    }
    case IrOp::Store: {
        uint32_t off = uint32_t(uint64_t(ir.imm) / 8);
        out.push_back(enc_str(ir.rd, ir.ra, off & 0xFFF));
        return true;
    }
    case IrOp::CmpImm:
        out.push_back(enc_cmp_imm(ir.ra, uint16_t(ir.imm)));
        return true;
    case IrOp::Branch:
        // Unconditional B with 26-bit imm26 (imm/4). Fixups deferred.
        out.push_back(0x14000000u | (uint32_t((ir.imm / 4) & 0x3FFFFFF)));
        return true;
    case IrOp::BranchLink:
        out.push_back(enc_br(30)); // br lr (return)
        return true;
    case IrOp::BranchCond:
        return false; // not emitted yet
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