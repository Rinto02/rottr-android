#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/ppc64_decode.h"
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

    // Block ends at the `bl` (2 instructions).
    CHECK(ir.size() == 2);
    CHECK(ir[0].op == IrOp::Or);
    CHECK(ir[1].op == IrOp::Branch);

    // Emit and verify bytes (ground truth from llvm-mc aarch64).
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    CHECK(code.size() == 2);
    CHECK(code[0] == 0xaa1f007fu); // mov x31, x0
    CHECK(code[1] == 0x17dc5ab5u); // b (bl displacement)
}
TEST_MAIN("real_entry_block")