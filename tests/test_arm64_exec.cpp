// Run emitted arm64 for real and compare against the reference interpreter.
#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/arm64_exec.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "test_common.h"

#include <cstdio>
#include <vector>

using namespace rottr;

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
    InterpState st;
    GuestMemory mem; mem.resize(0x1000);
    interp_run(st, mem, ir);

    // Emit and execute for real; results land in regs.x[3], regs.x[4].
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    Arm64Regs regs;
    CHECK(arm64_execute(code, regs));

    CHECK(st.r[3] == 3);
    CHECK(regs.x[3] == 3);
    CHECK(regs.x[4] == 2);

    // 0x7cc53a78 is `xor r5,r6,r7` (llvm-mc: xor 5, 6, 7); blr.
    // seed r6=0x0F, r7=0x33 -> r5 = 0x3C
    std::vector<uint32_t> ppc2 = {0x7cc53a78u, 0x4e800020u};
    std::vector<IrInst> ir2 = ppc_lift_block(ppc2.data(), ppc2.size());
    std::vector<uint32_t> code2;
    CHECK(arm64_emit_block(ir2, code2));
    Arm64Regs regs2;
    regs2.x[6] = 0x0F;
    regs2.x[7] = 0x33;
    CHECK(arm64_execute(code2, regs2));
    CHECK(regs2.x[5] == 0x3C);
}
TEST_MAIN("arm64_exec")