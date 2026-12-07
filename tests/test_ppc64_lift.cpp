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

    // ---- B1 integer instructions: lift checks ----
    // lwzx r3, r4, r5 -> Load32X(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C83282Eu);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::Load32X);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // stwx r3, r4, r5 -> Store32X(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C83292Eu);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::Store32X);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // lbzx r3, r4, r5 -> Load8X(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C8328AEu);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::Load8X);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // stbx r3, r4, r5 -> Store8X(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C8329AEu);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::Store8X);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // cntlzw r3, r4 -> ClzW(rd=3, ra=4)
    {
        PpcInsn in = ppc_decode(0x7C830034u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::ClzW);
        CHECK(ir.rd == 3 && ir.ra == 4);
    }
    // slw r3, r4, r5 -> ShlW(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C832830u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::ShlW);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // srw r3, r4, r5 -> ShrW(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C832C30u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::ShrW);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // extsb r3, r4 -> ExtSb(rd=3, ra=4)
    {
        PpcInsn in = ppc_decode(0x7C830774u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::ExtSb);
        CHECK(ir.rd == 3 && ir.ra == 4);
    }
    // extsh r3, r4 -> ExtSh(rd=3, ra=4)
    {
        PpcInsn in = ppc_decode(0x7C830734u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::ExtSh);
        CHECK(ir.rd == 3 && ir.ra == 4);
    }
    // divwu r3, r4, r5 -> DivU(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C642B96u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::DivU);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // subfe r3, r4, r5 -> SubfeCarry(rd=3, ra=4, rb=5)
    {
        PpcInsn in = ppc_decode(0x7C642910u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::SubfeCarry);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.rb == 5);
    }
    // mulli r3, r4, 100 -> MulImm(rd=3, ra=4, imm=100)
    {
        PpcInsn in = ppc_decode(0x1C640064u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::MulImm);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.imm == 100);
    }
    // subfic r3, r4, 200 -> SubFromImm(rd=3, ra=4, imm=200)
    {
        PpcInsn in = ppc_decode(0x206400C8u);
        IrInst ir = ppc_lift(in, 0);
        CHECK(ir.op == IrOp::SubFromImm);
        CHECK(ir.rd == 3 && ir.ra == 4 && ir.imm == 200);
    }
    // twi is not liftable (trap): ends the block
    {
        std::vector<uint32_t> w4 = {0x38600001u, 0x0C830032u, 0x38800002u};
        std::vector<IrInst> ir4 = ppc_lift_block(w4.data(), w4.size());
        CHECK(ir4.size() == 1); // stops at twi
        CHECK(ir4[0].op == IrOp::MovImm);
    }
}
TEST_MAIN("ppc64_lift")