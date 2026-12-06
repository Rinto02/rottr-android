#include "cpu_ppc64/ppc64_decode.h"

namespace rottr {

// Sign-extend the low `bits` of `v`.
static int64_t sext(uint32_t v, int bits) {
    uint32_t m = 1u << (bits - 1);
    v &= (bits == 32) ? 0xFFFFFFFFu : ((1u << bits) - 1u);
    return (int64_t)((v ^ m) - m);
}

// Handles X-form / XO-form / M-form / branch (defined below).
PpcInsn ppc_decode_ext(PpcInsn &in, uint32_t op, int rd, int ra, int rb);

PpcInsn ppc_decode(uint32_t w) {
    PpcInsn in;
    in.raw = w;
    const uint32_t op = w >> 26; // primary opcode (6 bits)
    auto d_imm = [&]() { return sext(w & 0xFFFF, 16); };
    const int rd = int((w >> 21) & 31);
    const int ra = int((w >> 16) & 31);
    const int rb = int((w >> 11) & 31);

    switch (op) {
    case 14: // addi / li
        in.form = PpcForm::DForm;
        in.rd = rd; in.ra = ra; in.imm = d_imm();
        in.op = (ra == 0) ? PpcOp::Li : PpcOp::Addi;
        return in;
    case 15: // addis / lis
        in.form = PpcForm::DForm;
        in.rd = rd; in.ra = ra; in.imm = d_imm();
        in.op = (ra == 0) ? PpcOp::Lis : PpcOp::Addis;
        return in;
    case 11: in.form = PpcForm::DForm; in.rd = rd; in.ra = ra; in.imm = d_imm(); in.op = PpcOp::Cmpi; return in;
    case 10: in.form = PpcForm::DForm; in.rd = rd; in.ra = ra; in.imm = d_imm(); in.op = PpcOp::Cmpl; return in;
    case 24: in.op = PpcOp::Ori;  goto dform;
    case 25: in.op = PpcOp::Xori; goto dform;
    case 27: in.op = PpcOp::Xoris; goto dform;
    case 28: in.op = PpcOp::Andi; goto dform;
    case 29: in.op = PpcOp::Andis; goto dform;
    case 32: in.op = PpcOp::Lwz;  goto dform;
    case 33: in.op = PpcOp::Lbz;  goto dform;
    case 34: in.op = PpcOp::Lha;  goto dform;
    case 35: in.op = PpcOp::Lhz;  goto dform;
    case 36: in.op = PpcOp::Stw;  goto dform;
    case 38: in.op = PpcOp::Stb;  goto dform;
    case 40: in.op = PpcOp::Sth;  goto dform;
    case 37: in.op = PpcOp::Stwu; goto dform;
    case 39: in.op = PpcOp::Stbu; goto dform;
    case 41: in.op = PpcOp::Sthu; goto dform;
    case 42: in.op = PpcOp::Lwa;  goto dform;
    case 43: in.op = PpcOp::Lhau; goto dform;
    case 44: in.op = PpcOp::Ld;   goto dform;
    case 46: in.op = PpcOp::Std;  goto dform;
    case 47: in.op = PpcOp::Stdu; goto dform;
    case 48: in.op = PpcOp::Lfs;  goto dform;
    case 52: in.op = PpcOp::Stfs; goto dform;
    case 59: case 63: goto fpu; // single/double A-form
    default: break;
    }
    goto xform;
fpu:
    in.form = PpcForm::AForm;
    in.rd = rd; in.ra = ra; in.rb = rb;
    switch ((w >> 1) & 0x3FF) {
    case 21: in.op = PpcOp::Fadd; return in;
    case 20: in.op = PpcOp::Fsub; return in;
    case 25: in.op = PpcOp::Fmul; return in;
    case 18: in.op = PpcOp::Fdiv; return in;
    case 72: in.op = PpcOp::Fmr;  return in;
    case 40: in.op = PpcOp::Fneg; return in;
    case 264: in.op = PpcOp::Fabs; return in;
    case 0: in.op = PpcOp::Fcmpu; return in;
    default: in.op = PpcOp::Unknown; return in;
    }
dform:
    in.form = PpcForm::DForm;
    in.rd = rd; in.ra = ra; in.rb = rb; in.imm = d_imm();
    return in;
xform:
    return ppc_decode_ext(in, op, rd, ra, rb);
}

PpcInsn ppc_decode_ext(PpcInsn &in, uint32_t op, int rd, int ra, int rb) {
    const uint32_t w = in.raw;
    const uint32_t xo = (w >> 1) & 0x3FF;

    // M-form rlwinm: primary 21.
    if (op == 21) {
        in.form = PpcForm::MForm;
        in.rd = rd; in.ra = ra;
        in.sh = (w >> 11) & 31;
        in.mb = (w >> 6) & 31;
        in.me = (w >> 1) & 31;
        in.rc = int(w & 1);
        in.op = PpcOp::Rlwinm;
        return in;
    }
    // M-form rlwimi: primary 20 (insert rotate+mask into rA).
    if (op == 20) {
        in.form = PpcForm::MForm;
        in.rd = rd; in.ra = ra;
        in.sh = (w >> 11) & 31;
        in.mb = (w >> 6) & 31;
        in.me = (w >> 1) & 31;
        in.rc = int(w & 1);
        in.op = PpcOp::Rlwimi;
        return in;
    }
    // Branches.
    if (op == 18) { // b
        in.form = PpcForm::BForm;
        in.lk = int(w & 1);
        in.aa = int((w >> 1) & 1);
        in.imm = sext(w & 0x03FFFFFC, 26);
        in.op = PpcOp::B;
        return in;
    }
    if (op == 16) { // bc
        in.form = PpcForm::BForm;
        in.bo = int((w >> 21) & 31);
        in.bi = int((w >> 16) & 31);
        in.bd = int((w >> 2) & 0x3FFF);
        in.lk = int(w & 1);
        in.aa = int((w >> 1) & 1);
        in.op = PpcOp::Bc;
        return in;
    }
    if (op == 19) {
        const uint32_t xo9 = (w >> 1) & 0x1FF;
        if (xo9 == 16)  { in.form = PpcForm::BForm; in.op = PpcOp::Bclr;  in.lk = int(w & 1); return in; }
        if (xo9 == 528) { in.form = PpcForm::BForm; in.op = PpcOp::Bcctr; in.lk = int(w & 1); return in; }
    }
    if (op == 31) {
        const uint32_t xo9 = (w >> 1) & 0x1FF;
        // XO-form first.
        in.rd = rd; in.ra = ra; in.rb = rb;
        in.oe = int((w >> 10) & 1);
        in.rc = int(w & 1);
        switch (xo9) {
        case 266: in.form = PpcForm::XOForm; in.op = in.oe ? PpcOp::Addo : PpcOp::Add; return in;
        case 40:  in.form = PpcForm::XOForm; in.op = in.oe ? PpcOp::Subfo : PpcOp::Subf; return in;
        case 476: in.form = PpcForm::XOForm; in.op = in.oe ? PpcOp::Nego : PpcOp::Neg; return in;
        case 235: in.form = PpcForm::XOForm; in.op = in.oe ? PpcOp::Mullwo : PpcOp::Mullw; return in;
        default: break;
        }
        // Logical X-form.
        in.form = PpcForm::XForm;
        switch (xo) {
        case 28:  in.op = PpcOp::And; return in;
        case 444: in.op = PpcOp::Or;  return in;
        case 316: in.op = PpcOp::Xor; return in;
        case 124: in.op = PpcOp::Nor; return in;
        case 23:  in.op = PpcOp::Sraw;  return in;
        case 24:  in.op = PpcOp::Extsw; return in;
        case 824: in.op = PpcOp::Srawi; return in;
        default: break;
        }
    }
    in.op = PpcOp::Unknown;
    return in;
}

const char *ppc_op_name(PpcOp op) {
    switch (op) {
    case PpcOp::Addi: return "addi";
    case PpcOp::Addis: return "addis";
    case PpcOp::Li: return "li";
    case PpcOp::Lis: return "lis";
    case PpcOp::Cmpi: return "cmpi";
    case PpcOp::Cmpl: return "cmpl";
    case PpcOp::Add: return "add";
    case PpcOp::Addo: return "addo";
    case PpcOp::Subf: return "subf";
    case PpcOp::Subfo: return "subfo";
    case PpcOp::Neg: return "neg";
    case PpcOp::Nego: return "nego";
    case PpcOp::Mullw: return "mullw";
    case PpcOp::Mullwo: return "mullwo";
    case PpcOp::And: return "and";
    case PpcOp::Or: return "or";
    case PpcOp::Xor: return "xor";
    case PpcOp::Nor: return "nor";
    case PpcOp::Ori: return "ori";
    case PpcOp::Xori: return "xori";
    case PpcOp::Xoris: return "xoris";
    case PpcOp::Andi: return "andi.";
    case PpcOp::Andis: return "andis.";
    case PpcOp::Lwz: return "lwz";
    case PpcOp::Lwa: return "lwa";
    case PpcOp::Lbz: return "lbz";
    case PpcOp::Lbu: return "lbu";
    case PpcOp::Lha: return "lha";
    case PpcOp::Lhau: return "lhau";
    case PpcOp::Lhz: return "lhz";
    case PpcOp::Ld: return "ld";
    case PpcOp::Stw: return "stw";
    case PpcOp::Stwu: return "stwu";
    case PpcOp::Stb: return "stb";
    case PpcOp::Stbu: return "stbu";
    case PpcOp::Sth: return "sth";
    case PpcOp::Sthu: return "sthu";
    case PpcOp::Std: return "std";
    case PpcOp::Stdu: return "stdu";
    case PpcOp::Rlwinm: return "rlwinm";
    case PpcOp::Rlwimi: return "rlwimi";
    case PpcOp::Srawi: return "srawi";
    case PpcOp::Sraw: return "sraw";
    case PpcOp::Extsw: return "extsw";
    case PpcOp::B: return "b";
    case PpcOp::Bc: return "bc";
    case PpcOp::Bclr: return "bclr";
    case PpcOp::Bcctr: return "bcctr";
    case PpcOp::Fadd: return "fadd";
    case PpcOp::Fsub: return "fsub";
    case PpcOp::Fmul: return "fmul";
    case PpcOp::Fdiv: return "fdiv";
    case PpcOp::Fmr: return "fmr";
    case PpcOp::Fneg: return "fneg";
    case PpcOp::Fabs: return "fabs";
    case PpcOp::Fcmpu: return "fcmpu";
    case PpcOp::Lfs: return "lfs";
    case PpcOp::Stfs: return "stfs";
    default: return "unknown";
    }
}

} // namespace rottr