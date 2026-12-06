#include "cpu_ppc64/ppc64_lift.h"

namespace rottr {

IrInst ppc_lift(const PpcInsn &in, uint32_t pc) {
    IrInst ir;
    ir.pc = pc;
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
    case PpcOp::Lwz: case PpcOp::Lwa: case PpcOp::Lhau: case PpcOp::Ld:
        ir.op = IrOp::Load; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Lbz:
        ir.op = IrOp::Load8; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Lbu:
        ir.op = IrOp::Load8; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Lha: case PpcOp::Lhz:
        ir.op = IrOp::Load16; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Stw: case PpcOp::Stwu: case PpcOp::Std: case PpcOp::Stdu:
        ir.op = IrOp::Store; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Stb: case PpcOp::Stbu:
        ir.op = IrOp::Store8; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Sth: case PpcOp::Sthu:
        ir.op = IrOp::Store16; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Cmpi: case PpcOp::Cmpl:
        ir.op = IrOp::CmpImm; ir.ra = in.ra; ir.imm = in.imm; break;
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
    case PpcOp::B:
        if (in.lk) {
            // bl: branch-and-link (a call). Model as a link/return so the block
            // is executable: the return address is in LR and control returns.
            ir.op = IrOp::BranchLink;
        } else {
            ir.op = IrOp::Branch; ir.imm = in.imm;
        }
        break;
    case PpcOp::Bc:
        ir.op = IrOp::BranchCond; ir.imm = in.bd; ir.bo = in.bo; ir.bi = in.bi; break;
    case PpcOp::Bclr: case PpcOp::Bcctr:
        ir.op = IrOp::BranchLink; break;
    case PpcOp::Fadd: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 0; break;
    case PpcOp::Fsub: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 1; break;
    case PpcOp::Fmul: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 2; break;
    case PpcOp::Fdiv: ir.op = IrOp::FArith; ir.rd = in.rd; ir.ra = in.ra; ir.rb = in.rb; ir.imm = 3; break;
    case PpcOp::Fmr:  ir.op = IrOp::FUnary; ir.rd = in.rd; ir.ra = in.rb; ir.imm = 0; break;
    case PpcOp::Fneg: ir.op = IrOp::FUnary; ir.rd = in.rd; ir.ra = in.rb; ir.imm = 1; break;
    case PpcOp::Fabs: ir.op = IrOp::FUnary; ir.rd = in.rd; ir.ra = in.rb; ir.imm = 2; break;
    case PpcOp::Fcmpu: ir.op = IrOp::FCompare; ir.ra = in.ra; ir.rb = in.rb; break;
    case PpcOp::Lfs:  ir.op = IrOp::FLoad;  ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    case PpcOp::Stfs: ir.op = IrOp::FStore; ir.rd = in.rd; ir.ra = in.ra; ir.imm = in.imm; break;
    default:
        ir.op = IrOp::Unknown; break;
    }
    return ir;
}

std::vector<IrInst> ppc_lift_block(const uint32_t *words, size_t count) {
    std::vector<IrInst> out;
    for (size_t i = 0; i < count; ++i) {
        PpcInsn in = ppc_decode(words[i]);
        if (in.op == PpcOp::Unknown || in.op == PpcOp::Invalid)
            break; // the block ends before an instruction we cannot lift
        IrInst ir = ppc_lift(in, uint32_t(i) * 4);
        out.push_back(ir);
        if (ir.op == IrOp::Branch || ir.op == IrOp::BranchLink)
            break; // basic block ends at an unconditional branch/return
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
    case IrOp::Store: return "store";
    case IrOp::Store8: return "store8";
    case IrOp::Store16: return "store16";
    case IrOp::CmpImm: return "cmp_imm";
    case IrOp::CmpReg: return "cmp_reg";
    case IrOp::RotMask: return "rotmask";
    case IrOp::RotInsert: return "rotinsert";
    case IrOp::Srawi: return "srawi";
    case IrOp::Extsw: return "extsw";
    case IrOp::Branch: return "branch";
    case IrOp::BranchCond: return "branch_cond";
    case IrOp::BranchLink: return "branch_link";
    case IrOp::FArith: return "f_arith";
    case IrOp::FUnary: return "f_unary";
    case IrOp::FCompare: return "f_compare";
    case IrOp::FLoad: return "f_load";
    case IrOp::FStore: return "f_store";
    case IrOp::Unknown: return "unknown";
    default: return "nop";
    }
}

} // namespace rottr