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
}
TEST_MAIN("ppc64_interp")