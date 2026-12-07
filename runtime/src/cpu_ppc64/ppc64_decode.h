// ppc64_decode.h - PowerPC64 (big-endian) instruction decoder.
//
// The Xbox 360 is a PowerPC64 big-endian CPU. This is the front-end of the
// static recompiler: it turns a 4-byte big-endian word into a structured
// instruction. Pure and host-testable; the arm64 lifter consumes `PpcInsn`.
#pragma once

#include <cstdint>
#include <string>

namespace rottr {

enum class PpcForm {
    Invalid = 0,
    IForm,   // addi/addis/li/lis  (D-form)
    DForm,   // lwz/stw/ld/std/addi../cmpwi (D-form)
    BForm,   // branch conditional (bc/b)
    XForm,   // and/or/xor/nand/nor/eq (logical, X-form)
    XOForm,  // add/sub/mull/neg (XO-form)
    MForm,   // rlwinm (M-form)
    AForm,   // floating point (A-form)
};

enum class PpcOp {
    Invalid = 0,
    // D-form
    Addi, Addis, Li, Lis, Cmpi, Cmpl, Addic, AddicRecord,
    // XO-form
    Add, Addo, Subf, Subfo, Subfc, Neg, Nego, Mullw, Mullwo,
    // logical
    And, Or, Xor, Nor, Andi, Ori, Oris, Xori, Xoris, Andis,
    // register compares (X-form, carry their own CR field and L bit)
    Cmpw, Cmpd, Cmplw, Cmpld,
    // loads/stores (D/DS-form); a trailing 'u' is the update form
    Lwz, Lwzu, Lwa, Lbz, Lbzu, Lha, Lhau, Lhzu, Lhz, Ld, Ldu,
    Stw, Stb, Sth, Stwu, Stbu, Sthu, Std, Stdu,
    // indexed loads/stores (X-form)
    Lwzx, Stwx, Lbzx, Stbx,
    // indexed FP loads/stores (X-form)
    Lfsx, Stfsx,
    // M-form / rotates / shifts
    Rlwinm, Rlwimi, Srawi, Sraw, Extsw,
    // extended sign / shifts / divide (X-form / XO-form)
    Extsb, Extsh, Cntlzw, Slw, Srw, Divwu,
    // branches
    B, Bc, Bclr, Bcctr,
    // special-purpose register moves (mflr/mtlr/mtctr/mfspr/mtspr)
    Mfspr, Mtspr,
    // D-form arithmetic / trap
    Mulli, Subfic, Twi,
    // XO-form subtract from extended
    Subfe,
    // VMX128 vector instructions (primary opcode 31)
    VMX128,
    // floating point (A-form, primary 59/63) + FP load/store
    Fadd, Fsub, Fmul, Fdiv, Fmr, Fneg, Fabs, Fcmpu, Lfs, Stfs,
    Fadds, Fmuls, Fdivs, Fmadds,   // single-precision (primary 59)
    Unknown,
};

struct PpcInsn {
    uint32_t raw = 0;      // big-endian word as read
    PpcForm form = PpcForm::Invalid;
    PpcOp op = PpcOp::Invalid;
    int rd = 0, ra = 0, rb = 0; // register fields
    int64_t imm = 0;       // signed immediate / branch displacement
    uint32_t sh = 0, mb = 0, me = 0; // shift forms
    int bo = 0, bi = 0, bd = 0;      // branch fields
    uint8_t lk = 0, aa = 0;          // branch flags
    int rc = 0, oe = 0;
    int crf = 0;                     // target CR field (bits 6-8) of a compare
    int l = 0;                       // L bit: 1 = 64-bit operand size
    int spr = 0;                     // special-purpose register number (LR 8, CTR 9)
};

// Decode one big-endian word (already byte-swapped to host order).
PpcInsn ppc_decode(uint32_t be_word);

// Read a big-endian 32-bit word from a byte pointer.
inline uint32_t ppc_read_be32(const uint8_t *p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// Human-readable name (for logs/tests).
const char *ppc_op_name(PpcOp op);

} // namespace rottr