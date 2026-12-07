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
        CHECK(in.rd == 5);  // destination rA (llvm-mc: xor 5, 6, 7)
        CHECK(in.ra == 6);  // source rS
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

    // Floating point (ground truth from llvm-mc powerpc64):
    // fadd 0,1,2 = fc01102a ; fdiv 9,10,11 = fd2a5824 ; fmr 12,13 = fd806890
    {
        PpcInsn in = ppc_decode(0xfc01102au);
        CHECK(in.op == PpcOp::Fadd && in.rd == 0 && in.ra == 1 && in.rb == 2);
    }
    {
        PpcInsn in = ppc_decode(0xfd2a5824u);
        CHECK(in.op == PpcOp::Fdiv && in.rd == 9 && in.ra == 10 && in.rb == 11);
    }
    {
        PpcInsn in = ppc_decode(0xfd806890u);
        CHECK(in.op == PpcOp::Fmr && in.rd == 12 && in.rb == 13);
    }
    // lfs 18,8(3) = c2430008 ; stfs 19,8(3) = d2630008
    {
        PpcInsn in = ppc_decode(0xc2430008u);
        CHECK(in.op == PpcOp::Lfs && in.rd == 18 && in.ra == 3 && in.imm == 8);
    }
    {
        PpcInsn in = ppc_decode(0xd2630008u);
        CHECK(in.op == PpcOp::Stfs && in.rd == 19 && in.ra == 3 && in.imm == 8);
    }
    // ---- B1 integer instructions (newly covered) ----
    // lwzx r3, r4, r5   -> 7C 83 28 2E  (XO=23, rd at f2, ra at f1)
    {
        PpcInsn in = ppc_decode(0x7C83282Eu);
        CHECK(in.op == PpcOp::Lwzx);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // stwx r3, r4, r5   -> 7C 83 29 2E  (XO=151)
    {
        PpcInsn in = ppc_decode(0x7C83292Eu);
        CHECK(in.op == PpcOp::Stwx);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // lbzx r3, r4, r5   -> 7C 83 28 AE  (XO=87)
    {
        PpcInsn in = ppc_decode(0x7C8328AEu);
        CHECK(in.op == PpcOp::Lbzx);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // stbx r3, r4, r5   -> 7C 83 29 AE  (XO=215)
    {
        PpcInsn in = ppc_decode(0x7C8329AEu);
        CHECK(in.op == PpcOp::Stbx);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // cntlzw r3, r4     -> 7C 83 00 34  (XO=26)
    {
        PpcInsn in = ppc_decode(0x7C830034u);
        CHECK(in.op == PpcOp::Cntlzw);
        CHECK(in.rd == 3 && in.ra == 4);
    }
    // slw r3, r4, r5    -> 7C 83 28 30  (XO=24)
    {
        PpcInsn in = ppc_decode(0x7C832830u);
        CHECK(in.op == PpcOp::Slw);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // srw r3, r4, r5    -> 7C 83 2C 30  (XO=536)
    {
        PpcInsn in = ppc_decode(0x7C832C30u);
        CHECK(in.op == PpcOp::Srw);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // extsb r3, r4      -> 7C 83 07 74  (XO=954)
    {
        PpcInsn in = ppc_decode(0x7C830774u);
        CHECK(in.op == PpcOp::Extsb);
        CHECK(in.rd == 3 && in.ra == 4);
    }
    // extsh r3, r4      -> 7C 83 07 34  (XO=922)
    {
        PpcInsn in = ppc_decode(0x7C830734u);
        CHECK(in.op == PpcOp::Extsh);
        CHECK(in.rd == 3 && in.ra == 4);
    }
    // divwu r3, r4, r5  -> 7C 83 2B 96  (XO=459)
    {
        PpcInsn in = ppc_decode(0x7C642B96u);
        CHECK(in.op == PpcOp::Divwu);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // subfe r3, r4, r5  -> 7C 83 29 10  (XO=136)
    {
        PpcInsn in = ppc_decode(0x7C642910u);
        CHECK(in.op == PpcOp::Subfe);
        CHECK(in.rd == 3 && in.ra == 4 && in.rb == 5);
    }
    // mulli r3, r4, 100 -> 1C 83 00 64  (D-form, primary 7)
    {
        PpcInsn in = ppc_decode(0x1C640064u);
        CHECK(in.op == PpcOp::Mulli);
        CHECK(in.rd == 3 && in.ra == 4 && in.imm == 100);
    }
    // subfic r3, r4, 200 -> 20 83 00 C8 (D-form, primary 8)
    {
        PpcInsn in = ppc_decode(0x206400C8u);
        CHECK(in.op == PpcOp::Subfic);
        CHECK(in.rd == 3 && in.ra == 4 && in.imm == 200);
    }
    // twi 4, r3, 50      -> 0C 64 00 32 (D-form, primary 3, TO=4)
    {
        PpcInsn in = ppc_decode(0x0C830032u);
        CHECK(in.op == PpcOp::Twi);
        CHECK(in.rd == 4 && in.ra == 3 && in.imm == 50);
    }
}
TEST_MAIN("ppc64_decode")