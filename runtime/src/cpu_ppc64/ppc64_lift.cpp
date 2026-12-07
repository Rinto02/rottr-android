#include "cpu_ppc64/ppc64_lift.h"

namespace rottr {

IrInst ppc_lift(const PpcInsn &in, uint32_t pc) {
    IrInst ir;
    ir.pc = pc;
    ir.rc = in.rc != 0;   // record bit: also write CR[crf]
    ir.crf = in.crf & 7;
    ir.is64 = in.l != 0;  // compare operand size
    // Loads and stores share one mapping; `update` marks the pre/post-indexed
    // forms (lwzu/stwu/...) that also write the effective address to rA.
    auto mem = [&](IrOp op, bool update) {
        ir.op = op; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm;
        ir.update = update;
    };
    switch (in.op) {
    case PpcOp::Li:
    case PpcOp::Lis:
        ir.op = IrOp::MovImm;
        ir.rd = in.rd;
        ir.imm = (in.op == PpcOp::Lis) ? (in.imm << 16) : in.imm;
        break;
    case PpcOp::Addi:
    case PpcOp::Addis:
        ir.op = IrOp::AddImm;
        ir.rd = in.rd;
        ir.ra = in.ra;
        ir.imm = (in.op == PpcOp::Addis) ? (in.imm << 16) : in.imm;
        break;
    case PpcOp::Add: case PpcOp::Addo:
        ir.op = IrOp::Add; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Subf: case PpcOp::Subfo:
        ir.op = IrOp::SubFrom; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Neg: case PpcOp::Nego:
        ir.op = IrOp::Neg; ir.rd = in.rd; ir.ra = in.ra; break;
    case PpcOp::Mullw: case PpcOp::Mullwo:
        ir.op = IrOp::Mul; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::And: ir.op = IrOp::And; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Or:  ir.op = IrOp::Or;  ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Xor: ir.op = IrOp::Xor; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Nor: ir.op = IrOp::Nor; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Ori:  ir.op = IrOp::OrImm;  ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Oris: ir.op = IrOp::OrImm;  ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm << 16; break;
    case PpcOp::Xori: ir.op = IrOp::XorImm; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Xoris: ir.op = IrOp::XorImm; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm << 16; break;
    case PpcOp::Andi: ir.op = IrOp::AndImm; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Andis: ir.op = IrOp::AndImm; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm << 16; break;
    case PpcOp::Lwz:  mem(IrOp::Load32, false); break;   // zero-extended word
    case PpcOp::Lwzu: mem(IrOp::Load32, true); break;
    case PpcOp::Lwa:  mem(IrOp::Load32S, false); break;  // sign-extended word
    case PpcOp::Ld:   mem(IrOp::Load, false); break;     // 8 bytes
    case PpcOp::Ldu:  mem(IrOp::Load, true); break;
    case PpcOp::Lbz:  mem(IrOp::Load8, false); break;
    case PpcOp::Lbzu: mem(IrOp::Load8, true); break;
    case PpcOp::Lhz:  mem(IrOp::Load16, false); break;   // zero-extended half
    case PpcOp::Lhzu: mem(IrOp::Load16, true); break;
    case PpcOp::Lha:  mem(IrOp::Load16S, false); break;  // sign-extended half
    case PpcOp::Lhau: mem(IrOp::Load16S, true); break;
    case PpcOp::Stw:  mem(IrOp::Store32, false); break;  // 4 bytes
    case PpcOp::Stwu: mem(IrOp::Store32, true); break;
    case PpcOp::Std:  mem(IrOp::Store, false); break;    // 8 bytes
    case PpcOp::Stdu: mem(IrOp::Store, true); break;
    case PpcOp::Stb:  mem(IrOp::Store8, false); break;
    case PpcOp::Stbu: mem(IrOp::Store8, true); break;
    case PpcOp::Sth:  mem(IrOp::Store16, false); break;
    case PpcOp::Sthu: mem(IrOp::Store16, true); break;
    // Indexed loads/stores (X-form): EA = ra + rb
    case PpcOp::Lwzx: ir.op = IrOp::Load32X; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Stwx: ir.op = IrOp::Store32X; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Lbzx: ir.op = IrOp::Load8X; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Stbx: ir.op = IrOp::Store8X; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Cmpi:  ir.op = IrOp::CmpImm;  ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Cmpl:  ir.op = IrOp::CmpImmU; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Cmpw: case PpcOp::Cmpd:
        ir.op = IrOp::CmpReg; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Cmplw: case PpcOp::Cmpld:
        ir.op = IrOp::CmpRegU; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Addic: // rD = rA + SIMM, sets XER.CA
        ir.op = IrOp::AddCarry; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm;
        ir.rc = false; break;
    case PpcOp::AddicRecord:
        ir.op = IrOp::AddCarry; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm;
        ir.rc = true; break;
    case PpcOp::Subfc: // rD = ~rA + rB + 1, sets XER.CA
        ir.op = IrOp::SubfcCarry; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Subfe: // rD = rB - rA + CA - 1 (subtract from extended)
        ir.op = IrOp::SubfeCarry; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Rlwinm:
        ir.op = IrOp::RotMask; ir.rd = in.rd; ir.ra = in.ra;
        ir.sh = in.sh; ir.mb = in.mb; ir.me = in.me; break;
    case PpcOp::Rlwimi:
        // rlwimi rA,rS: dest and old value are rA (in.rd), the source is rS (in.ra).
        ir.op = IrOp::RotInsert; ir.rd = in.rd; ir.ra = in.rd;
        ir.rb = in.ra; ir.sh = in.sh; ir.mb = in.mb; ir.me = in.me; break;
    case PpcOp::Srawi:
        ir.op = IrOp::Srawi; ir.rd = in.rd; ir.ra = in.ra; ir.sh = in.sh; break;
    case PpcOp::Extsw:
        ir.op = IrOp::Extsw; ir.rd = in.rd; ir.ra = in.ra; break; // extsw rA,rS
    case PpcOp::Extsb:
        ir.op = IrOp::ExtSb; ir.rd = in.rd; ir.ra = in.ra; break; // extsb rA,rS
    case PpcOp::Extsh:
        ir.op = IrOp::ExtSh; ir.rd = in.rd; ir.ra = in.ra; break; // extsh rA,rS
    case PpcOp::Cntlzw:
        ir.op = IrOp::ClzW; ir.rd = in.rd; ir.ra = in.ra; break; // cntlzw rA,rS
    case PpcOp::Slw:
        ir.op = IrOp::ShlW; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break; // slw rA,rS,rB
    case PpcOp::Srw:
        ir.op = IrOp::ShrW; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break; // srw rA,rS,rB
    case PpcOp::B:
        // b / bl: `imm` is the byte displacement, LR (bl) keeps the return.
        ir.op = IrOp::Branch;
        ir.imm = in.imm;
        ir.link = in.lk != 0;
        ir.absolute = in.aa != 0;
        break;
    case PpcOp::Bc:
        ir.op = IrOp::BranchCond; ir.imm = in.bd; ir.bo = in.bo; ir.bi = in.bi;
        ir.link = in.lk != 0; ir.absolute = in.aa != 0;
        break;
    case PpcOp::Bclr: case PpcOp::Bcctr:
        ir.op = IrOp::BranchReg; ir.bo = in.bo; ir.bi = in.bi;
        ir.link = in.lk != 0;
        ir.from_ctr = (in.op == PpcOp::Bcctr);
        break;
    case PpcOp::Mfspr:
        // Only LR is readable today; any other SPR ends the block.
        if (in.spr == 8) { ir.op = IrOp::MovFromLr; ir.rd = in.rd; }
        else             { ir.op = IrOp::Unknown; }
        break;
    case PpcOp::Mtspr:
        if (in.spr == 8)      { ir.op = IrOp::MovToLr;  ir.ra = in.rd; }
        else if (in.spr == 9) { ir.op = IrOp::MovToCtr; ir.ra = in.rd; }
        else                  { ir.op = IrOp::Unknown; }
        break;
    case PpcOp::Mulli: // rD = rA * SIMM (32-bit multiply low)
        ir.op = IrOp::MulImm; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Subfic: // rD = SIMM - rA (32-bit subtract from immediate)
        ir.op = IrOp::SubFromImm; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Divwu: // rD = rA / rB (32-bit unsigned divide)
        ir.op = IrOp::DivU; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Fadd: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 0; break;
    case PpcOp::Fsub: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 1; break;
    case PpcOp::Fmul: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 2; break;
    case PpcOp::Fdiv: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 3; break;
    case PpcOp::Fmr:  ir.op = IrOp::FUnary; ir.rd = in.rd; ir.ra = in.rb; ir.imm = 0; break;
    case PpcOp::Fneg: ir.op = IrOp::FUnary; ir.rd = in.rd; ir.ra = in.rb; ir.imm = 1; break;
    case PpcOp::Fabs: ir.op = IrOp::FUnary; ir.rd = in.rd; ir.ra = in.rb; ir.imm = 2; break;
    case PpcOp::Fcmpu: ir.op = IrOp::FCompare; ir.ra = in.ra; ir.rb = in.rb; break;
    // VMX128 vector instructions: end block (unliftable without llvm-mc)
    case PpcOp::VMX128: ir.op = IrOp::Unknown; break;
    case PpcOp::Lfs:  ir.op = IrOp::FLoad;  ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Stfs: ir.op = IrOp::FStore; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    // Indexed FP loads/stores (X-form): EA = ra + rb
    case PpcOp::Lfsx: ir.op = IrOp::FLoadX; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Stfsx: ir.op = IrOp::StoreFX; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; break;
    // Single-precision arithmetic (primary 59)
    case PpcOp::Fadds: ir.op = IrOp::FArithSP; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 0; break;
    case PpcOp::Fmuls: ir.op = IrOp::FArithSP; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 1; break;
    case PpcOp::Fdivs: ir.op = IrOp::FArithSP; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 2; break;
    case PpcOp::Fmadds: ir.op = IrOp::FArithSP; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 3; break;
    default:
        ir.op = IrOp::Unknown; break;
    }
    return ir;
}

std::vector<IrInst> ppc_lift_block(const uint32_t *words, size_t count,
                                   uint32_t base_pc) {
    std::vector<IrInst> out;
    for (size_t i = 0; i < count; ++i) {
        PpcInsn in = ppc_decode(words[i]);
        if (in.op == PpcOp::Unknown || in.op == PpcOp::Invalid)
            break; // the block ends before an instruction we cannot lift
        IrInst ir = ppc_lift(in, base_pc + uint32_t(i) * 4);
        if (ir.op == IrOp::Unknown)
            break; // decoded, but not liftable yet (e.g. mfspr of an odd SPR)
        out.push_back(ir);
        // A block ends where control flow is no longer sequential: at an
        // unconditional or register-indirect branch, and also at a bc (so a
        // caller can dispatch from the recorded pc).
        if (ir.op == IrOp::Branch || ir.op == IrOp::BranchReg ||
            ir.op == IrOp::BranchCond)
            break;
    }
    return out;
}

const char *ir_op_name(IrOp op) {
    switch (op) {
    case IrOp::MovImm: return "mov_imm";
    case IrOp::MovReg: return "mov_reg";
    case IrOp::Add: return "add";
    case IrOp::AddImm: return "add_imm";
    case IrOp::SubFrom: return "subf";
    case IrOp::Neg: return "neg";
    case IrOp::Mul: return "mul";
    case IrOp::And: return "and";
    case IrOp::Or: return "or";
    case IrOp::Xor: return "xor";
    case IrOp::Nor: return "nor";
    case IrOp::AndImm: return "and_imm";
    case IrOp::OrImm: return "or_imm";
    case IrOp::XorImm: return "xor_imm";
    case IrOp::Load: return "load";
    case IrOp::Load8: return "load8";
    case IrOp::Load16: return "load16";
    case IrOp::Load16S: return "load16_s";
    case IrOp::Load32: return "load32";
    case IrOp::Load32S: return "load32_s";
    case IrOp::Store: return "store";
    case IrOp::Store8: return "store8";
    case IrOp::Store16: return "store16";
    case IrOp::Store32: return "store32";
    case IrOp::CmpImm: return "cmp_imm";
    case IrOp::CmpImmU: return "cmp_imm_u";
    case IrOp::CmpReg: return "cmp_reg";
    case IrOp::CmpRegU: return "cmp_reg_u";
    case IrOp::AddCarry: return "add_carry";
    case IrOp::SubfcCarry: return "subfc";
    case IrOp::RotMask: return "rotmask";
    case IrOp::RotInsert: return "rotinsert";
    case IrOp::Srawi: return "srawi";
    case IrOp::Extsw: return "extsw";
    case IrOp::ExtSb: return "extsb";
    case IrOp::ExtSh: return "extsh";
    case IrOp::ClzW: return "cntlzw";
    case IrOp::ShlW: return "slw";
    case IrOp::ShrW: return "srw";
    case IrOp::DivU: return "divwu";
    case IrOp::MulImm: return "mulli";
    case IrOp::SubFromImm: return "subfic";
    case IrOp::SubfeCarry: return "subfe";
    case IrOp::Load32X: return "load32x";
    case IrOp::Store32X: return "store32x";
    case IrOp::Load8X: return "load8x";
    case IrOp::Store8X: return "store8x";
    case IrOp::Branch: return "branch";
    case IrOp::BranchCond: return "branch_cond";
    case IrOp::BranchReg: return "branch_reg";
    case IrOp::MovFromLr: return "mflr";
    case IrOp::MovToLr: return "mtlr";
    case IrOp::MovToCtr: return "mtctr";
    case IrOp::FArith: return "f_arith";
    case IrOp::FUnary: return "f_unary";
    case IrOp::FCompare: return "f_compare";
    case IrOp::FLoad: return "f_load";
    case IrOp::FStore: return "f_store";
    case IrOp::FLoadX: return "f_loadx";
    case IrOp::VMX128: return "vmx128";
    case IrOp::StoreFX: return "f_storex";
    case IrOp::FArithSP: return "f_arith_sp";
    case IrOp::Unknown: return "unknown";
    default: return "nop";
    }
}

} // namespace rottr