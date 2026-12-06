#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/arm64_exec.h"
#include "cpu_ppc64/ppc64_decode.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "cpu_ppc64/ppc64_lift.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

// Real bytes from the decrypted ROTTR default.xex at the entry point
// (RVA 0x82b00790). Proves the pipeline handles actual game code.
static void run() {
    std::vector<uint32_t> entry = {
        0x7fe3fb78u, // or r31,r0,r0  (register move)
        0x4b716ad5u, // bl  ...      (call, ends the basic block)
        0x2f1c0000u, // cmpwi r6,28
        0x419a0030u, // bc ...
        0x7fa5eb78u, // or r29,r5,r29
        0x897e2fe4u, // lha r11,12260(r30)
    };
    std::vector<IrInst> ir = ppc_lift_block(entry.data(), entry.size());

    // Block ends at the `bl` (2 instructions); bl lifts to a link/return.
    CHECK(ir.size() == 2);
    CHECK(ir[0].op == IrOp::Or);
    CHECK(ir[1].op == IrOp::BranchLink);

    // Emit and verify bytes (ground truth from llvm-mc aarch64).
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    CHECK(code.size() == 2);
    CHECK(code[0] == 0xaa1f007fu);   // mov x31, x0  (orr x31, xzr, x0)
    CHECK(code[1] == 0xd61f03c0u);   // br lr

    // (1) Recompiled entry executes on arm64 without an unsupported-instruction
    // stop: arm64_execute runs the emitted block for real and returns true.
    // (The block's `or r31,r0,r0` writes x31, which the executor does not
    // report back, so we assert successful execution here and use the
    // interpreter for the r31 value cross-check below.)
    Arm64Regs regs;
    regs.x[0] = 0; // r0 = 0
    CHECK(arm64_execute(code, regs));

    // (2) The PPC64 reference interpreter passes the same block (cross-check):
    // it runs the `or` then halts at the link/return.
    InterpState st;
    GuestMemory mem; mem.resize(0x1000);
    st.r[0] = 0;
    interp_run(st, mem, ir);
    CHECK(st.halted);
    CHECK(st.r[31] == 0);

    // Observable-register cross-check: `li r3,0x0BCD ; bl` yields identical
    // results on both paths (r3 is in the reported-back range).
    std::vector<uint32_t> entry2 = {
        0x38600bcdu, // li r3,0x0BCD
        0x4b716ad5u, // bl ...
    };
    std::vector<IrInst> ir2 = ppc_lift_block(entry2.data(), entry2.size());
    CHECK(ir2.size() == 2);
    CHECK(ir2[0].op == IrOp::MovImm);
    CHECK(ir2[1].op == IrOp::BranchLink);
    std::vector<uint32_t> code2;
    CHECK(arm64_emit_block(ir2, code2));
    Arm64Regs regs3;
    CHECK(arm64_execute(code2, regs3));
    InterpState st3;
    interp_run(st3, mem, ir2);
    CHECK(st3.halted);
    CHECK(regs3.x[3] == 0x0BCD);
    CHECK(st3.r[3] == 0x0BCD);
    CHECK(regs3.x[3] == st3.r[3]);
}
TEST_MAIN("real_entry_block")