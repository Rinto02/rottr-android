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

// Branch target of a b/bc: relative to this instruction, or absolute with AA.
uint64_t branch_target(const InterpState &st, const IrInst &ir) {
    return (ir.absolute ? 0 : st.pc) + uint64_t(ir.imm);
}

// Evaluate the BO field of a bc/bclr/bcctr. Decrements CTR when BO[2] = 0 and
// then applies the CTR test in BO[3]. BI selects a CR bit: field BI>>2, bit
// BI&3 (0 = LT, 1 = GT, 2 = EQ, 3 = SO).
bool bo_taken(InterpState &st, const IrInst &ir) {
    const int bo = ir.bo & 0x1F;
    bool ok = true;
    if (!(bo & 0x10)) { // 0 = test the CR bit, 1 = do not test it
        const int bit = ir.bi & 31;
        const CrField &f = st.cr[(bit >> 2) & 7];
        const int pos = bit & 3;
        const int v = pos == 0 ? f.lt : pos == 1 ? f.gt : pos == 2 ? f.eq : f.so;
        ok = (bo & 0x08) ? (v != 0) : (v == 0);
    }
    if (!(bo & 0x04)) { // 0 = decrement CTR, 1 = leave it alone
        st.ctr -= 1;
        if (ok)
            ok = (bo & 0x02) ? (st.ctr == 0) : (st.ctr != 0);
    }
    return ok;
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
    case IrOp::ExtSb: case IrOp::ExtSh: case IrOp::ClzW: case IrOp::ShlW:
    case IrOp::ShrW: case IrOp::DivU: case IrOp::MulImm: case IrOp::SubFromImm:
    case IrOp::SubfeCarry:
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
    case IrOp::MulImm: {
        uint32_t a = uint32_t(R(ir.ra));
        uint32_t imm = uint32_t(uint64_t(ir.imm));
        R(ir.rd) = uint64_t(a * imm);
        break;
    }
    case IrOp::SubFromImm: {
        uint32_t a = uint32_t(R(ir.ra));
        uint32_t imm = uint32_t(uint64_t(ir.imm));
        R(ir.rd) = uint64_t(imm - a);
        break;
    }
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
    // Indexed loads/stores: EA = ra + rb, no immediate
    case IrOp::Load32X:  { uint64_t a = R(ir.ra) + R(ir.rb); R(ir.rd) = mem.load(a, 4); break; }
    case IrOp::Store32X: { uint64_t a = R(ir.ra) + R(ir.rb); mem.store(a, 4, R(ir.rd)); break; }
    case IrOp::Load8X:   { uint64_t a = R(ir.ra) + R(ir.rb); R(ir.rd) = mem.load(a, 1); break; }
    case IrOp::Store8X:  { uint64_t a = R(ir.ra) + R(ir.rb); mem.store(a, 1, R(ir.rd)); break; }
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
    case IrOp::SubfeCarry: { // subfe: rd = rb - ra + CA - 1 (32-bit subtract from extended)
        uint64_t a = R(ir.ra), b = R(ir.rb);
        uint64_t ca = st.xer.ca;
        uint64_t result = b + (~a + 1) + ca - 1;
        st.xer.ca = (result < b) ? 1 : 0; // approximate carry
        R(ir.rd) = result;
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
    case IrOp::ExtSb: {
        int8_t v = int8_t(uint8_t(R(ir.ra)));
        R(ir.rd) = uint64_t(int64_t(v));
        break;
    }
    case IrOp::ExtSh: {
        int16_t v = int16_t(uint16_t(R(ir.ra)));
        R(ir.rd) = uint64_t(int64_t(v));
        break;
    }
    case IrOp::ClzW: {
        uint32_t v = uint32_t(R(ir.ra));
        int nz = (v == 0) ? 32 : __builtin_clz(v);
        R(ir.rd) = uint64_t(nz);
        break;
    }
    case IrOp::ShlW: {
        uint32_t v = uint32_t(R(ir.ra));
        uint32_t sh = uint32_t(R(ir.rb)) & 31;
        R(ir.rd) = uint64_t(v << sh);
        break;
    }
    case IrOp::ShrW: {
        uint32_t v = uint32_t(R(ir.ra));
        uint32_t sh = uint32_t(R(ir.rb)) & 31;
        R(ir.rd) = uint64_t(v >> sh);
        break;
    }
    case IrOp::DivU: {
        uint32_t a = uint32_t(R(ir.ra));
        uint32_t b = uint32_t(R(ir.rb));
        R(ir.rd) = (b == 0) ? 0xFFFFFFFFu : uint64_t(a / b);
        break;
    }
    // Control flow. A branch to address 0 has nothing behind it in the
    // reference model, so it ends the run (that is how a return with an unset
    // LR, an unlinked main, stops instead of wrapping to address 0).
    case IrOp::Branch: {
        const uint64_t target = branch_target(st, ir);
        if (ir.link)
            st.lr = st.pc + 4;
        st.pc = target;
        if (st.pc == 0)
            st.halted = true;
        return true; // no fall-through to pc += 4
    }
    case IrOp::BranchCond: {
        const bool taken = bo_taken(st, ir);
        if (taken) {
            const uint64_t target = branch_target(st, ir);
            if (ir.link)
                st.lr = st.pc + 4;
            st.pc = target;
            if (st.pc == 0)
                st.halted = true;
            return true;
        }
        break; // not taken: fall through to pc += 4
    }
    case IrOp::BranchReg: {
        const bool taken = bo_taken(st, ir);
        if (taken) {
            // The low two bits of an indirect target are ignored.
            const uint64_t target = (ir.from_ctr ? st.ctr : st.lr) & ~uint64_t(3);
            if (ir.link)
                st.lr = st.pc + 4;
            st.pc = target;
            if (st.pc == 0)
                st.halted = true;
            return true;
        }
        break;
    }
    case IrOp::MovFromLr: R(ir.rd) = st.lr; break;
    case IrOp::MovToLr:   st.lr = R(ir.ra); break;
    case IrOp::MovToCtr:  st.ctr = R(ir.ra); break;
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
    // Indexed FP loads/stores: EA = ra + rb
    case IrOp::FLoadX: {
        uint32_t bits = uint32_t(mem.load(R(ir.ra) + R(ir.rb), 4));
        float fv;
        static_assert(sizeof(fv) == sizeof(bits), "float32");
        __builtin_memcpy(&fv, &bits, 4);
        st.f[ir.rd & 31] = double(fv);
        break;
    }
    case IrOp::StoreFX: {
        float fv = float(st.f[ir.rd & 31]);
        uint32_t bits;
        __builtin_memcpy(&bits, &fv, 4);
        mem.store(R(ir.ra) + R(ir.rb), 4, bits);
        break;
    }
    // Single-precision arithmetic (primary 59)
    case IrOp::FArithSP: {
        double a = st.f[ir.ra & 31], b = st.f[ir.rb & 31];
        double v = ir.imm == 0 ? a + b : ir.imm == 1 ? a - b : ir.imm == 2 ? a * b : a / b;
        st.f[ir.rd & 31] = v;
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

size_t interp_run(InterpState &st, GuestMemory &mem,
                  const std::vector<IrInst> &block) {
    size_t done = 0;
    for (const IrInst &ir : block) {
        const uint64_t next = st.pc + 4; // where sequential execution goes
        if (!interp_step(st, mem, ir))
            break;
        ++done;
        if (st.halted)
            break;
        if (st.pc != next)
            break; // a taken branch left the block
    }
    return done;
}

InterpRun interp_run_mem(InterpState &st, GuestMemory &mem, uint64_t origin,
                         uint64_t max_steps) {
    InterpRun run;
    // In this reference model a guest address is an offset into the flat guest
    // image, so code is fetchable in [origin, image size).
    const uint64_t end = uint64_t(mem.bytes.size());
    std::vector<uint32_t> words;
    while (run.steps < max_steps) {
        if (!st.halted && (st.pc < origin || st.pc + 4 > end)) {
            run.reason = "no code at pc";
            return run;
        }
        if (st.halted) {
            run.halted = true;
            run.reason = "branch to 0";
            return run;
        }
        // Lift a block at the current pc. Bounds are checked above, and the
        // block stops by itself at the first branch or unliftable word.
        words.clear();
        const uint64_t room = (end - st.pc) / 4;
        const size_t n = size_t(room < 64 ? room : 64);
        for (size_t i = 0; i < n; ++i)
            words.push_back(uint32_t(mem.load(st.pc + i * 4, 4)));
        std::vector<IrInst> block = ppc_lift_block(words.data(), words.size());
        if (block.empty()) {
            run.reason = "undecodable";
            return run;
        }
        const size_t done = interp_run(st, mem, block);
        run.steps += done;
        if (st.halted) {
            run.halted = true;
            run.reason = "branch to 0";
            return run;
        }
        if (done == 0) { // nothing executed: would loop forever
            run.reason = "unsupported instruction";
            return run;
        }
    }
    run.reason = "max_steps";
    return run;
}

} // namespace rottr