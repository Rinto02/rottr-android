// arm64_cases.h - shared corpus for checking the arm64 emitter against the
// reference interpreter. Used by test_arm64_exec (runs the emitted code on an
// aarch64 host) and by tools/emit_vectors.cpp (dumps cases for a test harness).
//
// Each case is a block of real PPC words, an initial guest CPU state and an
// initial guest memory image. The expected result comes from the interpreter.
#pragma once

#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "cpu_ppc64/ppc64_lift.h"
#include "cpu_ppc64/ppc_context.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace rottr {
namespace cases {

constexpr uint32_t kMemSize = 0x1000;
constexpr int kBase = 28; // r28 holds a valid guest address for memory ops
constexpr uint64_t kBaseAddr = 0x800;

// ---- PPC encoders -----------------------------------------------------------
inline uint32_t D(uint32_t op, int rt, int ra, int imm) {
    return (op << 26) | (uint32_t(rt) << 21) | (uint32_t(ra) << 16) | (uint32_t(imm) & 0xFFFF);
}
inline uint32_t X(int rt, int ra, int rb, uint32_t xo, int rc = 0) {
    return (31u << 26) | (uint32_t(rt) << 21) | (uint32_t(ra) << 16) |
           (uint32_t(rb) << 11) | (xo << 1) | uint32_t(rc);
}
inline uint32_t RLW(uint32_t op, int rs, int ra, int sh, int mb, int me, int rc) {
    return (op << 26) | (uint32_t(rs) << 21) | (uint32_t(ra) << 16) |
           (uint32_t(sh) << 11) | (uint32_t(mb) << 6) | (uint32_t(me) << 1) | uint32_t(rc);
}
inline uint32_t CMPI(uint32_t op, int bf, int l, int ra, int imm) {
    return (op << 26) | (uint32_t(bf) << 23) | (uint32_t(l) << 21) | (uint32_t(ra) << 16) | (uint32_t(imm) & 0xFFFF);
}
inline uint32_t CMPR(uint32_t xo, int bf, int l, int ra, int rb) {
    return (31u << 26) | (uint32_t(bf) << 23) | (uint32_t(l) << 21) | (uint32_t(ra) << 16) | (uint32_t(rb) << 11) | (xo << 1);
}
inline uint32_t SPR(uint32_t xo, int rt, int spr) { // mfspr/mtspr
    const uint32_t f = ((uint32_t(spr) & 31) << 5) | (uint32_t(spr) >> 5);
    return (31u << 26) | (uint32_t(rt) << 21) | (f << 11) | (xo << 1);
}
inline uint32_t BC(int bo, int bi, int disp, int lk) {
    return (16u << 26) | (uint32_t(bo) << 21) | (uint32_t(bi) << 16) | (uint32_t(disp) & 0xFFFC) | uint32_t(lk);
}
inline uint32_t B(int disp, int lk) {
    return (18u << 26) | (uint32_t(disp) & 0x3FFFFFC) | uint32_t(lk);
}
inline uint32_t BCLR(int bo, int bi, int lk) { return (19u << 26) | (uint32_t(bo) << 21) | (uint32_t(bi) << 16) | (16u << 1) | uint32_t(lk); }
inline uint32_t BCCTR(int bo, int bi, int lk) { return (19u << 26) | (uint32_t(bo) << 21) | (uint32_t(bi) << 16) | (528u << 1) | uint32_t(lk); }

// ---- case type ---------------------------------------------------------------
struct Case {
    std::string name;
    std::vector<uint32_t> ppc;
    PpcContext init;
    std::vector<uint8_t> mem;
};

struct Result {
    PpcContext ctx;
    std::vector<uint8_t> mem;
};

inline InterpState to_interp(const PpcContext &c) {
    InterpState st;
    for (int i = 0; i < 32; ++i) st.r[i] = c.r[i];
    for (int i = 0; i < 8; ++i) st.cr[i] = c.cr[i];
    st.lr = c.lr; st.ctr = c.ctr; st.xer = c.xer; st.pc = c.pc;
    return st;
}
inline PpcContext from_interp(const PpcContext &base, const InterpState &st) {
    PpcContext c = base;
    for (int i = 0; i < 32; ++i) c.r[i] = st.r[i];
    for (int i = 0; i < 8; ++i) c.cr[i] = st.cr[i];
    c.lr = st.lr; c.ctr = st.ctr; c.xer = st.xer; c.pc = st.pc;
    return c;
}

inline std::vector<IrInst> lift(const Case &c) {
    return ppc_lift_block(c.ppc.data(), c.ppc.size(), uint32_t(c.init.pc));
}

// Reference result: lift the block and run the interpreter. Returns false if
// the block lifts to nothing.
inline bool reference(const Case &c, Result &out) {
    std::vector<IrInst> ir = lift(c);
    if (ir.empty()) return false;
    InterpState st = to_interp(c.init);
    GuestMemory gm;
    gm.bytes = c.mem;
    interp_run(st, gm, ir);
    out.ctx = from_interp(c.init, st);
    out.mem = gm.bytes;
    return true;
}

inline bool ctx_equal(const PpcContext &a, const PpcContext &b, std::string *why = nullptr) {
    auto fail = [&](const std::string &m) { if (why) *why = m; return false; };
    for (int i = 0; i < 32; ++i)
        if (a.r[i] != b.r[i]) return fail("r" + std::to_string(i));
    for (int i = 0; i < 8; ++i) {
        if (a.cr[i].lt != b.cr[i].lt) return fail("cr" + std::to_string(i) + ".lt");
        if (a.cr[i].gt != b.cr[i].gt) return fail("cr" + std::to_string(i) + ".gt");
        if (a.cr[i].eq != b.cr[i].eq) return fail("cr" + std::to_string(i) + ".eq");
        if (a.cr[i].so != b.cr[i].so) return fail("cr" + std::to_string(i) + ".so");
    }
    if (a.lr != b.lr) return fail("lr");
    if (a.ctr != b.ctr) return fail("ctr");
    if (a.xer.ca != b.xer.ca) return fail("xer.ca");
    if (a.xer.so != b.xer.so) return fail("xer.so");
    if (a.pc != b.pc) return fail("pc");
    return true;
}

// ---- corpus -----------------------------------------------------------------
struct Rng {
    uint64_t s;
    uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    uint32_t below(uint32_t n) { return uint32_t(next() % n); }
};

inline uint64_t rand_value(Rng &g) {
    static const uint64_t edge[] = {0, 1, ~0ull, 0x7FFFFFFFull, 0x80000000ull,
                                    0xFFFFFFFFull, 0x100000000ull, 0x8000000000000000ull,
                                    0x7FFFFFFFFFFFFFFFull, 0xFFFF, 0x8000, 0x12345678ull};
    if (g.below(3) == 0) return edge[g.below(sizeof(edge) / sizeof(edge[0]))];
    return g.next();
}

inline Case blank(const std::string &name, Rng &g) {
    Case c;
    c.name = name;
    for (int i = 0; i < 32; ++i) c.init.r[i] = rand_value(g);
    c.init.r[kBase] = kBaseAddr;
    for (int i = 0; i < 8; ++i) {
        c.init.cr[i].lt = uint8_t(g.below(2));
        c.init.cr[i].gt = uint8_t(g.below(2));
        c.init.cr[i].eq = uint8_t(g.below(2));
        c.init.cr[i].so = uint8_t(g.below(2));
    }
    c.init.xer.so = uint8_t(g.below(2));
    c.init.xer.ca = uint8_t(g.below(2));
    c.init.lr = (g.next() & 0xFFFFFF0ull);
    static const uint64_t ctrs[] = {0, 1, 2, 5, 0x100000000ull};
    c.init.ctr = ctrs[g.below(5)];
    c.init.pc = 0;
    c.mem.resize(kMemSize);
    for (auto &b : c.mem) b = uint8_t(g.next());
    return c;
}

// One random instruction. `reg()` stays in r3..r10 so r28 (memory base) is only
// ever changed by update-form loads/stores, within a small safe range.
inline uint32_t random_insn(Rng &g) {
    auto reg = [&]() { return int(3 + g.below(8)); };
    auto simm = [&]() { return int(int16_t(g.next())); };
    auto smallo = [&](int mult) { return int(int(g.below(0x80)) - 0x40) & ~(mult - 1); };
    const int rc = int(g.below(2));
    switch (g.below(44)) {
    case 0: return D(14, reg(), reg(), simm());             // addi
    case 1: return D(15, reg(), reg(), simm());             // addis
    case 2: return D(24, reg(), reg(), simm());             // ori
    case 3: return D(25, reg(), reg(), simm());             // oris
    case 4: return D(26, reg(), reg(), simm());             // xori
    case 5: return D(27, reg(), reg(), simm());             // xoris
    case 6: return D(28, reg(), reg(), simm());             // andi.
    case 7: return D(29, reg(), reg(), simm());             // andis.
    case 8: return X(reg(), reg(), reg(), 266, rc);         // add
    case 9: return X(reg(), reg(), reg(), 40, rc);          // subf
    case 10: return X(reg(), reg(), 0, 104, rc);            // neg
    case 11: return X(reg(), reg(), reg(), 235, rc);        // mullw
    case 12: return X(reg(), reg(), reg(), 28, rc);         // and (rs=rt field)
    case 13: return X(reg(), reg(), reg(), 444, rc);        // or
    case 14: return X(reg(), reg(), reg(), 316, rc);        // xor
    case 15: return X(reg(), reg(), reg(), 124, rc);        // nor
    case 16: return RLW(21, reg(), reg(), int(g.below(32)), int(g.below(32)), int(g.below(32)), rc); // rlwinm
    case 17: return RLW(20, reg(), reg(), int(g.below(32)), int(g.below(32)), int(g.below(32)), rc); // rlwimi
    case 18: return X(reg(), reg(), int(g.below(32)), 824, rc); // srawi
    case 19: return X(reg(), reg(), 0, 986, rc);            // extsw
    case 20: return D(12, reg(), reg(), simm());            // addic
    case 21: return D(13, reg(), reg(), simm());            // addic.
    case 22: return X(reg(), reg(), reg(), 8, rc);          // subfc
    case 23: return CMPI(11, int(g.below(8)), int(g.below(2)), reg(), simm()); // cmpwi/cmpdi
    case 24: return CMPI(10, int(g.below(8)), int(g.below(2)), reg(), simm()); // cmplwi/cmpldi
    case 25: return CMPR(0, int(g.below(8)), int(g.below(2)), reg(), reg());   // cmpw/cmpd
    case 26: return CMPR(32, int(g.below(8)), int(g.below(2)), reg(), reg());  // cmplw/cmpld
    case 27: return D(32, reg(), kBase, smallo(1));         // lwz
    case 28: return D(33, reg(), kBase, smallo(1));         // lwzu
    case 29: return D(34, reg(), kBase, smallo(1));         // lbz
    case 30: return D(40, reg(), kBase, smallo(1));         // lhz
    case 31: return D(42, reg(), kBase, smallo(1));         // lha
    case 32: return D(58, reg(), kBase, smallo(4));         // ld
    case 33: return D(58, reg(), kBase, smallo(4) | 2);     // lwa
    case 34: return D(36, reg(), kBase, smallo(1));         // stw
    case 35: return D(37, reg(), kBase, smallo(1));         // stwu
    case 36: return D(38, reg(), kBase, smallo(1));         // stb
    case 37: return D(44, reg(), kBase, smallo(1));         // sth
    case 38: return D(62, reg(), kBase, smallo(4));         // std
    case 39: return D(41, reg(), kBase, smallo(1));         // lhzu
    case 40: return SPR(339, reg(), 8);                     // mflr
    case 41: return SPR(467, reg(), 8);                     // mtlr
    case 42: return SPR(467, reg(), 9);                     // mtctr
    default: return D(14, reg(), 0, simm());                // li
    }
}

inline uint32_t random_ender(Rng &g) {
    const int disp = int(int(g.below(0x40)) - 0x20) * 4;
    switch (g.below(7)) {
    case 0: return B(disp + 0x100, int(g.below(2)));
    case 1: return BC(int(g.below(32)), int(g.below(32)), disp, int(g.below(2)));
    case 2: return BCLR(int(g.below(32)), int(g.below(32)), int(g.below(2)));
    case 3: return BCCTR(int(g.below(32)), int(g.below(32)), int(g.below(2)));
    case 4: return BCLR(20, 0, 0);       // blr
    case 5: return BC(16, 0, disp, 0);   // bdnz
    default: return 0x60000000u;         // nop (block falls through)
    }
}

inline std::vector<Case> make_cases(uint64_t seed, int random_count) {
    Rng g{seed};
    std::vector<Case> v;
    // Directed: the original sanity blocks.
    {
        Case c = blank("li_li_add_blr", g);
        c.ppc = {0x38600001u, 0x38800002u, 0x7c632214u, 0x4e800020u};
        v.push_back(c);
    }
    {
        Case c = blank("xor_blr", g);
        c.ppc = {0x7cc53a78u, 0x4e800020u};
        c.init.r[6] = 0x0F; c.init.r[7] = 0x33;
        v.push_back(c);
    }
    // A7 regression: the old fixed mapping clobbered the host link register and
    // zero register for guest r30/r31/r18. Every one of them must now work.
    for (int r : {18, 30, 31, 0, 1, 2}) {
        Case c = blank("reg_roundtrip_r" + std::to_string(r), g);
        c.ppc = {D(14, r, 0, 0x1234),            // li rX,0x1234
                 X(4, r, r, 444, 0),             // mr r4,rX   (or r4,rX,rX)
                 D(14, 5, r, 1),                 // addi r5,rX,1
                 BCLR(20, 0, 0)};                // blr
        v.push_back(c);
    }
    for (int i = 0; i < random_count; ++i) {
        Case c = blank("random_" + std::to_string(i), g);
        const int n = 1 + int(g.below(8));
        for (int k = 0; k < n; ++k) c.ppc.push_back(random_insn(g));
        c.ppc.push_back(random_ender(g));
        // Sometimes run the block away from address 0 to test pc-relative code.
        if (g.below(4) == 0) c.init.pc = 0x82000000ull + 4 * g.below(1000);
        v.push_back(c);
    }
    return v;
}

} // namespace cases
} // namespace rottr
