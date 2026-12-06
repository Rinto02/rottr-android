#include "cpu_ppc64/ppc64_interp.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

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
}
TEST_MAIN("ppc64_interp")