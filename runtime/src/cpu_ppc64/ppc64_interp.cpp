#include "cpu_ppc64/ppc64_interp.h"

namespace rottr {

namespace {

// Sign/zero extension helpers: a compare with L=0 looks at the low 32 bits.
int64_t signed_operand(uint64_t v, bool is64) {
    return is64 ? int64_t(v) : int64_t(int32_t(uint32_t(v)));
}
uint64_t unsigned_operand(uint64_t v, bool is64) {
    return is64 ? v : uint64_t(uint32_t(v));
}

// CR field comparison result: exactly one of LT/GT/EQ; SO is copied from XER.SO.
void set_cr(InterpState &st, int crf, int64_t a, int64_t b) {
    CrField &f = st.cr[crf & 7];
    f.lt = (a < b) ? 1 : 0;
    f.gt = (a > b) ? 1 : 0;
    f.eq = (a == b) ? 1 : 0;
    f.so = st.xer.so;
}

void set_cr_u(InterpState &st, int crf, uint64_t a, uint64_t b) {
    CrField &f = st.cr[crf & 7];
    f.lt = (a < b) ? 1 : 0;
    f.gt = (a > b) ? 1 : 0;
    f.eq = (a == b) ? 1 : 0;
    f.so = st.xer.so;
}

// Ops whose Rc bit writes the result to a GPR (and therefore CR[crf]).
bool int_result_op(IrOp op) {
    switch (op) {
    case IrOp::MovImm: case IrOp::MovReg: case IrOp::Add: case IrOp::AddImm:
    case IrOp::SubFrom: case IrOp::Neg: case IrOp::Mul: case IrOp::And:
    case IrOp::Or: case IrOp::Xor: case IrOp::Nor: case IrOp::AndImm:
    case IrOp::OrImm: case IrOp::XorImm: case IrOp::Load: case IrOp::Load8:
    case IrOp::Load16: case IrOp::Load16S: case IrOp::Load32: case IrOp::Load32S:
    case IrOp::RotMask: case IrOp::RotInsert: case IrOp::Srawi: case IrOp::Extsw:
    case IrOp::AddCarry: case IrOp::SubfcCarry:
        return true;
    default:
        return false;
    }
}

} // namespace

bool interp_step(InterpState &st, GuestMemory &mem, const IrInst &ir) {
    auto R = [&](int i) -> uint64_t & { return st.r[i & 31]; };
    // Effective address of a memory operand, computed before any write-back.
    auto ea = [&]() -> uint64_t { return R(ir.ra) + uint64_t(ir.imm); };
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
    // Loads: the update forms (lwzu/lhau/...) write the effective address to
    // rA; when rA == rD the loaded value wins, as on hardware. rA = 0 stays 0.
    case IrOp::Load:    { uint64_t a = ea(); uint64_t v = mem.load(a, 8); if (ir.update && ir.ra) R(ir.ra) = a; R(ir.rd) = v; break; }
    case IrOp::Load8:   { uint64_t a = ea(); uint64_t v = mem.load(a, 1); if (ir.update && ir.ra) R(ir.ra) = a; R(ir.rd) = v; break; }
    case IrOp::Load16:  { uint64_t a = ea(); uint64_t v = mem.load(a, 2); if (ir.update && ir.ra) R(ir.ra) = a; R(ir.rd) = v; break; }
    case IrOp::Load16S: { uint64_t a = ea(); uint64_t v = mem.load(a, 2); if (ir.update && ir.ra) R(ir.ra) = a;
                          R(ir.rd) = uint64_t(int64_t(int16_t(uint16_t(v)))); break; }
    case IrOp::Load32:  { uint64_t a = ea(); uint64_t v = mem.load(a, 4); if (ir.update && ir.ra) R(ir.ra) = a; R(ir.rd) = v; break; }
    case IrOp::Load32S: { uint64_t a = ea(); uint64_t v = mem.load(a, 4); if (ir.update && ir.ra) R(ir.ra) = a;
                          R(ir.rd) = uint64_t(int64_t(int32_t(uint32_t(v)))); break; }
    case IrOp::Store:   { uint64_t a = ea(); mem.store(a, 8, R(ir.rd)); if (ir.update && ir.ra) R(ir.ra) = a; break; }
    case IrOp::Store8:  { uint64_t a = ea(); mem.store(a, 1, R(ir.rd)); if (ir.update && ir.ra) R(ir.ra) = a; break; }
    case IrOp::Store16: { uint64_t a = ea(); mem.store(a, 2, R(ir.rd)); if (ir.update && ir.ra) R(ir.ra) = a; break; }
    case IrOp::Store32: { uint64_t a = ea(); mem.store(a, 4, R(ir.rd)); if (ir.update && ir.ra) R(ir.ra) = a; break; }
    case IrOp::CmpImm:
        set_cr(st, ir.crf, signed_operand(R(ir.ra), ir.is64), ir.imm);
        break;
    case IrOp::CmpImmU:
        set_cr_u(st, ir.crf, unsigned_operand(R(ir.ra), ir.is64), uint64_t(ir.imm));
        break;
    case IrOp::CmpReg:
        set_cr(st, ir.crf, signed_operand(R(ir.ra), ir.is64),
               signed_operand(R(ir.rb), ir.is64));
        break;
    case IrOp::CmpRegU:
        set_cr_u(st, ir.crf, unsigned_operand(R(ir.ra), ir.is64),
                 unsigned_operand(R(ir.rb), ir.is64));
        break;
    case IrOp::AddCarry: { // addic: unsigned carry out of ra + sign-extended imm
        uint64_t a = R(ir.ra);
        uint64_t sum = a + uint64_t(ir.imm);
        st.xer.ca = (sum < a) ? 1 : 0;
        R(ir.rd) = sum;
        break;
    }
    case IrOp::SubfcCarry: { // subfc: rd = ~ra + rb + 1, carry out means rb >= ra
        uint64_t a = R(ir.ra), b = R(ir.rb);
        st.xer.ca = (b >= a) ? 1 : 0;
        R(ir.rd) = b + ~a + 1;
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
        set_cr(st, ir.crf, a < b ? -1 : (a > b ? 1 : 0), 0);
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
    // Record bit (Rc=1): CR[crf] describes the signed result of the last
    // integer instruction (add./and./rlwinm./addic./extsw./...).
    if (ir.rc && int_result_op(ir.op))
        set_cr(st, ir.crf, int64_t(R(ir.rd)), 0);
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