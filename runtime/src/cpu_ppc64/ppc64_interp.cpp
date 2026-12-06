#include "cpu_ppc64/ppc64_interp.h"

namespace rottr {

bool interp_step(InterpState &st, GuestMemory &mem, const IrInst &ir) {
    auto R = [&](int i) -> uint64_t & { return st.r[i & 31]; };
    switch (ir.op) {
    case IrOp::Nop: break;
    case IrOp::MovImm: R(ir.rd) = uint64_t(ir.imm); break;
    case IrOp::MovReg: R(ir.rd) = R(ir.ra); break;
    case IrOp::Add: R(ir.rd) = R(ir.ra) + R(ir.rb); break;
    case IrOp::AddImm: R(ir.rd) = R(ir.ra) + uint64_t(ir.imm); break;
    case IrOp::SubFrom: R(ir.rd) = R(ir.rb) - R(ir.ra); break;
    case IrOp::Neg: R(ir.rd) = uint64_t(-int64_t(R(ir.ra))); break;
    case IrOp::Mul: R(ir.rd) = R(ir.ra) * R(ir.rb); break;
    case IrOp::And: R(ir.rd) = R(ir.ra) & R(ir.rb); break;
    case IrOp::Or:  R(ir.rd) = R(ir.ra) | R(ir.rb); break;
    case IrOp::Xor: R(ir.rd) = R(ir.ra) ^ R(ir.rb); break;
    case IrOp::Nor: R(ir.rd) = ~(R(ir.ra) | R(ir.rb)); break;
    case IrOp::AndImm: R(ir.rd) = R(ir.ra) & uint64_t(ir.imm); break;
    case IrOp::OrImm:  R(ir.rd) = R(ir.ra) | uint64_t(ir.imm); break;
    case IrOp::XorImm: R(ir.rd) = R(ir.ra) ^ uint64_t(ir.imm); break;
    case IrOp::Load: R(ir.rd) = mem.load(R(ir.ra) + uint64_t(ir.imm), 8); break;
    case IrOp::Load8: R(ir.rd) = mem.load(R(ir.ra) + uint64_t(ir.imm), 1); break;
    case IrOp::Load16: R(ir.rd) = mem.load(R(ir.ra) + uint64_t(ir.imm), 2); break;
    case IrOp::Store: mem.store(R(ir.ra) + uint64_t(ir.imm), 8, R(ir.rd)); break;
    case IrOp::Store8: mem.store(R(ir.ra) + uint64_t(ir.imm), 1, R(ir.rd)); break;
    case IrOp::Store16: mem.store(R(ir.ra) + uint64_t(ir.imm), 2, R(ir.rd)); break;
    case IrOp::CmpImm: {
        int64_t a = int64_t(R(ir.ra));
        st.cr = (a < ir.imm) ? 0x8 : (a > ir.imm ? 0x4 : 0x2);
        break;
    }
    case IrOp::Branch: st.pc = st.pc + uint64_t(ir.imm); return true;
    case IrOp::BranchCond: /* not modelled: treat as not taken */ break;
    case IrOp::BranchLink: st.halted = true; return true;
    case IrOp::Unknown: return false;
    }
    st.pc += 4;
    return true;
}

void interp_run(InterpState &st, GuestMemory &mem,
                const std::vector<IrInst> &block) {
    for (const IrInst &ir : block) {
        if (!interp_step(st, mem, ir))
            break;
        if (st.halted)
            break;
    }
}

} // namespace rottr