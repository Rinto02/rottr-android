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
    case IrOp::CmpReg: {
        int64_t a = int64_t(R(ir.ra)), b = int64_t(R(ir.rb));
        st.cr = (a < b) ? 0x8 : (a > b ? 0x4 : 0x2);
        break;
    }
    case IrOp::RotMask: {
        uint32_t v = uint32_t(R(ir.ra));
        uint32_t sh = ir.sh & 31;
        uint32_t rot = (v << sh) | (v >> ((32 - sh) & 31));
        uint32_t mask;
        if (ir.mb <= ir.me)
            mask = (0xFFFFFFFFu >> (31 - ir.me)) & (0xFFFFFFFFu << ir.mb);
        else
            mask = (0xFFFFFFFFu >> (31 - ir.me)) | (0xFFFFFFFFu << ir.mb);
        R(ir.rd) = rot & mask;
        break;
    }
    case IrOp::RotInsert: {
        uint32_t src = uint32_t(R(ir.rb));
        uint32_t sh = ir.sh & 31;
        uint32_t rot = (src << sh) | (src >> ((32 - sh) & 31));
        uint32_t mask;
        if (ir.mb <= ir.me)
            mask = (0xFFFFFFFFu >> (31 - ir.me)) & (0xFFFFFFFFu << ir.mb);
        else
            mask = (0xFFFFFFFFu >> (31 - ir.me)) | (0xFFFFFFFFu << ir.mb);
        uint32_t dst = uint32_t(R(ir.ra));
        R(ir.rd) = (dst & ~mask) | (rot & mask);
        break;
    }
    case IrOp::Srawi: {
        int32_t v = int32_t(uint32_t(R(ir.ra)));
        R(ir.rd) = uint64_t(int64_t(v >> (ir.sh & 31)));
        break;
    }
    case IrOp::Extsw: {
        int32_t v = int32_t(uint32_t(R(ir.ra)));
        R(ir.rd) = uint64_t(int64_t(v));
        break;
    }
    case IrOp::Branch: st.pc = st.pc + uint64_t(ir.imm); return true;
    case IrOp::BranchCond: /* not modelled: treat as not taken */ break;
    case IrOp::BranchLink: st.halted = true; return true;
    case IrOp::FArith: {
        double a = st.f[ir.ra & 31], b = st.f[ir.rb & 31];
        double v = ir.imm == 0 ? a + b : ir.imm == 1 ? a - b : ir.imm == 2 ? a * b : a / b;
        st.f[ir.rd & 31] = v;
        break;
    }
    case IrOp::FUnary: {
        double a = st.f[ir.ra & 31];
        st.f[ir.rd & 31] = ir.imm == 0 ? a : ir.imm == 1 ? -a : (a < 0 ? -a : a);
        break;
    }
    case IrOp::FCompare: {
        double a = st.f[ir.ra & 31], b = st.f[ir.rb & 31];
        st.cr = (a < b) ? 0x8 : (a > b ? 0x4 : 0x2);
        break;
    }
    case IrOp::FLoad: {
        uint32_t bits = uint32_t(mem.load(R(ir.ra) + uint64_t(ir.imm), 4));
        float fv;
        static_assert(sizeof(fv) == sizeof(bits), "float32");
        __builtin_memcpy(&fv, &bits, 4);
        st.f[ir.rd & 31] = double(fv);
        break;
    }
    case IrOp::FStore: {
        float fv = float(st.f[ir.rd & 31]);
        uint32_t bits;
        __builtin_memcpy(&bits, &fv, 4);
        mem.store(R(ir.ra) + uint64_t(ir.imm), 4, bits);
        break;
    }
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