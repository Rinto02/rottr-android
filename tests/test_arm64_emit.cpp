#include "cpu_ppc64/arm64_emit.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

// Since A7 emitted code works on PpcContext in memory: guest registers are
// loaded into the scratch registers x9..x11 and stored back, never kept in host
// registers. Every expected word below is ground truth captured from
//   llvm-mc -triple=aarch64 -show-encoding
// for the equivalent AArch64 instructions, e.g. for `add r3,r3,r4`:
//   ldr x9, [x28, #24] ; ldr x10, [x28, #32] ; add x11, x9, x10
//   str x11, [x28, #24]
// (r3 -> offset 24, r4 -> offset 32).
static void run() {
    std::vector<uint32_t> o;

    // mov r3, 1 -> movz x11,#1 ; str x11,[x28,#24]
    o.clear();
    { IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 1;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[0] == 0xd280002bu && o[1] == 0xf9000f8bu);

    // mov r3, 0x20001 -> movz + movk, then the store
    o.clear();
    { IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 0x20001;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 3 && o[0] == 0xd280002bu && o[1] == 0xf2a0004bu &&
          o[2] == 0xf9000f8bu);

    // add r3,r3,r4
    o.clear();
    { IrInst ir; ir.op = IrOp::Add; ir.rd = 3; ir.ra = 3; ir.rb = 4;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 4 && o[0] == 0xf9400f89u && o[1] == 0xf940138au &&
          o[2] == 0x8b0a012bu && o[3] == 0xf9000f8bu);

    // subf: rd = rb - ra -> sub x11, x10, x9
    o.clear();
    { IrInst ir; ir.op = IrOp::SubFrom; ir.rd = 3; ir.ra = 3; ir.rb = 4;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 4 && o[2] == 0xcb09014bu);

    // mov r5, r6 -> ldr x11,[x28,#48] ; str x11,[x28,#40]
    o.clear();
    { IrInst ir; ir.op = IrOp::MovReg; ir.rd = 5; ir.ra = 6;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[0] == 0xf9401b8bu && o[1] == 0xf900178bu);

    // eor / and / mul r5,r6,r7 -> op x11,x9,x10 between the loads and store
    o.clear();
    { IrInst ir; ir.op = IrOp::Xor; ir.rd = 5; ir.ra = 6; ir.rb = 7;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 4 && o[0] == 0xf9401b89u && o[1] == 0xf9401f8au &&
          o[2] == 0xca0a012bu && o[3] == 0xf900178bu);
    o.clear();
    { IrInst ir; ir.op = IrOp::And; ir.rd = 5; ir.ra = 6; ir.rb = 7;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[2] == 0x8a0a012bu);
    o.clear();
    { IrInst ir; ir.op = IrOp::Mul; ir.rd = 5; ir.ra = 6; ir.rb = 7;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o[2] == 0x9b0a7d2bu);

    // cmpwi r6,5 -> ldr x9,[x28,#48] ; movz x10,#5 ; cmp x9,x10
    o.clear();
    { IrInst ir; ir.op = IrOp::CmpImm; ir.ra = 6; ir.imm = 5;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 3 && o[0] == 0xf9401b89u && o[1] == 0xd28000aau &&
          o[2] == 0xeb0a013fu);
    // cmpw r5,r6
    o.clear();
    { IrInst ir; ir.op = IrOp::CmpReg; ir.ra = 5; ir.rb = 6;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 3 && o[2] == 0xeb0a013fu);

    // ld r7,8(r5): ea = r5 + 8, big-endian 8-byte load.
    // ldr x9,[x28,#40] ; movz x10,#8 ; add x9,x9,x10 ; ldr x11,[x9] ;
    // rev x11,x11 ; str x11,[x28,#56]
    o.clear();
    { IrInst ir; ir.op = IrOp::Load; ir.rd = 7; ir.ra = 5; ir.imm = 8;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 6 && o[0] == 0xf9401789u && o[1] == 0xd280010au &&
          o[2] == 0x8b0a0129u && o[3] == 0xf940012bu && o[4] == 0xdac00d6bu &&
          o[5] == 0xf9001f8bu);
    // std r7,8(r5): the value is byte-reversed before it is stored.
    o.clear();
    { IrInst ir; ir.op = IrOp::Store; ir.rd = 7; ir.ra = 5; ir.imm = 8;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 6 && o[3] == 0xf9401f8bu && o[4] == 0xdac00d6bu &&
          o[5] == 0xf900012bu);

    // lbz / lhz / stb / sth: big-endian halves are REV16'd, bytes are not.
    o.clear();
    { IrInst ir; ir.op = IrOp::Load8; ir.rd = 7; ir.ra = 5; ir.imm = 1;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 5 && o[3] == 0x3940012bu && o[4] == 0xf9001f8bu);
    o.clear();
    { IrInst ir; ir.op = IrOp::Load16; ir.rd = 7; ir.ra = 5; ir.imm = 2;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 6 && o[3] == 0x7940012bu && o[4] == 0x5ac0056bu);
    o.clear();
    { IrInst ir; ir.op = IrOp::Store8; ir.rd = 7; ir.ra = 5; ir.imm = 1;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 5 && o[3] == 0xf9401f8bu && o[4] == 0x3900012bu);
    o.clear();
    { IrInst ir; ir.op = IrOp::Store16; ir.rd = 7; ir.ra = 5; ir.imm = 2;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 6 && o[3] == 0xf9401f8bu && o[4] == 0x5ac0056bu &&
          o[5] == 0x7900012bu);
    // lwz r7,0(r5) -> ldr x9,[x28,#40] ; ldr w11,[x9] ; rev w11,w11 ;
    // str x11,[x28,#56]  (no immediate: the EA is r5 itself)
    o.clear();
    { IrInst ir; ir.op = IrOp::Load32; ir.rd = 7; ir.ra = 5; ir.imm = 0;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 4 && o[1] == 0xb940012bu && o[2] == 0x5ac0096bu &&
          o[3] == 0xf9001f8bu);

    // srawi r3,r4,3 -> asr w11,w9,#3 ; sxtw x11,w11 (32-bit result)
    o.clear();
    { IrInst ir; ir.op = IrOp::Srawi; ir.rd = 3; ir.ra = 4; ir.sh = 3;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 4 && o[0] == 0xf9401389u && o[1] == 0x13037d2bu &&
          o[2] == 0x93407d6bu && o[3] == 0xf9000f8bu);
    // extsw r3,r4 -> sxtw x11,w9
    o.clear();
    { IrInst ir; ir.op = IrOp::Extsw; ir.rd = 3; ir.ra = 4;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 3 && o[1] == 0x93407d2bu);
    // rotlwi r3,r4,4 -> ror w11,w9,#4 (writes zero-extend the 32-bit result)
    o.clear();
    { IrInst ir; ir.op = IrOp::RotMask; ir.rd = 3; ir.ra = 4; ir.sh = 4;
      ir.mb = 0; ir.me = 31;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 3 && o[1] == 0x1389112bu);
    // ... but a general rotate-mask is still refused.
    o.clear();
    { IrInst ir; ir.op = IrOp::RotMask; ir.rd = 3; ir.ra = 4; ir.sh = 4;
      ir.mb = 8; ir.me = 15;
      CHECK(!arm64_emit_ir(ir, o)); }

    // blr -> ret: the guest LR is the host return address.
    o.clear();
    { IrInst ir; ir.op = IrOp::BranchReg; ir.bo = 20;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 1 && o[0] == 0xd65f03c0u);

    // LR/CTR live in PpcContext (r[] ends at 256; v[] is 2048 bytes; CR is 32).
    // mflr r3 -> ldr x11,[x28,#2592] ; str x11,[x28,#24]
    o.clear();
    { IrInst ir; ir.op = IrOp::MovFromLr; ir.rd = 3;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[0] == 0xf945138bu && o[1] == 0xf9000f8bu);
    // mtlr r3 -> ldr x11,[x28,#24] ; str x11,[x28,#2592]
    o.clear();
    { IrInst ir; ir.op = IrOp::MovToLr; ir.ra = 3;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[0] == 0xf9400f8bu && o[1] == 0xf905138bu);
    // mtctr r3 -> str x11,[x28,#2600]
    o.clear();
    { IrInst ir; ir.op = IrOp::MovToCtr; ir.ra = 3;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 2 && o[1] == 0xf905178bu);

    // A linked branch is refused (no block runner yet).
    o.clear();
    { IrInst ir; ir.op = IrOp::Branch; ir.imm = 8; ir.link = true;
      CHECK(!arm64_emit_ir(ir, o)); }
    // An indirect branch through CTR is not a return.
    o.clear();
    { IrInst ir; ir.op = IrOp::BranchReg; ir.bo = 20; ir.from_ctr = true;
      CHECK(!arm64_emit_ir(ir, o)); }

    // b +8 -> b #8
    o.clear();
    { IrInst ir; ir.op = IrOp::Branch; ir.imm = 8;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 1 && o[0] == 0x14000002u);

    // nop
    o.clear();
    { IrInst ir; ir.op = IrOp::Nop;
      CHECK(arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 1 && o[0] == 0xd503201fu);

    // Unsupported (conditional branch) returns false.
    o.clear();
    { IrInst ir; ir.op = IrOp::BranchCond;
      CHECK(!arm64_emit_ir(ir, o)); }

    // A refused instruction must not append partial output.
    o.clear();
    o.push_back(0xDEADBEEFu);
    { IrInst ir; ir.op = IrOp::Load32X; ir.rd = 3; ir.ra = 4; ir.rb = 5;
      CHECK(!arm64_emit_ir(ir, o)); }
    CHECK(o.size() == 1 && o[0] == 0xDEADBEEFu);

    // A whole block: `mov x28, x0` ... `ret`.
    std::vector<IrInst> blk;
    { IrInst ir; ir.op = IrOp::MovImm; ir.rd = 3; ir.imm = 1; blk.push_back(ir); }
    o.clear();
    CHECK(arm64_emit_block(blk, o));
    CHECK(o.size() == 4 && o.front() == 0xaa0003fcu && o.back() == 0xd65f03c0u);
}
TEST_MAIN("arm64_emit")
