#include "cpu_ppc64/ppc64_lift.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

static void run() {
    // Block: li r3,1 ; li r4,2 ; add r3,r3,r4 ; blr
    // Words from llvm-mc (verified): 38600001 38800002 7c632214 4e800020
    std::vector<uint32_t> words = {
        0x38600001u, 0x38800002u, 0x7c632214u, 0x4e800020u,
    };
    std::vector<IrInst> ir = ppc_lift_block(words.data(), words.size());

    // Block should stop at blr (branch_link), so 4 instructions lifted.
    CHECK(ir.size() == 4);
    CHECK(ir[0].op == IrOp::MovImm && ir[0].rd == 3 && ir[0].imm == 1);
    CHECK(ir[1].op == IrOp::MovImm && ir[1].rd == 4 && ir[1].imm == 2);
    CHECK(ir[2].op == IrOp::Add && ir[2].rd == 3 && ir[2].ra == 3 && ir[2].rb == 4);
    // blr is a register-indirect branch: bclr with BO = 20 (no CR test, no CTR).
    CHECK(ir[3].op == IrOp::BranchReg && ir[3].bo == 20 && !ir[3].from_ctr);

    // A block ending in unconditional b stops early.
    std::vector<uint32_t> w2 = {0x38600001u, 0x48000008u, 0x38800002u};
    std::vector<IrInst> ir2 = ppc_lift_block(w2.data(), w2.size());
    CHECK(ir2.size() == 2);
    CHECK(ir2[1].op == IrOp::Branch && ir2[1].imm == 8);

    // lis builds imm<<16.
    PpcInsn lis = ppc_decode(0x3c600001u); // lis r3,1
    IrInst l = ppc_lift(lis, 0);
    CHECK(l.op == IrOp::MovImm && l.imm == 0x10000);

    // A word we cannot lift ends the block: nothing after it is emitted, and
    // no Unknown IR is produced for the emitter to choke on.
    // 0x0cc40000 is `twi 6, 4, 0` (undecoded); the real entry has one.
    std::vector<uint32_t> w3 = {0x38600001u, 0x0cc40000u, 0x38800002u};
    std::vector<IrInst> ir3 = ppc_lift_block(w3.data(), w3.size());
    CHECK(ir3.size() == 1);
    CHECK(ir3[0].op == IrOp::MovImm);
    for (const IrInst &i : ir3)
        CHECK(i.op != IrOp::Unknown);
}
TEST_MAIN("ppc64_lift")