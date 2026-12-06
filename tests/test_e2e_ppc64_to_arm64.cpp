// End-to-end: PPC64 words -> decode -> lift -> (a) interpret, (b) emit arm64.
// Proves the whole static-recompilation front-to-back path is self-consistent.
#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

static void run() {
    // li r3,1 ; li r4,2 ; add r3,r3,r4 ; blr
    std::vector<uint32_t> ppc = {
        0x38600001u, 0x38800002u, 0x7c632214u, 0x4e800020u,
    };
    std::vector<IrInst> ir = ppc_lift_block(ppc.data(), ppc.size());
    CHECK(ir.size() == 4);

    // (a) Reference interpreter result.
    InterpState st;
    GuestMemory mem; mem.resize(0x1000);
    interp_run(st, mem, ir);
    CHECK(st.r[3] == 3);
    CHECK(st.halted);

    // (b) arm64 emission: 4 IR ops, but mov_imm(1) and mov_imm(2) are 1 word
    // each, add 1, br 1 => 4 words. Verify the exact bytes (ground truth).
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    CHECK(code.size() == 4);
    CHECK(code[0] == 0xd2800023u); // movz x3,1
    CHECK(code[1] == 0xd2800044u); // movz x4,2
    CHECK(code[2] == 0x8b040063u); // add x3,x3,x4
    CHECK(code[3] == 0xd61f03c0u); // br x30
}
TEST_MAIN("e2e_ppc64_to_arm64")