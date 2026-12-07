#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

// Decode + lift + interpret a small block on an existing guest state.
static void run_on(InterpState &st, GuestMemory &mem, std::vector<uint32_t> words) {
    std::vector<IrInst> ir = ppc_lift_block(words.data(), words.size());
    interp_run(st, mem, ir);
}

static void run() {
    // li r3,1 ; li r4,2 ; add r3,r3,r4 ; blr  (same block as lifter test)
    std::vector<uint32_t> words = {
        0x38600001u, 0x38800002u, 0x7c632214u, 0x4e800020u,
    };
    std::vector<IrInst> ir = ppc_lift_block(words.data(), words.size());

    InterpState st;
    GuestMemory mem;
    mem.resize(0x1000);
    interp_run(st, mem, ir);

    CHECK(st.r[3] == 3); // 1 + 2
    CHECK(st.r[4] == 2);
    CHECK(st.halted); // blr halted

    // Load/store round-trip via IR.
    InterpState st2;
    GuestMemory mem2;
    mem2.resize(0x1000);
    st2.r[5] = 0x100;  // base
    st2.r[6] = 0xABCD; // value
    IrInst store; store.op = IrOp::Store; store.rd = 6; store.ra = 5; store.imm = 8;
    IrInst load;  load.op = IrOp::Load;  load.rd = 7; load.ra = 5; load.imm = 8;
    CHECK(interp_step(st2, mem2, store));
    CHECK(interp_step(st2, mem2, load));
    CHECK(st2.r[7] == 0xABCD);
    CHECK(mem2.load(0x108, 8) == 0xABCD);

    // subf: rd = rb - ra
    InterpState st3;
    GuestMemory mem3; mem3.resize(16);
    st3.r[1] = 10; st3.r[2] = 3;
    IrInst subf; subf.op = IrOp::SubFrom; subf.rd = 3; subf.ra = 1; subf.rb = 2;
    CHECK(interp_step(st3, mem3, subf));
    CHECK(st3.r[3] == uint64_t(3 - 10)); // wraps as unsigned

    // rlwinm r3,r4,4,0,31 (rotlwi r3,r4,4) : r4=0x80000000 -> rotl 4 = 0x00000008
    InterpState st4; GuestMemory mem4; mem4.resize(16);
    st4.r[4] = 0x80000000u;
    IrInst rot; rot.op = IrOp::RotMask; rot.rd = 3; rot.ra = 4; rot.sh = 4; rot.mb = 0; rot.me = 31;
    CHECK(interp_step(st4, mem4, rot));
    CHECK(st4.r[3] == 0x00000008u);

    // extsw r3, r4 : r4=0x80000080 (bit31 set) -> r3 = 0xFFFFFFFF80000080
    InterpState st5; GuestMemory mem5; mem5.resize(16);
    st5.r[4] = 0x80000080u;
    IrInst ex; ex.op = IrOp::Extsw; ex.rd = 3; ex.ra = 4;
    CHECK(interp_step(st5, mem5, ex));
    CHECK(st5.r[3] == 0xFFFFFFFF80000080ull);

    // srawi r3, r4, 3 : r4 = 0xFFFFFFF0 (-16) >> 3 = -2
    InterpState st6; GuestMemory mem6; mem6.resize(16);
    st6.r[4] = 0xFFFFFFF0u;
    IrInst sr; sr.op = IrOp::Srawi; sr.rd = 3; sr.ra = 4; sr.sh = 3;
    CHECK(interp_step(st6, mem6, sr));
    CHECK(st6.r[3] == 0xFFFFFFFFFFFFFFFEull);

    // FPU: fadd 0,1,2 (1.5 + 2.5 = 4.0), fdiv 3,4,5 (7.0/2.0=3.5)
    InterpState st7; GuestMemory mem7; mem7.resize(16);
    st7.f[1] = 1.5; st7.f[2] = 2.5;
    IrInst fa; fa.op = IrOp::FArith; fa.rd = 0; fa.ra = 1; fa.rb = 2; fa.imm = 0;
    CHECK(interp_step(st7, mem7, fa));
    CHECK(st7.f[0] == 4.0);
    st7.f[4] = 7.0; st7.f[5] = 2.0;
    IrInst fd; fd.op = IrOp::FArith; fd.rd = 3; fd.ra = 4; fd.rb = 5; fd.imm = 3;
    CHECK(interp_step(st7, mem7, fd));
    CHECK(st7.f[3] == 3.5);

    // fmr 6,7 ; fneg 8,9 ; fabs 10,11
    st7.f[7] = 5.0; st7.f[9] = -3.0; st7.f[11] = -8.0;
    IrInst mr; mr.op = IrOp::FUnary; mr.rd = 6; mr.ra = 7; mr.imm = 0;
    IrInst ng; ng.op = IrOp::FUnary; ng.rd = 8; ng.ra = 9; ng.imm = 1;
    IrInst ab; ab.op = IrOp::FUnary; ab.rd = 10; ab.ra = 11; ab.imm = 2;
    CHECK(interp_step(st7, mem7, mr));
    CHECK(interp_step(st7, mem7, ng));
    CHECK(interp_step(st7, mem7, ab));
    CHECK(st7.f[6] == 5.0);
    CHECK(st7.f[8] == 3.0);
    CHECK(st7.f[10] == 8.0);

    // ---- A5: load/store widths, sign extension, update forms, record bit,
    // carry and compares. Every encoding below was produced by
    // `llvm-mc -triple=powerpc64 -show-encoding`; expected values are hand-
    // computed in the comments.
    {
        // lwz r3,8(r4) = 80640008. mem[0x108..0x10b] = F1 23 45 67 and the next
        // byte is 0xAA: a 4-byte load must give 0x00000000F1234567, not the
        // 0xF1234567AA000000 an 8-byte read would produce.
        GuestMemory m; m.resize(0x1000);
        m.store(0x108, 4, 0xF1234567u);
        m.store(0x10C, 1, 0xAA);
        InterpState s; s.r[4] = 0x100;
        PpcInsn in = ppc_decode(0x80640008u);
        CHECK(in.op == PpcOp::Lwz);
        IrInst l = ppc_lift(in, 0);
        CHECK(l.op == IrOp::Load32 && !l.update && l.imm == 8 && l.ra == 4);
        run_on(s, m, {0x80640008u});
        CHECK(s.r[3] == 0x00000000F1234567ull);
        CHECK(s.r[4] == 0x100); // no update write-back on plain lwz
    }
    {
        // lha r3,8(r4) = A8640008. mem[0x108..0x109] = FF FE = -2 -> sign-extended
        // to 0xFFFFFFFFFFFFFFFE (zero-extending lhz would give 0xFFFE).
        GuestMemory m; m.resize(0x1000);
        m.store(0x108, 2, 0xFFFEu);
        InterpState s; s.r[4] = 0x100;
        IrInst l = ppc_lift(ppc_decode(0xA8640008u), 0);
        CHECK(l.op == IrOp::Load16S);
        run_on(s, m, {0xA8640008u});
        CHECK(s.r[3] == 0xFFFFFFFFFFFFFFFEull);
        // lhz r3,8(r4) = A0640008 stays zero-extended.
        InterpState s2; s2.r[4] = 0x100;
        run_on(s2, m, {0xA0640008u});
        CHECK(s2.r[3] == 0x000000000000FFFEull);
    }
    {
        // lwzu r3,8(r4) = 84640008: loads the word and writes 0x108 into r4.
        GuestMemory m; m.resize(0x1000);
        m.store(0x108, 4, 0xDEADBEEFu);
        InterpState s; s.r[4] = 0x100;
        IrInst l = ppc_lift(ppc_decode(0x84640008u), 0);
        CHECK(l.op == IrOp::Load32 && l.update);
        run_on(s, m, {0x84640008u});
        CHECK(s.r[3] == 0xDEADBEEFull);
        CHECK(s.r[4] == 0x108);
        // lhau r3,8(r4) = AC640008: sign-extends 0x8000 to 0xFFFFFFFFFFFF8000.
        GuestMemory m2; m2.resize(0x1000);
        m2.store(0x108, 2, 0x8000u);
        InterpState s2; s2.r[4] = 0x100;
        run_on(s2, m2, {0xAC640008u});
        CHECK(s2.r[3] == 0xFFFFFFFFFFFF8000ull);
        CHECK(s2.r[4] == 0x108);
    }
    {
        // stwu r3,8(r4) = 94640008: stores the low 4 bytes (55667788) and
        // updates r4 to 0x108; the byte at 0x10c must stay untouched.
        GuestMemory m; m.resize(0x1000);
        InterpState s; s.r[3] = 0x1122334455667788ull; s.r[4] = 0x100;
        IrInst st = ppc_lift(ppc_decode(0x94640008u), 0);
        CHECK(st.op == IrOp::Store32 && st.update);
        run_on(s, m, {0x94640008u});
        CHECK(m.load(0x108, 4) == 0x55667788u);
        CHECK(m.load(0x10C, 1) == 0);
        CHECK(s.r[4] == 0x108);
    }
    {
        // addic r3,r4,1 = 30640001 with r4 = 0xFFFFFFFFFFFFFFFF: 0xFFFF...FF + 1
        // wraps to 0 and the unsigned carry out is 1. With r4 = 0x10 there is
        // no carry. (A negative immediate such as -1 carries only when it
        // wraps: 0 + 0xFFFF...FF has no carry out, as on hardware.)
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0xFFFFFFFFFFFFFFFFull;
        run_on(s, m, {0x30640001u});
        CHECK(s.r[3] == 0);
        CHECK(s.xer.ca == 1);
        // addic r3,r4,1 = 30640001 with r4=0x10 -> r3=0x11 and no carry.
        InterpState s2; s2.r[4] = 0x10;
        run_on(s2, m, {0x30640001u});
        CHECK(s2.r[3] == 0x11);
        CHECK(s2.xer.ca == 0);
        // The immediate is signed: addic r3,r4,-1 = 3064FFFF with r4 = 0 adds
        // 0xFFFFFFFFFFFFFFFF -> r3 = -1 with no carry out.
        InterpState s3; s3.r[4] = 0;
        IrInst neg = ppc_lift(ppc_decode(0x3064FFFFu), 0);
        CHECK(neg.imm == -1);
        run_on(s3, m, {0x3064FFFFu});
        CHECK(s3.r[3] == 0xFFFFFFFFFFFFFFFFull);
        CHECK(s3.xer.ca == 0);
        // addic. r3,r4,1 = 34640001 with r4 = -1 -> result 0, so CR0.EQ is set.
        InterpState s4; s4.r[4] = 0xFFFFFFFFFFFFFFFFull;
        IrInst a = ppc_lift(ppc_decode(0x34640001u), 0);
        CHECK(a.op == IrOp::AddCarry && a.rc);
        run_on(s4, m, {0x34640001u});
        CHECK(s4.r[3] == 0);
        CHECK(s4.cr[0].eq == 1 && s4.cr[0].lt == 0 && s4.cr[0].gt == 0);
    }
    {
        // subfc r3,r4,r5 = 7c642810: r3 = r5 - r4 with the carry out of
        // ~r4 + r5 + 1, which is 1 only when r5 >= r4 (unsigned).
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 3; s.r[5] = 2;
        run_on(s, m, {0x7c642810u});
        CHECK(s.r[3] == 0xFFFFFFFFFFFFFFFFull); // 2 - 3 = -1
        CHECK(s.xer.ca == 0);                   // 2 < 3 -> no borrow-carry
        InterpState s2; s2.r[4] = 3; s2.r[5] = 5;
        run_on(s2, m, {0x7c642810u});
        CHECK(s2.r[3] == 2);
        CHECK(s2.xer.ca == 1);
    }
    {
        // cmpw 0,r3,r4 = 7c032000: signed 32-bit compare into CR0.
        GuestMemory m; m.resize(16);
        InterpState s; s.r[3] = 1; s.r[4] = 2;
        run_on(s, m, {0x7c032000u});
        CHECK(s.cr[0].lt == 1 && s.cr[0].gt == 0 && s.cr[0].eq == 0);
        InterpState s2; s2.r[3] = 3; s2.r[4] = 2;
        run_on(s2, m, {0x7c032000u});
        CHECK(s2.cr[0].gt == 1 && s2.cr[0].lt == 0 && s2.cr[0].eq == 0);
        InterpState s3; s3.r[3] = 5; s3.r[4] = 5;
        run_on(s3, m, {0x7c032000u});
        CHECK(s3.cr[0].eq == 1 && s3.cr[0].lt == 0 && s3.cr[0].gt == 0);
        // cmplw 0,r3,r4 = 7c032040 is unsigned: 0xFFFFFFFF (-1) > 1, while the
        // signed cmpw above would say less-than. Both look at 32 bits only.
        InterpState s4; s4.r[3] = 0xFFFFFFFFFFFFFFFFull; s4.r[4] = 1;
        run_on(s4, m, {0x7c032040u});
        CHECK(s4.cr[0].gt == 1 && s4.cr[0].lt == 0);
        InterpState s5; s5.r[3] = 0xFFFFFFFFFFFFFFFFull; s5.r[4] = 1;
        run_on(s5, m, {0x7c032000u});
        CHECK(s5.cr[0].lt == 1);
        // cmpd 0,r3,r4 = 7c232000 (L=1) compares all 64 bits: same registers
        // give greater-than for r3 = 0x0000000100000000.
        InterpState s6; s6.r[3] = 0x0000000100000000ull; s6.r[4] = 1;
        run_on(s6, m, {0x7c232000u});
        CHECK(s6.cr[0].gt == 1);
        InterpState s7; s7.r[3] = 0x0000000100000000ull; s7.r[4] = 1;
        run_on(s7, m, {0x7c032000u});
        CHECK(s7.cr[0].lt == 1); // low 32 bits are 0 < 1
    }
    {
        // cmpwi 2,r3,7 = 2d030007 writes CR2 and leaves CR0 alone.
        GuestMemory m; m.resize(16);
        InterpState s; s.r[3] = 7;
        s.cr[0].lt = 1;
        run_on(s, m, {0x2d030007u});
        CHECK(s.cr[2].eq == 1 && s.cr[2].lt == 0 && s.cr[2].gt == 0);
        CHECK(s.cr[0].lt == 1);
        // cmplwi 3,r3,9 = 29830009: 0xFFFFFFFF > 9 unsigned -> CR3.GT.
        InterpState s2; s2.r[3] = 0xFFFFFFFFu;
        run_on(s2, m, {0x29830009u});
        CHECK(s2.cr[3].gt == 1 && s2.cr[3].lt == 0);
        // cmpwi 2,r3,-1 (2d03FFFF) with r3 = -1 is equal, not less-than.
        InterpState s3; s3.r[3] = 0xFFFFFFFFFFFFFFFFull;
        run_on(s3, m, {0x2d03FFFFu});
        CHECK(s3.cr[2].eq == 1);
    }
    {
        // andi. r5,r3,0x10 = 70650010 always records: r3=0x30 -> r5=0x10, CR0.GT.
        GuestMemory m; m.resize(16);
        InterpState s; s.r[3] = 0x30;
        IrInst a = ppc_lift(ppc_decode(0x70650010u), 0);
        CHECK(a.op == IrOp::AndImm && a.rc);
        run_on(s, m, {0x70650010u});
        CHECK(s.r[5] == 0x10);
        CHECK(s.cr[0].gt == 1 && s.cr[0].eq == 0);
        // and. r3,r3,r4 = 7c632839: result 0 -> CR0.EQ.
        InterpState s2; s2.r[3] = 0; s2.r[4] = 0xF;
        run_on(s2, m, {0x7c632839u});
        CHECK(s2.r[3] == 0);
        CHECK(s2.cr[0].eq == 1);
    }
    {
        // The arm64 emitter does not model CR updates or update forms yet, so
        // it must refuse those instructions instead of emitting wrong code.
        std::vector<uint32_t> code;
        std::vector<IrInst> rec = ppc_lift_block((uint32_t[]){0x7c632839u}, 1);
        CHECK(!arm64_emit_block(rec, code));
        code.clear();
        std::vector<IrInst> upd = ppc_lift_block((uint32_t[]){0x84640008u}, 1);
        CHECK(!arm64_emit_block(upd, code));
        code.clear();
        std::vector<IrInst> pl = ppc_lift_block((uint32_t[]){0x80640008u}, 1);
        CHECK(!arm64_emit_block(pl, code)); // Load32 has no encoding yet
    }
}
TEST_MAIN("ppc64_interp")