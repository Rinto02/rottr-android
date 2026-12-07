#include "cpu_ppc64/ppc64_decode.h"

namespace rottr {

// Sign-extend the low `bits` of `v`. The subtraction must be reinterpreted as
// signed 32-bit before widening: doing it in uint32_t turns -1 into 0xFFFFFFFF
// (4294967295), which silently broke every negative D-form immediate.
static int64_t sext(uint32_t v, int bits) {
    uint32_t m = 1u << (bits - 1);
    v &= (bits == 32) ? 0xFFFFFFFFu : ((1u << bits) - 1u);
    return (int64_t)(int32_t)((v ^ m) - m);
}

// Register-field convention used by every PpcInsn:
//   rd = the DESTINATION register (or the store source / compare field),
//   ra = the first SOURCE register, rb = the second source register.
// The PowerPC manual names bits 6-10 "rS" and bits 11-15 "rA" for logical,
// shift, rotate and extend instructions, where rA is the destination. For those
// classes the two fields are swapped here, so `rd` is always the destination.
// Opcode and extended-opcode numbers follow the PowerPC ISA and are checked
// against llvm-mc over a real game binary by tools/decode_audit.py.
PpcInsn ppc_decode(uint32_t w) {
    PpcInsn in;
    in.raw = w;
    const uint32_t op = w >> 26;               // primary opcode (6 bits)
    const int f1 = int((w >> 21) & 31);        // bits 6-10  (rD / rS / BO / frD)
    const int f2 = int((w >> 16) & 31);        // bits 11-15 (rA / BI)
    const int f3 = int((w >> 11) & 31);        // bits 16-20 (rB / SH / frB)
    const int64_t simm = sext(w & 0xFFFF, 16);
    const int64_t uimm = int64_t(w & 0xFFFF);

    auto dform = [&](PpcOp o) {
        in.form = PpcForm::DForm;
        in.op = o;
        in.rd = f1; in.ra = f2; in.rb = f3; in.imm = simm;
        return in;
    };
    // Logical D-form (ori/xori/andi...): rA is the destination, rS the source,
    // and the 16-bit immediate is zero-extended.
    auto logicalD = [&](PpcOp o) {
        in.form = PpcForm::DForm;
        in.op = o;
        in.rd = f2; in.ra = f1; in.imm = uimm;
        return in;
    };
    // Compare instructions put the target CR field in bits 6-8 and the operand
    // size (L: 0 = 32-bit, 1 = 64-bit) in bit 10; there is no destination GPR.
    auto cmpfields = [&]() {
        in.crf = f1 >> 2;
        in.l = f1 & 1;
    };

    switch (op) {
    case 14: // addi / li
        dform((f2 == 0) ? PpcOp::Li : PpcOp::Addi);
        return in;
    case 15: // addis / lis
        dform((f2 == 0) ? PpcOp::Lis : PpcOp::Addis);
        return in;
    case 12: return dform(PpcOp::Addic);        // addic: sets XER.CA
    case 13: return dform(PpcOp::AddicRecord);  // addic.: also sets CR0
    case 10: // cmpli / cmpldi (zero-extended immediate)
        dform(PpcOp::Cmpl);
        in.imm = uimm;
        cmpfields();
        return in;
    case 11: // cmpi / cmpdi (sign-extended immediate)
        dform(PpcOp::Cmpi);
        cmpfields();
        return in;
    case 24: return logicalD(PpcOp::Ori);
    case 25: return logicalD(PpcOp::Oris);
    case 26: return logicalD(PpcOp::Xori);
    case 27: return logicalD(PpcOp::Xoris);
    case 28: // andi./andis. always record into CR0; bit 0 is part of the opcode
        in.rc = 1;
        return logicalD(PpcOp::Andi);
    case 29:
        in.rc = 1;
        return logicalD(PpcOp::Andis);
    case 32: return dform(PpcOp::Lwz);
    case 33: return dform(PpcOp::Lwzu);
    case 34: return dform(PpcOp::Lbz);
    case 35: return dform(PpcOp::Lbzu);
    case 40: return dform(PpcOp::Lhz);
    case 41: return dform(PpcOp::Lhzu);
    case 42: return dform(PpcOp::Lha);
    case 43: return dform(PpcOp::Lhau);
    case 36: return dform(PpcOp::Stw);
    case 37: return dform(PpcOp::Stwu);
    case 38: return dform(PpcOp::Stb);
    case 39: return dform(PpcOp::Stbu);
    case 44: return dform(PpcOp::Sth);
    case 45: return dform(PpcOp::Sthu);
    case 48: return dform(PpcOp::Lfs);
    case 52: return dform(PpcOp::Stfs);
    case 3:  return dform(PpcOp::Twi);      // twi: trap word immediate (D-form)
    case 7:  return dform(PpcOp::Mulli);    // mulli: multiply low immediate (D-form)
    case 8:  return dform(PpcOp::Subfic);   // subfic: subtract from immediate (D-form)
    case 58: { // DS-form: ld / ldu / lwa
        const uint32_t sub = w & 3;
        dform(sub == 0 ? PpcOp::Ld : (sub == 1 ? PpcOp::Ldu
                                               : (sub == 2 ? PpcOp::Lwa : PpcOp::Unknown)));
        in.imm = sext(w & 0xFFFC, 16);
        return in;
    }
    case 62: { // DS-form: std / stdu
        const uint32_t sub = w & 3;
        dform(sub == 0 ? PpcOp::Std : (sub == 1 ? PpcOp::Stdu : PpcOp::Unknown));
        in.imm = sext(w & 0xFFFC, 16);
        return in;
    }
    case 59: case 63: { // floating point
        in.form = PpcForm::AForm;
        in.rd = f1; in.ra = f2; in.rb = f3;
        const uint32_t xo5 = (w >> 1) & 0x1F;
        const uint32_t xo10 = (w >> 1) & 0x3FF;
        if (op == 63) {
            // A-form (5-bit extended opcode). fmul takes frC (bits 21-25).
            switch (xo5) {
            case 18: in.op = PpcOp::Fdiv; return in;
            case 20: in.op = PpcOp::Fsub; return in;
            case 21: in.op = PpcOp::Fadd; return in;
            case 25: in.op = PpcOp::Fmul; in.rb = int((w >> 6) & 31); return in;
            default: break;
            }
            switch (xo10) {
            case 0:   in.op = PpcOp::Fcmpu; return in;
            case 40:  in.op = PpcOp::Fneg;  return in;
            case 72:  in.op = PpcOp::Fmr;   return in;
            case 264: in.op = PpcOp::Fabs;  return in;
            default: break;
            }
        }
        // Single-precision (primary 59) forms
        if (op == 59) {
            switch (xo5) {
            case 21: in.op = PpcOp::Fadds; return in; // fadds
            case 25: in.op = PpcOp::Fmuls; return in; // fmuls
            case 18: in.op = PpcOp::Fdivs; return in; // fdivs
            case 23: in.op = PpcOp::Fmadds; return in; // fmadds
            default: break;
            }
        }
        // Single-precision (primary 59) forms are not modelled yet.
        in.op = PpcOp::Unknown;
        return in;
    }
    case 16: // bc
        in.form = PpcForm::BForm;
        in.bo = f1;
        in.bi = f2;
        in.bd = int(sext(w & 0xFFFC, 16)); // signed byte displacement
        in.lk = uint8_t(w & 1);
        in.aa = uint8_t((w >> 1) & 1);
        in.op = PpcOp::Bc;
        return in;
    case 18: // b
        in.form = PpcForm::BForm;
        in.lk = uint8_t(w & 1);
        in.aa = uint8_t((w >> 1) & 1);
        in.imm = sext(w & 0x03FFFFFC, 26);
        in.op = PpcOp::B;
        return in;
    case 19: { // bclr / bcctr (10-bit extended opcode)
        const uint32_t xo = (w >> 1) & 0x3FF;
        in.form = PpcForm::BForm;
        in.bo = f1; in.bi = f2;
        in.lk = uint8_t(w & 1);
        if (xo == 16)       in.op = PpcOp::Bclr;
        else if (xo == 528) in.op = PpcOp::Bcctr;
        else                in.op = PpcOp::Unknown;
        return in;
    }
    case 20: case 21: // rlwimi / rlwinm: rA = dest, rS = source
        in.form = PpcForm::MForm;
        in.rd = f2; in.ra = f1;
        in.sh = uint32_t(f3);
        in.mb = (w >> 6) & 31;
        in.me = (w >> 1) & 31;
        in.rc = int(w & 1);
        in.op = (op == 20) ? PpcOp::Rlwimi : PpcOp::Rlwinm;
        return in;
    case 31: break;
    default:
        in.op = PpcOp::Unknown;
        return in;
    }

    // Primary opcode 31: XO-form arithmetic (9-bit opcode, bit 10 is OE) and
    // X-form logical/shift/extend (10-bit opcode).
    const uint32_t xo9 = (w >> 1) & 0x1FF;
    const uint32_t xo = (w >> 1) & 0x3FF;
    in.rc = int(w & 1);
    in.oe = int((w >> 10) & 1);
    switch (xo9) {
    case 266: case 40: case 104: case 235: // add, subf, neg, mullw
        in.form = PpcForm::XOForm;
        in.rd = f1; in.ra = f2; in.rb = f3;
        if (xo9 == 266)      in.op = in.oe ? PpcOp::Addo  : PpcOp::Add;
        else if (xo9 == 40)  in.op = in.oe ? PpcOp::Subfo : PpcOp::Subf;
        else if (xo9 == 104) in.op = in.oe ? PpcOp::Nego  : PpcOp::Neg;
        else                 in.op = in.oe ? PpcOp::Mullwo : PpcOp::Mullw;
        return in;
    case 8: // subfc / subfco: sets XER.CA
        in.form = PpcForm::XOForm;
        in.rd = f1; in.ra = f2; in.rb = f3;
        in.op = PpcOp::Subfc;
        return in;
    case 136: // subfe: subtract from extended (XO-form)
        in.form = PpcForm::XOForm;
        in.rd = f1; in.ra = f2; in.rb = f3;
        in.op = PpcOp::Subfe;
        return in;
    case 459: // divwu: divide word unsigned (XO-form)
        in.form = PpcForm::XOForm;
        in.rd = f1; in.ra = f2; in.rb = f3;
        in.op = PpcOp::Divwu;
        return in;
    default: break;
    }
    in.form = PpcForm::XForm;
    in.rd = f2; in.ra = f1; in.rb = f3; // rA is the destination, rS the source
    switch (xo) {
    case 0:   // cmp: signed compare into CR[BF]
    case 32: { // cmpl: unsigned compare into CR[BF]
        in.ra = f2; in.rb = f3; cmpfields();
        if (xo == 0) in.op = in.l ? PpcOp::Cmpd : PpcOp::Cmpw;
        else         in.op = in.l ? PpcOp::Cmpld : PpcOp::Cmplw;
        return in;
    }
    case 28:  in.op = PpcOp::And;   return in;
    case 444: in.op = PpcOp::Or;    return in;
    case 316: in.op = PpcOp::Xor;   return in;
    case 124: in.op = PpcOp::Nor;   return in;
    case 792: in.op = PpcOp::Sraw;  return in;
    case 824: in.op = PpcOp::Srawi; in.sh = uint32_t(f3); return in;
    case 986: in.op = PpcOp::Extsw; return in;
    // Indexed loads/stores (X-form): EA = rA + rB
    case 23:  in.op = PpcOp::Lwzx;  return in; // lwzx
    case 151: in.op = PpcOp::Stwx;  return in; // stwx
    case 87:  in.op = PpcOp::Lbzx;  return in; // lbzx
    case 215: in.op = PpcOp::Stbx;  return in; // stbx
    // Shifts / extends (X-form)
    case 26:  in.op = PpcOp::Cntlzw; return in; // cntlzw
    case 24:  in.op = PpcOp::Slw;    return in; // slw
    case 536: in.op = PpcOp::Srw;    return in; // srw
    case 954: in.op = PpcOp::Extsb;  return in; // extsb
    case 922: in.op = PpcOp::Extsh;  return in; // extsh
    case 339: // mfspr: rD <- SPR
    case 467: { // mtspr: SPR <- rS
        // The 10-bit SPR field is split: its low 5 bits are in bits 11-15 and
        // its high 5 bits in bits 16-20 (mflr is spr 8, mtctr is spr 9).
        const int low5 = (w >> 16) & 0x1F, high5 = (w >> 11) & 0x1F;
        in.spr = int((high5 << 5) | low5);
        in.op = (xo == 339) ? PpcOp::Mfspr : PpcOp::Mtspr;
        in.rd = f1; // rD for mfspr, rS for mtspr
        return in;
    }
    default: break;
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
    case PpcOp::Addic: return "addic";
    case PpcOp::AddicRecord: return "addic.";
    case PpcOp::Subfc: return "subfc";
    case PpcOp::Cmpw: return "cmpw";
    case PpcOp::Cmpd: return "cmpd";
    case PpcOp::Cmplw: return "cmplw";
    case PpcOp::Cmpld: return "cmpld";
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
    case PpcOp::Oris: return "oris";
    case PpcOp::Xori: return "xori";
    case PpcOp::Xoris: return "xoris";
    case PpcOp::Andi: return "andi.";
    case PpcOp::Andis: return "andis.";
    case PpcOp::Lwz: return "lwz";
    case PpcOp::Lwzu: return "lwzu";
    case PpcOp::Lbzu: return "lbzu";
    case PpcOp::Lhzu: return "lhzu";
    case PpcOp::Ldu: return "ldu";
    case PpcOp::Lwa: return "lwa";
    case PpcOp::Lbz: return "lbz";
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
    case PpcOp::Mfspr: return "mfspr";
    case PpcOp::Mtspr: return "mtspr";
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
    // Indexed FP loads/stores (X-form)
    case PpcOp::Lfsx: return "lfsx";
    case PpcOp::Stfsx: return "stfsx";
    // Single-precision arithmetic (primary 59)
    case PpcOp::Fadds: return "fadds";
    case PpcOp::Fmuls: return "fmuls";
    case PpcOp::Fdivs: return "fdivs";
    case PpcOp::Fmadds: return "fmadds";
    // Shifts / extends / divide
    case PpcOp::Lwzx: return "lwzx";
    case PpcOp::Stwx: return "stwx";
    case PpcOp::Lbzx: return "lbzx";
    case PpcOp::Stbx: return "stbx";
    // Shifts / extends / divide
    case PpcOp::Extsb: return "extsb";
    case PpcOp::Extsh: return "extsh";
    case PpcOp::Cntlzw: return "cntlzw";
    case PpcOp::Slw: return "slw";
    case PpcOp::Srw: return "srw";
    case PpcOp::Divwu: return "divwu";
    // D-form arithmetic / trap
    case PpcOp::Mulli: return "mulli";
    case PpcOp::Subfic: return "subfic";
    case PpcOp::Twi: return "twi";
    // XO-form subtract from extended
    case PpcOp::Subfe: return "subfe";
    default: return "unknown";
    }
}

} // namespace rottr