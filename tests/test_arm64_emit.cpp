// Exact-encoding tests for the arm64 emitter (words verified with
// `llvm-mc -triple=aarch64 -show-encoding`). Behaviour is checked separately by
// test_arm64_exec (against the interpreter) and tools/arm64_unicorn_check.py.
#include "cpu_ppc64/arm64_emit.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

static IrInst op3(IrOp op, int rd, int ra, int rb) {
    IrInst ir; ir.op = op; ir.rd = rd; ir.ra = ra; ir.rb = rb; return ir;
}

static void run() {
    // li r3,1  ->  movz x9,#1 ; str x9,[x0,#24]   (guest r3 lives at ctx+24)
    {
        IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 1;
        std::vector<uint32_t> o;
        CHECK(arm64_emit_ir(ir, o));
        CHECK(o.size() == 2);
        CHECK(o[0] == 0xd2800029u);
        CHECK(o[1] == 0xf9000c09u);
    }
    // add r3,r4,r5 -> ldr x9,[x0,#32] ; ldr x10,[x0,#40] ; add x11,x9,x10 ; str x11,[x0,#24]
    {
        std::vector<uint32_t> o;
        CHECK(arm64_emit_ir(op3(IrOp::Add, 3, 4, 5), o));
        CHECK(o.size() == 4);
        CHECK(o[0] == 0xf9401009u);
        CHECK(o[1] == 0xf940140au);
        CHECK(o[2] == 0x8b0a012bu);
        CHECK(o[3] == 0xf9000c0bu);
    }
    // A7: guest r31 and r30 are plain memory slots (ctx+248 / ctx+240); no host
    // zero register, link register or platform register appears.
    {
        std::vector<uint32_t> o;
        CHECK(arm64_emit_ir(op3(IrOp::MovReg, 30, 31, 0), o)); // mr r30,r31
        CHECK(o.size() == 2);
        CHECK(o[0] == 0xf9407c09u); // ldr x9,[x0,#248]
        CHECK(o[1] == 0xf9007809u); // str x9,[x0,#240]
    }
    // A block that does not end in a branch falls through: pc = last pc + 4.
    {
        IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 1; ir.pc = 0;
        std::vector<uint32_t> o;
        CHECK(arm64_emit_block({ir}, o));
        CHECK(o.size() == 5);
        CHECK(o[2] == 0xd2800089u); // movz x9,#4
        CHECK(o[3] == 0xf9051c09u); // str x9,[x0,#2616] (ctx->pc)
        CHECK(o[4] == 0xd65f03c0u); // ret
    }
    // A plain blr: target from LR, no fall-through code after it.
    {
        IrInst ir; ir.op = IrOp::BranchReg; ir.bo = 20; ir.pc = 0;
        std::vector<uint32_t> o;
        CHECK(arm64_emit_block({ir}, o));
        CHECK(o.back() == 0xd65f03c0u);
        CHECK(o.size() == 5); // ldr lr; movz #3; bic; str pc; ret
    }
    // Unsupported IR is refused and leaves the output untouched.
    {
        IrInst ir; ir.op = IrOp::FArith;
        std::vector<uint32_t> o = {0x12345678u};
        CHECK(!arm64_emit_ir(ir, o));
        CHECK(o.size() == 1);
        std::vector<IrInst> blk = {op3(IrOp::Add, 3, 4, 5), ir};
        CHECK(!arm64_emit_block(blk, o));
        CHECK(o.size() == 1);
    }
    // A branch before the end of a block is refused (code after it is dead).
    {
        IrInst br; br.op = IrOp::Branch; br.imm = 8;
        std::vector<uint32_t> o;
        CHECK(!arm64_emit_block({br, op3(IrOp::Add, 3, 4, 5)}, o));
        CHECK(o.empty());
        CHECK(!arm64_emit_block({}, o));
    }
}
TEST_MAIN("arm64_emit")
