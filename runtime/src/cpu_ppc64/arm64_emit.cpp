#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/ppc_context.h"

#include <cstddef>

// offsetof on PpcContext (standard layout, but with default member
// initializers) is what we want: the emitted code addresses the real struct.
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

namespace rottr {

namespace {

// ---- host registers --------------------------------------------------------
constexpr int XCTX = 0;  // PpcContext*
constexpr int XMEM = 1;  // guest memory base
constexpr int T0 = 9, T1 = 10, T2 = 11, T3 = 12, T4 = 13, T5 = 15; // scratch
constexpr int XZR = 31;

// ---- PpcContext layout (checked at compile time) ---------------------------
constexpr uint32_t kOffR   = uint32_t(offsetof(PpcContext, r));
constexpr uint32_t kOffCr  = uint32_t(offsetof(PpcContext, cr));
constexpr uint32_t kOffLr  = uint32_t(offsetof(PpcContext, lr));
constexpr uint32_t kOffCtr = uint32_t(offsetof(PpcContext, ctr));
constexpr uint32_t kOffXer = uint32_t(offsetof(PpcContext, xer));
constexpr uint32_t kOffPc  = uint32_t(offsetof(PpcContext, pc));
constexpr uint32_t kCrSize = uint32_t(sizeof(CrField));
constexpr uint32_t kOffXerSo = kOffXer + uint32_t(offsetof(PpcXer, so));
constexpr uint32_t kOffXerCa = kOffXer + uint32_t(offsetof(PpcXer, ca));
static_assert(kOffR % 8 == 0 && kOffLr % 8 == 0 && kOffCtr % 8 == 0 &&
                  kOffPc % 8 == 0,
              "64-bit ldr/str need 8-byte aligned offsets");
static_assert(kOffR + 8 * 31 <= 32760, "ldr x offset must fit imm12*8");
static_assert(kOffPc <= 32760, "ldr x offset must fit imm12*8");
static_assert(kOffCr + 8 * kCrSize + 4 <= 4095, "ldrb offset must fit imm12");
static_assert(kOffXerCa <= 4095 && kOffXerSo <= 4095, "ldrb offset must fit imm12");

// ---- AArch64 encoders (each checked against llvm-mc, see tests) -------------
uint32_t movz(int rd, uint32_t imm16, int hw) {
    return 0xD2800000u | (uint32_t(hw) << 21) | ((imm16 & 0xFFFF) << 5) | uint32_t(rd);
}
uint32_t movk(int rd, uint32_t imm16, int hw) {
    return 0xF2800000u | (uint32_t(hw) << 21) | ((imm16 & 0xFFFF) << 5) | uint32_t(rd);
}
uint32_t rrr(uint32_t base, int rd, int rn, int rm) {
    return base | (uint32_t(rm) << 16) | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t ri(uint32_t base, int rd, int rn, uint32_t imm12) {
    return base | ((imm12 & 0xFFF) << 10) | (uint32_t(rn) << 5) | uint32_t(rd);
}
uint32_t add_reg(int d, int n, int m) { return rrr(0x8B000000u, d, n, m); }
uint32_t sub_reg(int d, int n, int m) { return rrr(0xCB000000u, d, n, m); }
uint32_t subs_reg(int d, int n, int m) { return rrr(0xEB000000u, d, n, m); }
uint32_t and_reg(int d, int n, int m) { return rrr(0x8A000000u, d, n, m); }
uint32_t bic_reg(int d, int n, int m) { return rrr(0x8A200000u, d, n, m); }
uint32_t orr_reg(int d, int n, int m) { return rrr(0xAA000000u, d, n, m); }
uint32_t orn_reg(int d, int n, int m) { return rrr(0xAA200000u, d, n, m); }
uint32_t eor_reg(int d, int n, int m) { return rrr(0xCA000000u, d, n, m); }
uint32_t mul_reg(int d, int n, int m) { return rrr(0x9B007C00u, d, n, m); }
uint32_t add_imm(int d, int n, uint32_t i) { return ri(0x91000000u, d, n, i); }
uint32_t sub_imm(int d, int n, uint32_t i) { return ri(0xD1000000u, d, n, i); }
uint32_t subs_imm(int d, int n, uint32_t i) { return ri(0xF1000000u, d, n, i); }
uint32_t mov_w(int d, int m) { return 0x2A0003E0u | (uint32_t(m) << 16) | uint32_t(d); } // mov wd, wm
uint32_t sxtw(int d, int n) { return 0x93407C00u | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t sxth(int d, int n) { return 0x93403C00u | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t asr_imm(int d, int n, uint32_t s) { return 0x9340FC00u | (s << 16) | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t ror_w(int d, int n, uint32_t s) { return 0x13800000u | (uint32_t(n) << 16) | (s << 10) | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t rev_w(int d, int n) { return 0x5AC00800u | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t rev_x(int d, int n) { return 0xDAC00C00u | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t rev16_w(int d, int n) { return 0x5AC00400u | (uint32_t(n) << 5) | uint32_t(d); }
uint32_t ldr_x(int t, int n, uint32_t byteoff) { return 0xF9400000u | ((byteoff / 8) << 10) | (uint32_t(n) << 5) | uint32_t(t); }
uint32_t str_x(int t, int n, uint32_t byteoff) { return 0xF9000000u | ((byteoff / 8) << 10) | (uint32_t(n) << 5) | uint32_t(t); }
uint32_t ldrb(int t, int n, uint32_t off) { return 0x39400000u | (off << 10) | (uint32_t(n) << 5) | uint32_t(t); }
uint32_t strb(int t, int n, uint32_t off) { return 0x39000000u | (off << 10) | (uint32_t(n) << 5) | uint32_t(t); }
// ldr/str Xt|Wt, [Xn, Xm] (register offset, no extend/shift). size: 1,2,4,8
uint32_t ldr_reg(int size, int t, int n, int m) {
    const uint32_t base = size == 8 ? 0xF8606800u : size == 4 ? 0xB8606800u
                          : size == 2 ? 0x78606800u : 0x38606800u;
    return base | (uint32_t(m) << 16) | (uint32_t(n) << 5) | uint32_t(t);
}
uint32_t str_reg(int size, int t, int n, int m) {
    const uint32_t base = size == 8 ? 0xF8206800u : size == 4 ? 0xB8206800u
                          : size == 2 ? 0x78206800u : 0x38206800u;
    return base | (uint32_t(m) << 16) | (uint32_t(n) << 5) | uint32_t(t);
}
// CSET Wd, cond  == CSINC Wd, WZR, WZR, invert(cond)
enum Cond { EQ = 0, NE = 1, HS = 2, LO = 3, HI = 8, LS = 9, GE = 10, LT = 11, GT = 12, LE = 13 };
uint32_t cset(int d, Cond inverse) { return 0x1A9F07E0u | (uint32_t(inverse) << 12) | uint32_t(d); }
uint32_t cbz_x(int t, int32_t words) { return 0xB4000000u | ((uint32_t(words) & 0x7FFFF) << 5) | uint32_t(t); }
uint32_t cbnz_x(int t, int32_t words) { return 0xB5000000u | ((uint32_t(words) & 0x7FFFF) << 5) | uint32_t(t); }
uint32_t cbz_w(int t, int32_t words) { return 0x34000000u | ((uint32_t(words) & 0x7FFFF) << 5) | uint32_t(t); }
uint32_t cbnz_w(int t, int32_t words) { return 0x35000000u | ((uint32_t(words) & 0x7FFFF) << 5) | uint32_t(t); }
constexpr uint32_t kRet = 0xD65F03C0u;
constexpr uint32_t kNop = 0xD503201Fu;

uint32_t rot_mask(uint32_t mb, uint32_t me) {
    mb &= 31; me &= 31;
    if (mb <= me)
        return (0xFFFFFFFFu >> (31 - me)) & (0xFFFFFFFFu << mb);
    return (0xFFFFFFFFu >> (31 - me)) | (0xFFFFFFFFu << mb);
}

bool int_result_op(IrOp op) { // keep identical to the interpreter's list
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

// Instruction buffer with the guest-state helpers.
struct E {
    std::vector<uint32_t> w;
    void put(uint32_t x) { w.push_back(x); }
    size_t here() const { return w.size(); }

    static uint32_t roff(int n) { return kOffR + 8u * uint32_t(n & 31); }
    void ldg(int t, int n) { put(ldr_x(t, XCTX, roff(n))); } // t = guest r[n]
    void stg(int t, int n) { put(str_x(t, XCTX, roff(n))); } // guest r[n] = t

    void mov64(int t, uint64_t v) {
        put(movz(t, uint32_t(v & 0xFFFF), 0));
        for (int hw = 1; hw < 4; ++hw) {
            const uint32_t c = uint32_t((v >> (16 * hw)) & 0xFFFF);
            if (c)
                put(movk(t, c, hw));
        }
    }
    // d = n + imm (64-bit wrap); uses T5 for large immediates.
    void add_i64(int d, int n, int64_t imm) {
        if (imm >= 0 && imm < 4096) {
            put(add_imm(d, n, uint32_t(imm)));
        } else if (imm < 0 && imm > -4096) {
            put(sub_imm(d, n, uint32_t(-imm)));
        } else {
            mov64(T5, uint64_t(imm));
            put(add_reg(d, n, T5));
        }
    }
    void store_pc(uint64_t pc) {
        mov64(T0, pc);
        put(str_x(T0, XCTX, kOffPc));
    }
    // Flags are set; write CR[crf] = {LT,GT,EQ} from them and SO from XER.SO.
    void cr_from_flags(int crf, bool is_unsigned) {
        const uint32_t base = kOffCr + kCrSize * uint32_t(crf & 7);
        put(cset(T2, is_unsigned ? HS : GE)); // lt / lo
        put(strb(T2, XCTX, base + uint32_t(offsetof(CrField, lt))));
        put(cset(T2, is_unsigned ? LS : LE)); // gt / hi
        put(strb(T2, XCTX, base + uint32_t(offsetof(CrField, gt))));
        put(cset(T2, NE));                    // eq
        put(strb(T2, XCTX, base + uint32_t(offsetof(CrField, eq))));
        put(ldrb(T2, XCTX, kOffXerSo));
        put(strb(T2, XCTX, base + uint32_t(offsetof(CrField, so))));
    }
    // Compare operand preparation for a 32-bit (L=0) or 64-bit (L=1) compare.
    void narrow(int t, bool is64, bool is_unsigned) {
        if (is64) return;
        put(is_unsigned ? mov_w(t, t) : sxtw(t, t));
    }
};

// Record bit: CR[crf] from the signed result in guest rd compared with 0.
void emit_rc(E &e, const IrInst &ir) {
    e.ldg(T0, ir.rd);
    e.put(subs_imm(XZR, T0, 0));
    e.cr_from_flags(ir.crf, false);
}

// Emit the load/store effective address into T0.
void emit_ea(E &e, const IrInst &ir) {
    e.ldg(T0, ir.ra);
    e.add_i64(T0, T0, ir.imm);
}

bool emit_op(E &e, const IrInst &ir);

} // namespace

// Fixed-up forward conditional skips inside branch sequences.
namespace {
struct Fix { size_t at; bool is_x; bool nz; int reg; };
void patch(E &e, const Fix &f, size_t target) {
    const int32_t words = int32_t(target) - int32_t(f.at);
    e.w[f.at] = f.is_x ? (f.nz ? cbnz_x(f.reg, words) : cbz_x(f.reg, words))
                       : (f.nz ? cbnz_w(f.reg, words) : cbz_w(f.reg, words));
}

// bc / bclr / bcctr. Mirrors ppc64_interp bo_taken(): CTR is decremented first
// when BO[2]=0, the CTR test and the CR-bit test follow, the target is read
// after the decrement, and LR (for link) is written after the target is read.
bool emit_branch(E &e, const IrInst &ir) {
    const int bo = ir.bo & 0x1F;
    std::vector<Fix> not_taken;
    if (!(bo & 0x04)) { // decrement CTR
        e.put(ldr_x(T0, XCTX, kOffCtr));
        e.put(sub_imm(T0, T0, 1));
        e.put(str_x(T0, XCTX, kOffCtr));
        // BO[1]=1: branch if CTR == 0; BO[1]=0: branch if CTR != 0.
        not_taken.push_back({e.here(), true, (bo & 0x02) != 0, T0});
        e.put(0); // patched below
    }
    if (!(bo & 0x10)) { // test a CR bit
        const int bit = ir.bi & 31;
        const uint32_t field = uint32_t((bit >> 2) & 7);
        const int pos = bit & 3; // 0 lt, 1 gt, 2 eq, 3 so
        static const uint32_t kPos[4] = {
            uint32_t(offsetof(CrField, lt)), uint32_t(offsetof(CrField, gt)),
            uint32_t(offsetof(CrField, eq)), uint32_t(offsetof(CrField, so))};
        e.put(ldrb(T1, XCTX, kOffCr + kCrSize * field + kPos[pos]));
        // BO[3]=1: branch if the bit is set; else if it is clear.
        not_taken.push_back({e.here(), false, (bo & 0x08) == 0, T1});
        e.put(0);
    }
    // Taken path.
    if (ir.op == IrOp::BranchReg) {
        e.put(ldr_x(T3, XCTX, ir.from_ctr ? kOffCtr : kOffLr));
        e.put(movz(T4, 3, 0));
        e.put(bic_reg(T3, T3, T4)); // target &= ~3
        if (ir.link) {
            e.mov64(T0, uint64_t(ir.pc) + 4);
            e.put(str_x(T0, XCTX, kOffLr));
        }
        e.put(str_x(T3, XCTX, kOffPc));
    } else {
        const uint64_t target = (ir.absolute ? 0 : uint64_t(ir.pc)) + uint64_t(ir.imm);
        if (ir.link) {
            e.mov64(T0, uint64_t(ir.pc) + 4);
            e.put(str_x(T0, XCTX, kOffLr));
        }
        e.store_pc(target);
    }
    e.put(kRet);
    if (not_taken.empty())
        return true; // always taken (e.g. blr): no fall-through path needed
    // Not-taken path: fall through to the next guest instruction.
    const size_t nt = e.here();
    for (const Fix &f : not_taken)
        patch(e, f, nt);
    e.store_pc(uint64_t(ir.pc) + 4);
    e.put(kRet);
    return true;
}

bool emit_op(E &e, const IrInst &ir) {
    const int rd = ir.rd & 31, ra = ir.ra & 31, rb = ir.rb & 31;
    switch (ir.op) {
    case IrOp::Nop:
        e.put(kNop);
        return true;
    case IrOp::MovImm:
        e.mov64(T0, uint64_t(ir.imm));
        e.stg(T0, rd);
        break;
    case IrOp::MovReg:
        e.ldg(T0, ra);
        e.stg(T0, rd);
        break;
    case IrOp::Add: case IrOp::Mul: case IrOp::And: case IrOp::Or:
    case IrOp::Xor: case IrOp::Nor: case IrOp::SubFrom:
        e.ldg(T0, ra);
        e.ldg(T1, rb);
        switch (ir.op) {
        case IrOp::Add:     e.put(add_reg(T2, T0, T1)); break;
        case IrOp::Mul:     e.put(mul_reg(T2, T0, T1)); break;
        case IrOp::And:     e.put(and_reg(T2, T0, T1)); break;
        case IrOp::Or:      e.put(orr_reg(T2, T0, T1)); break;
        case IrOp::Xor:     e.put(eor_reg(T2, T0, T1)); break;
        case IrOp::Nor:     e.put(orr_reg(T2, T0, T1)); e.put(orn_reg(T2, XZR, T2)); break;
        default:            e.put(sub_reg(T2, T1, T0)); break; // SubFrom: rb - ra
        }
        e.stg(T2, rd);
        break;
    case IrOp::Neg:
        e.ldg(T0, ra);
        e.put(sub_reg(T2, XZR, T0));
        e.stg(T2, rd);
        break;
    case IrOp::AddImm:
        e.ldg(T0, ra);
        e.add_i64(T2, T0, ir.imm);
        e.stg(T2, rd);
        break;
    case IrOp::AndImm: case IrOp::OrImm: case IrOp::XorImm:
        e.ldg(T0, ra);
        e.mov64(T1, uint64_t(ir.imm));
        e.put(ir.op == IrOp::AndImm ? and_reg(T2, T0, T1)
              : ir.op == IrOp::OrImm ? orr_reg(T2, T0, T1) : eor_reg(T2, T0, T1));
        e.stg(T2, rd);
        break;
    case IrOp::Load: case IrOp::Load8: case IrOp::Load16: case IrOp::Load16S:
    case IrOp::Load32: case IrOp::Load32S: {
        emit_ea(e, ir);
        const int size = ir.op == IrOp::Load ? 8 : ir.op == IrOp::Load8 ? 1
                         : (ir.op == IrOp::Load16 || ir.op == IrOp::Load16S) ? 2 : 4;
        e.put(ldr_reg(size, T1, XMEM, T0));
        if (size == 8) e.put(rev_x(T1, T1));
        if (size == 4) e.put(rev_w(T1, T1));
        if (size == 2) e.put(rev16_w(T1, T1));
        if (ir.op == IrOp::Load16S) e.put(sxth(T1, T1));
        if (ir.op == IrOp::Load32S) e.put(sxtw(T1, T1));
        if (ir.update && ir.ra)
            e.stg(T0, ra);
        e.stg(T1, rd); // the loaded value wins when rA == rD
        break;
    }
    case IrOp::Store: case IrOp::Store8: case IrOp::Store16: case IrOp::Store32: {
        emit_ea(e, ir);
        const int size = ir.op == IrOp::Store ? 8 : ir.op == IrOp::Store8 ? 1
                         : ir.op == IrOp::Store16 ? 2 : 4;
        e.ldg(T1, rd);
        if (size == 8) e.put(rev_x(T1, T1));
        if (size == 4) e.put(rev_w(T1, T1));
        if (size == 2) e.put(rev16_w(T1, T1));
        e.put(str_reg(size, T1, XMEM, T0));
        if (ir.update && ir.ra)
            e.stg(T0, ra);
        return true;
    }
    case IrOp::CmpImm: case IrOp::CmpImmU: {
        const bool u = ir.op == IrOp::CmpImmU;
        e.ldg(T0, ra);
        e.narrow(T0, ir.is64, u);
        e.mov64(T1, uint64_t(ir.imm));
        e.put(subs_reg(XZR, T0, T1));
        e.cr_from_flags(ir.crf, u);
        return true;
    }
    case IrOp::CmpReg: case IrOp::CmpRegU: {
        const bool u = ir.op == IrOp::CmpRegU;
        e.ldg(T0, ra);
        e.ldg(T1, rb);
        e.narrow(T0, ir.is64, u);
        e.narrow(T1, ir.is64, u);
        e.put(subs_reg(XZR, T0, T1));
        e.cr_from_flags(ir.crf, u);
        return true;
    }
    case IrOp::AddCarry: // rd = ra + imm ; CA = (sum < ra) unsigned
        e.ldg(T0, ra);
        e.mov64(T1, uint64_t(ir.imm));
        e.put(add_reg(T2, T0, T1));
        e.put(subs_reg(XZR, T2, T0));
        e.put(cset(T3, HS)); // lo
        e.put(strb(T3, XCTX, kOffXerCa));
        e.stg(T2, rd);
        break;
    case IrOp::SubfcCarry: // rd = rb - ra ; CA = (rb >= ra) unsigned
        e.ldg(T0, ra);
        e.ldg(T1, rb);
        e.put(subs_reg(T2, T1, T0)); // flags from rb - ra: HS means rb >= ra
        e.put(cset(T3, LO));         // cset hs
        e.put(strb(T3, XCTX, kOffXerCa));
        e.stg(T2, rd);
        break;
    case IrOp::RotMask:
        e.ldg(T0, ra);
        e.put(ror_w(T0, T0, (32 - (ir.sh & 31)) & 31)); // rotl32 by sh
        e.mov64(T1, rot_mask(ir.mb, ir.me));
        e.put(and_reg(T2, T0, T1));
        e.stg(T2, rd);
        break;
    case IrOp::RotInsert: // rd = (ra & ~mask) | (rotl32(rb, sh) & mask), 32-bit
        e.ldg(T0, rb);
        e.put(ror_w(T0, T0, (32 - (ir.sh & 31)) & 31));
        e.mov64(T1, rot_mask(ir.mb, ir.me));
        e.put(and_reg(T0, T0, T1));
        e.ldg(T2, ra);
        e.put(mov_w(T2, T2)); // dst = uint32(ra)
        e.put(bic_reg(T2, T2, T1));
        e.put(orr_reg(T2, T2, T0));
        e.stg(T2, rd);
        break;
    case IrOp::Srawi:
        e.ldg(T0, ra);
        e.put(sxtw(T0, T0));
        e.put(asr_imm(T2, T0, ir.sh & 31));
        e.stg(T2, rd);
        break;
    case IrOp::Extsw:
        e.ldg(T0, ra);
        e.put(sxtw(T2, T0));
        e.stg(T2, rd);
        break;
    case IrOp::MovFromLr:
        e.put(ldr_x(T0, XCTX, kOffLr));
        e.stg(T0, rd);
        return true;
    case IrOp::MovToLr:
        e.ldg(T0, ra);
        e.put(str_x(T0, XCTX, kOffLr));
        return true;
    case IrOp::MovToCtr:
        e.ldg(T0, ra);
        e.put(str_x(T0, XCTX, kOffCtr));
        return true;
    case IrOp::Branch: {
        const uint64_t target = (ir.absolute ? 0 : uint64_t(ir.pc)) + uint64_t(ir.imm);
        if (ir.link) {
            e.mov64(T0, uint64_t(ir.pc) + 4);
            e.put(str_x(T0, XCTX, kOffLr));
        }
        e.store_pc(target);
        e.put(kRet);
        return true;
    }
    case IrOp::BranchCond: case IrOp::BranchReg:
        return emit_branch(e, ir);
    default: // FP ops, Unknown: not emitted
        return false;
    }
    if (ir.rc && int_result_op(ir.op))
        emit_rc(e, ir);
    return true;
}
} // namespace

namespace {
bool is_branch(IrOp op) {
    return op == IrOp::Branch || op == IrOp::BranchCond || op == IrOp::BranchReg;
}
} // namespace

bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out) {
    E e;
    if (!emit_op(e, ir))
        return false;
    out.insert(out.end(), e.w.begin(), e.w.end());
    return true;
}

void arm64_emit_fallthrough(uint64_t next_pc, std::vector<uint32_t> &out) {
    E e;
    e.store_pc(next_pc);
    e.put(kRet);
    out.insert(out.end(), e.w.begin(), e.w.end());
}

bool arm64_emit_block(const std::vector<IrInst> &block, std::vector<uint32_t> &out) {
    if (block.empty())
        return false;
    E e;
    for (size_t i = 0; i < block.size(); ++i) {
        if (is_branch(block[i].op) && i + 1 != block.size())
            return false; // code after a branch would be unreachable
        if (!emit_op(e, block[i]))
            return false;
    }
    if (!is_branch(block.back().op)) {
        e.store_pc(uint64_t(block.back().pc) + 4);
        e.put(kRet);
    }
    out.insert(out.end(), e.w.begin(), e.w.end());
    return true;
}

} // namespace rottr
