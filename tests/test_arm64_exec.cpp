// Run emitted arm64 for real and compare against the reference interpreter.
//
// Since A7 the emitted code keeps every guest register in PpcContext memory, so
// both engines start from the same guest state and their results must agree.
#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/arm64_exec.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "test_common.h"

#include <cstdio>
#include <vector>

using namespace rottr;

// Guest state for the interpreter, copied out of a PpcContext.
static InterpState as_interp(const PpcContext &c) {
    InterpState st;
    for (int i = 0; i < 32; ++i)
        st.r[i] = c.r[i];
    st.pc = c.pc;
    st.lr = c.lr;
    st.ctr = c.ctr;
    st.xer = c.xer;
    for (int i = 0; i < 8; ++i)
        st.cr[i] = c.cr[i];
    return st;
}

static void run() {
#if !defined(__aarch64__)
    // The emitted AArch64 can only run on an aarch64 host (phone, Termux).
    std::puts("SKIP: arm64_exec needs an aarch64 host");
    return;
#endif
    // li r3,1 ; li r4,2 ; add r3,r3,r4 ; blr
    std::vector<uint32_t> ppc = {
        0x38600001u, 0x38800002u, 0x7c632214u, 0x4e800020u,
    };
    std::vector<IrInst> ir = ppc_lift_block(ppc.data(), ppc.size());

    // Reference interpreter.
    PpcContext start;
    InterpState st = as_interp(start);
    GuestMemory mem; mem.resize(0x1000);
    interp_run(st, mem, ir);

    // Emit and execute for real, from the same guest state.
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    PpcContext ctx;
    CHECK(arm64_execute(code, ctx));

    CHECK(st.r[3] == 3);
    CHECK(ctx.r[3] == st.r[3]);
    CHECK(ctx.r[4] == st.r[4]);
    CHECK(ctx.r[4] == 2);

    // 0x7cc53a78 is `xor r5,r6,r7` (llvm-mc: xor 5, 6, 7); blr.
    // seed r6=0x0F, r7=0x33 -> r5 = 0x3C
    std::vector<uint32_t> ppc2 = {0x7cc53a78u, 0x4e800020u};
    std::vector<IrInst> ir2 = ppc_lift_block(ppc2.data(), ppc2.size());
    std::vector<uint32_t> code2;
    CHECK(arm64_emit_block(ir2, code2));
    PpcContext ctx2;
    ctx2.r[6] = 0x0F;
    ctx2.r[7] = 0x33;
    CHECK(arm64_execute(code2, ctx2));
    InterpState st2 = as_interp(PpcContext{});
    st2.r[6] = 0x0F;
    st2.r[7] = 0x33;
    interp_run(st2, mem, ir2);
    CHECK(ctx2.r[5] == 0x3C);
    CHECK(ctx2.r[5] == st2.r[5]);

    // A7 regression: guest r30 and r31 are ordinary registers. Before A7 the
    // emitter mapped r30 to x30, so the value in a `blr`'s return path or in
    // x30 could clobber it.
    //   li r30,7 ; li r31,9 ; li r3,1 ; add r5,r30,r3 ; add r6,r31,r31 ; blr
    std::vector<uint32_t> ppc3 = {
        0x3bc00007u, 0x3be00009u, 0x38600001u,
        0x7cbe1a14u, 0x7cdffa14u, 0x4e800020u,
    };
    std::vector<IrInst> ir3 = ppc_lift_block(ppc3.data(), ppc3.size());
    std::vector<uint32_t> code3;
    CHECK(arm64_emit_block(ir3, code3));
    PpcContext ctx3;
    CHECK(arm64_execute(code3, ctx3));
    InterpState st3 = as_interp(PpcContext{});
    interp_run(st3, mem, ir3);
    CHECK(ctx3.r[30] == 7 && st3.r[30] == 7);
    CHECK(ctx3.r[31] == 9 && st3.r[31] == 9);
    CHECK(ctx3.r[5] == 8 && st3.r[5] == 8);
    CHECK(ctx3.r[6] == 18 && st3.r[6] == 18);

    // Big-endian memory: stw r3,8(r4) ; lwz r5,8(r4) ; blr, with r3 preloaded
    // with 0x11223344. The 4 bytes must read back 11 22 33 44 in guest order.
    std::vector<uint32_t> ppc4 = {
        0x90640008u, 0x80a40008u, 0x4e800020u,
    };
    std::vector<IrInst> ir4 = ppc_lift_block(ppc4.data(), ppc4.size());
    std::vector<uint32_t> code4;
    CHECK(arm64_emit_block(ir4, code4));

    // The interpreter addresses guest memory by offset; emitted code uses the
    // address as a host pointer, so give the block the buffer's real address.
    GuestMemory m4; m4.resize(0x200);
    InterpState st4 = as_interp(PpcContext{});
    st4.r[3] = 0x11223344u;
    st4.r[4] = 0x100;
    interp_run(st4, m4, ir4);
    CHECK(st4.r[5] == 0x11223344u);
    CHECK(m4.bytes[0x108] == 0x11 && m4.bytes[0x109] == 0x22 &&
          m4.bytes[0x10A] == 0x33 && m4.bytes[0x10B] == 0x44);

    PpcContext ctx4;
    ctx4.r[3] = 0x11223344u;
    ctx4.r[4] = uint64_t(reinterpret_cast<uintptr_t>(m4.bytes.data())) + 0x100;
    CHECK(arm64_execute(code4, ctx4));
    CHECK(ctx4.r[5] == st4.r[5]);
    CHECK(m4.bytes[0x108] == 0x11 && m4.bytes[0x109] == 0x22 &&
          m4.bytes[0x10A] == 0x33 && m4.bytes[0x10B] == 0x44);

    // blr really returns to the host: a block ending in blr must not fall
    // through into anything else (the executor strips the final ret only).
    CHECK(!code4.empty() && code4.back() == 0xD65F03C0u);
}
TEST_MAIN("arm64_exec")
