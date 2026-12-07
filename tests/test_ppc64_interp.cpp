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

// Lay big-endian instruction words out at guest address `origin`.
static void place(GuestMemory &mem, uint64_t origin, std::vector<uint32_t> words) {
    for (size_t i = 0; i < words.size(); ++i)
        mem.store(origin + uint64_t(i) * 4, 4, words[i]);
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
        std::vector<uint32_t> recw = {0x7c632839u};
        std::vector<IrInst> rec = ppc_lift_block(recw.data(), recw.size());
        CHECK(!arm64_emit_block(rec, code));
        code.clear();
        std::vector<uint32_t> updw = {0x84640008u};
        std::vector<IrInst> upd = ppc_lift_block(updw.data(), updw.size());
        CHECK(!arm64_emit_block(upd, code));
        code.clear();
        std::vector<uint32_t> plw = {0x80640008u};
        std::vector<IrInst> pl = ppc_lift_block(plw.data(), plw.size());
        CHECK(arm64_emit_block(pl, code)); // lwz is emitted (A7: big-endian load)
    }

    // ---- A6: branches, LR and CTR. Program words are llvm-mc encodings with
    // hand-computed displacements; the reference runner fetches block by block
    // from guest memory, so loops and calls really execute.
    {
        // li r3,0 ; li r4,5 ; mtctr r4 ; loop: addi r3,r3,1 ; bdnz loop ; blr
        // bdnz is BO=16 (decrement CTR, branch while CTR != 0), displacement -4.
        // Five iterations: r3 = 5, CTR = 0, steps = 3 + 5*2 + 1 = 14.
        GuestMemory m; m.resize(0x3000);
        place(m, 0x1000, {0x38600000u, 0x38800005u, 0x7c8903a6u,
                          0x38630001u, 0x4200FFFCu, 0x4e800020u});
        InterpState s; s.pc = 0x1000;
        InterpRun r = interp_run_mem(s, m, 0x1000);
        CHECK(r.halted);         // blr with LR = 0 ends the program
        CHECK(s.r[3] == 5);
        CHECK(s.ctr == 0);
        CHECK(r.steps == 14);
    }
    {
        // li r3,0 ; bl 0x2018 (LR = 0x2008) ; addi r3,r3,5 ; li r0,0 ;
        // mtlr r0 ; blr  |  callee at 0x2018: li r3,42 ; blr
        // r3 = 42 after the callee, 47 after the returning addi; steps = 8.
        GuestMemory m; m.resize(0x3000);
        place(m, 0x2000, {0x38600000u, 0x48000015u, 0x38630005u, 0x38000000u,
                          0x7c0803a6u, 0x4e800020u, 0x3860002Au, 0x4e800020u});
        InterpState s; s.pc = 0x2000;
        InterpRun r = interp_run_mem(s, m, 0x2000);
        CHECK(r.halted);
        CHECK(s.r[3] == 47);
        CHECK(s.lr == 0);        // mtlr r0 cleared the return address
        CHECK(r.steps == 8);     // li, bl, li, blr, addi, li, mtlr, blr
        // The bl really stored its return address.
        std::vector<uint32_t> blw = {0x48000015u};
        std::vector<IrInst> bl = ppc_lift_block(blw.data(), blw.size());
        CHECK(bl.size() == 1 && bl[0].op == IrOp::Branch && bl[0].link);
    }
    {
        // Unconditional forward b: li r3,1 ; b .+8 ; addi r3,r3,1 ; li r3,7 ;
        // blr. The addi at 0x2808 is skipped, so r3 = 7 in 4 instructions.
        GuestMemory m; m.resize(0x4000);
        place(m, 0x2800, {0x38600001u, 0x48000008u, 0x38630001u,
                          0x38600007u, 0x4e800020u});
        InterpState s; s.pc = 0x2800;
        InterpRun r = interp_run_mem(s, m, 0x2800);
        CHECK(r.halted);
        CHECK(s.r[3] == 7);
        CHECK(r.steps == 4); // li, b, li, blr
    }
    {
        // mflr r3 = 7c6802a6 reads LR; mtctr r4 = 7c8903a6 writes CTR.
        GuestMemory m; m.resize(64);
        InterpState s; s.lr = 0x1234;
        run_on(s, m, {0x7c6802a6u});
        CHECK(s.r[3] == 0x1234);
        InterpState s2; s2.r[4] = 7;
        run_on(s2, m, {0x7c8903a6u});
        CHECK(s2.ctr == 7);
    }
    {
        // bc on CR0: li r3,1 ; cmpwi r3,1 ; beq .+8 ; addi r3,r3,1 ; blr.
        // beq is BO=12, BI=2 (CR0.EQ): taken, so the addi is skipped (r3 = 1),
        // and steps = li, cmpwi, beq, blr = 4.
        GuestMemory m; m.resize(0x4000);
        place(m, 0x3000, {0x38600001u, 0x2C030001u, 0x41820008u,
                          0x38630001u, 0x4e800020u});
        InterpState s; s.pc = 0x3000;
        InterpRun r = interp_run_mem(s, m, 0x3000);
        CHECK(s.cr[0].eq == 1);
        CHECK(s.r[3] == 1);
        CHECK(r.steps == 4);
        // bne (40820008) is not taken here, so the addi runs: r3 = 2, 5 steps.
        GuestMemory m2; m2.resize(0x4000);
        place(m2, 0x3000, {0x38600001u, 0x2C030001u, 0x40820008u,
                           0x38630001u, 0x4e800020u});
        InterpState s2; s2.pc = 0x3000;
        InterpRun r2 = interp_run_mem(s2, m2, 0x3000);
        CHECK(s2.r[3] == 2);
        CHECK(r2.steps == 5);
    }
    {
        // bcctr 0x4e800420 jumps through CTR: li r4,0x3010 ; mtctr r4 ; bctr
        // lands on li r3,42 ; blr, so r3 = 42 and LR = 0 ends the program.
        GuestMemory m; m.resize(0x4000);
        place(m, 0x3010, {0x3860002Au, 0x4e800020u});
        place(m, 0x3020, {0x38803010u, 0x7c8903a6u, 0x4e800420u});
        InterpState s; s.pc = 0x3020;
        InterpRun r = interp_run_mem(s, m, 0x3010);
        CHECK(r.halted);
        CHECK(s.r[3] == 42);
        CHECK(r.steps == 5); // li, mtctr, bctr + li, blr
        // An indirect target is still refused by the emitter (no LR/CTR there).
        std::vector<uint32_t> cw = {0x4e800420u};
        std::vector<IrInst> ctv = ppc_lift_block(cw.data(), cw.size());
        CHECK(ctv.size() == 1 && ctv[0].op == IrOp::BranchReg && ctv[0].from_ctr);
        std::vector<uint32_t> code;
        CHECK(!arm64_emit_block(ctv, code));
    }
    // ---- B1 integer instructions: interpret checks ----
    // lwzx r3, [r4 + r5] : r4=0x100, r5=8, mem[0x108]=0xDEADBEEF -> r3=0xDEADBEEF
    {
        GuestMemory m; m.resize(0x1000);
        InterpState s; s.r[4] = 0x100; s.r[5] = 8;
        m.store(0x108, 4, 0xDEADBEEFu);
        run_on(s, m, {0x7C83282Eu}); // lwzx r3, r4, r5
        CHECK(s.r[3] == 0xDEADBEEFu);
    }
    // stwx r3, [r4 + r5] : r3=0x12345678, r4=0x200, r5=4 -> mem[0x204]=0x12345678
    {
        GuestMemory m; m.resize(0x1000);
        InterpState s; s.r[3] = 0x12345678u; s.r[4] = 0x200; s.r[5] = 4;
        run_on(s, m, {0x7C83292Eu}); // stwx r3, r4, r5
        CHECK(m.load(0x204, 4) == 0x12345678u);
    }
    // lbzx r3, [r4 + r5] : r4=0x300, r5=1, mem[0x301]=0xAB -> r3=0xAB
    {
        GuestMemory m; m.resize(0x1000);
        InterpState s; s.r[4] = 0x300; s.r[5] = 1;
        m.store(0x301, 1, 0xABu);
        run_on(s, m, {0x7C8328AEu}); // lbzx r3, r4, r5
        CHECK(s.r[3] == 0xABu);
    }
    // stbx r3, [r4 + r5] : r3=0xCD, r4=0x400, r5=2 -> mem[0x402]=0xCD
    {
        GuestMemory m; m.resize(0x1000);
        InterpState s; s.r[3] = 0xCDu; s.r[4] = 0x400; s.r[5] = 2;
        run_on(s, m, {0x7C8329AEu}); // stbx r3, r4, r5
        CHECK(m.load(0x402, 1) == 0xCDu);
    }
    // cntlzw r3, r4 : r4=0x40000000 -> r3=1 (one leading zero)
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0x40000000u;
        run_on(s, m, {0x7C830034u}); // cntlzw r3, r4
        CHECK(s.r[3] == 1u);
    }
    // cntlzw r3, r4 : r4=0 -> r3=32
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0;
        run_on(s, m, {0x7C830034u}); // cntlzw r3, r4
        CHECK(s.r[3] == 32u);
    }
    // slw r3, r4, r5 : r4=0x0000000F, r5=4 -> r3=0xF0
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0x0000000Fu; s.r[5] = 4;
        run_on(s, m, {0x7C832830u}); // slw r3, r4, r5
        CHECK(s.r[3] == 0xF0u);
    }
    // srw r3, r4, r5 : r4=0xF0000000, r5=4 -> r3=0x0F000000
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0xF0000000u; s.r[5] = 4;
        run_on(s, m, {0x7C832C30u}); // srw r3, r4, r5
        CHECK(s.r[3] == 0x0F000000u);
    }
    // extsb r3, r4 : r4=0xFFFFFF80 -> r3=0xFFFFFFFFFFFFFF80 (-128)
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0xFFFFFF80u;
        run_on(s, m, {0x7C830774u}); // extsb r3, r4
        CHECK(s.r[3] == 0xFFFFFFFFFFFFFF80ull);
    }
    // extsh r3, r4 : r4=0xFFFF8000 -> r3=0xFFFFFFFFFFFF8000 (-32768)
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 0xFFFF8000u;
        run_on(s, m, {0x7C830734u}); // extsh r3, r4
        CHECK(s.r[3] == 0xFFFFFFFFFFFF8000ull);
    }
    // divwu r3, r4, r5 : r4=10, r5=3 -> r3=3
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 10; s.r[5] = 3;
        run_on(s, m, {0x7C642B96u}); // divwu r3, r4, r5
        CHECK(s.r[3] == 3u);
    }
    // divwu r3, r4, r5 : r5=0 -> r3=0xFFFFFFFF (divide by zero)
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 10; s.r[5] = 0;
        run_on(s, m, {0x7C642B96u}); // divwu r3, r4, r5
        CHECK(s.r[3] == 0xFFFFFFFFull);
    }
    // mulli r3, r4, 100 : r4=7 -> r3=700
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 7;
        run_on(s, m, {0x1C640064u}); // mulli r3, r4, 100
        CHECK(s.r[3] == 700u);
    }
    // subfic r3, r4, 200 : r4=50 -> r3=150
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 50;
        run_on(s, m, {0x206400C8u}); // subfic r3, r4, 200
        CHECK(s.r[3] == 150u);
    }
    // subfe r3, r4, r5 with CA=0 : r4=5, r5=10 -> r3=10-5-1+0=4
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 5; s.r[5] = 10; s.xer.ca = 0;
        run_on(s, m, {0x7C642910u}); // subfe r3, r4, r5
        CHECK(s.r[3] == 4u);
    }
    // subfe r3, r4, r5 with CA=1 : r4=5, r5=10 -> r3=10-5-1+1=5
    {
        GuestMemory m; m.resize(16);
        InterpState s; s.r[4] = 5; s.r[5] = 10; s.xer.ca = 1;
        run_on(s, m, {0x7C642910u}); // subfe r3, r4, r5
        CHECK(s.r[3] == 5u);
    }
    // twi is not liftable: block ends before it
    {
        GuestMemory m; m.resize(0x2000);
        InterpState s; s.pc = 0x1000;
        place(m, 0x1000, {0x38600001u, 0x0C830032u}); // li r3,1 ; twi 4,r3,50
        InterpRun r = interp_run_mem(s, m, 0x1000);
        CHECK(r.steps == 1); // only li executed, twi ends the block
        CHECK(s.r[3] == 1u);
    }
}
TEST_MAIN("ppc64_interp")