#include "cpu_ppc64/ppc64_decode.h"
#include "test_common.h"

using namespace rottr;

// Ground-truth big-endian words captured from:
//   llvm-mc -triple=powerpc64-unknown-linux  (verified with llvm-objdump -d)
// Each case: raw word, expected op, and a field check.
static void run() {
    // li r3, 1        -> 38 60 00 01
    {
        PpcInsn in = ppc_decode(0x38600001u);
        CHECK(in.op == PpcOp::Li);
        CHECK(in.rd == 3);
        CHECK(in.imm == 1);
    }
    // li r4, 2        -> 38 80 00 02
    {
        PpcInsn in = ppc_decode(0x38800002u);
        CHECK(in.op == PpcOp::Li);
        CHECK(in.rd == 4);
        CHECK(in.imm == 2);
    }
    // add r3, r3, r4  -> 7c 63 22 14
    {
        PpcInsn in = ppc_decode(0x7c632214u);
        CHECK(in.op == PpcOp::Add);
        CHECK(in.rd == 3);
        CHECK(in.ra == 3);
        CHECK(in.rb == 4);
    }
    // blr             -> 4e 80 00 20
    {
        PpcInsn in = ppc_decode(0x4e800020u);
        CHECK(in.op == PpcOp::Bclr);
    }
    // b .+8           -> 48 00 00 08  (b with displacement 8)
    {
        PpcInsn in = ppc_decode(0x48000008u);
        CHECK(in.op == PpcOp::B);
        CHECK(in.imm == 8);
    }
    // xor r5, r6, r7  -> 7c c5 3a 78 (xo=316)
    {
        PpcInsn in = ppc_decode(0x7cc53a78u);
        CHECK(in.op == PpcOp::Xor);
        CHECK(in.rd == 6);
        CHECK(in.ra == 5);
        CHECK(in.rb == 7);
    }
    // Unknown opcode decodes as Unknown, never crashes.
    {
        PpcInsn in = ppc_decode(0x00000000u);
        CHECK(in.op == PpcOp::Unknown);
    }
    // Big-endian read helper.
    uint8_t bytes[4] = {0x38, 0x60, 0x00, 0x01};
    CHECK(ppc_read_be32(bytes) == 0x38600001u);
}
TEST_MAIN("ppc64_decode")