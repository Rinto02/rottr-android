#include "cpu_ppc64/arm64_emit.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

// Each IR op is emitted and the resulting word(s) compared against ground-truth
// AArch64 encodings captured from:
//   llvm-mc -triple=aarch64-unknown-linux  (verified with llvm-objdump -d)
static void run() {
    std::vector<uint32_t> o;

    // mov_imm r3, 1 -> d2800023
    o.clear();
    { IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 1;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 1 && o[0] == 0xd2800023u);

    // mov_imm r3, 0x20001 -> movz + movk (d2800023 f2a00043 for imm 0x20001)
    o.clear();
    { IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 0x20001;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[0] == 0xd2800023u && o[1] == 0xf2a00043u);

    // add r3, r3, r4 -> 8b040063
    o.clear();
    { IrInst ir; ir.op = IrOp::Add; ir.rd = 3; ir.ra = 3; ir.rb = 4;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 1 && o[0] == 0x8b040063u);

    // subf: rd = rb - ra. Ground truth cb030083 = sub x3, x4, x3 (rd3, rb4, ra3)
    o.clear();
    { IrInst ir; ir.op = IrOp::SubFrom; ir.rd = 3; ir.ra = 3; ir.rb = 4;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xcb030083u);

    // mov r5, r6 -> orr x5, xzr, x6 = aa0603e5
    o.clear();
    { IrInst ir; ir.op = IrOp::MovReg; ir.rd = 5; ir.ra = 6;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xaa0603e5u);

    // eor r5,r6,r7 -> ca0700c5
    o.clear();
    { IrInst ir; ir.op = IrOp::Xor; ir.rd = 5; ir.ra = 6; ir.rb = 7;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xca0700c5u);

    // and r5,r6,r7 -> 8a0700c5
    o.clear();
    { IrInst ir; ir.op = IrOp::And; ir.rd = 5; ir.ra = 6; ir.rb = 7;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x8a0700c5u);

    // mul r5,r6,r7 -> 9b077cc5
    o.clear();
    { IrInst ir; ir.op = IrOp::Mul; ir.rd = 5; ir.ra = 6; ir.rb = 7;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x9b077cc5u);

    // cmp r6, 5 -> f10014df
    o.clear();
    { IrInst ir; ir.op = IrOp::CmpImm; ir.ra = 6; ir.imm = 5;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xf10014dfu);

    // ldr r7, [r5, #8] -> f94004a7
    o.clear();
    { IrInst ir; ir.op = IrOp::Load; ir.rd = 7; ir.ra = 5; ir.imm = 8;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xf94004a7u);

    // str r7, [r5, #8] -> f90004a7
    o.clear();
    { IrInst ir; ir.op = IrOp::Store; ir.rd = 7; ir.ra = 5; ir.imm = 8;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xf90004a7u);

    // blr (bclr with BO=20) -> br x30 = d61f03c0
    o.clear();
    { IrInst ir; ir.op = IrOp::BranchReg; ir.bo = 20;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xd61f03c0u);

    // A linked/indirect branch is refused: the emitter has no guest LR.
    o.clear();
    { IrInst ir; ir.op = IrOp::Branch; ir.imm = 8; ir.link = true;
      CHECK(!arm64_emit_ir(ir, o)); }
    o.clear();
    { IrInst ir; ir.op = IrOp::BranchReg; ir.bo = 20; ir.from_ctr = true;
      CHECK(!arm64_emit_ir(ir, o)); }

    // nop -> d503201f
    o.clear();
    { IrInst ir; ir.op = IrOp::Nop;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xd503201fu);

    // Unsupported (conditional branch) returns false.
    o.clear();
    { IrInst ir; ir.op = IrOp::BranchCond;
      CHECK(!arm64_emit_ir(ir, o)); }

    // Sized load/store (ground truth from llvm-mc aarch64):
    // ldrb w7,[x5,#1] = 394004a7 ; ldrh w7,[x5,#2] = 794004a7
    // strb w7,[x5,#1] = 390004a7 ; strh w7,[x5,#2] = 790004a7
    o.clear();
    { IrInst ir; ir.op = IrOp::Load8; ir.rd = 7; ir.ra = 5; ir.imm = 1;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x394004a7u);
    o.clear();
    { IrInst ir; ir.op = IrOp::Load16; ir.rd = 7; ir.ra = 5; ir.imm = 2;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x794004a7u);
    o.clear();
    { IrInst ir; ir.op = IrOp::Store8; ir.rd = 7; ir.ra = 5; ir.imm = 1;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x390004a7u);
    o.clear();
    { IrInst ir; ir.op = IrOp::Store16; ir.rd = 7; ir.ra = 5; ir.imm = 2;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x790004a7u);

    // ror/asr/sxtw/cmp-reg/and (ground truth from llvm-mc aarch64)
    o.clear();
    { IrInst ir; ir.op = IrOp::Srawi; ir.rd = 3; ir.ra = 4; ir.sh = 3;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x9343fc83u);
    o.clear();
    { IrInst ir; ir.op = IrOp::Extsw; ir.rd = 3; ir.ra = 4;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0x93407c83u);
    o.clear();
    { IrInst ir; ir.op = IrOp::CmpReg; ir.ra = 5; ir.rb = 6;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[0] == 0xeb0600bfu);
    o.clear();
    { IrInst ir; ir.op = IrOp::RotMask; ir.rd = 3; ir.ra = 4; ir.sh = 4; ir.mb = 0; ir.me = 31;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[0] == 0x93c41083u && o[1] == 0x92407c63u);
}
TEST_MAIN("arm64_emit")