// End-to-end: PPC64 words -> decode -> lift -> (a) interpret, (b) emit arm64.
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

    InterpState st;
    GuestMemory mem; mem.resize(0x1000);
    interp_run(st, mem, ir);
    CHECK(st.r[3] == 3);
    CHECK(st.halted);

    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    CHECK(code.size() == 2 + 2 + 4 + 5); // li, li, add (ldr,ldr,add,str), blr
    CHECK(code[0] == 0xd2800029u); // movz x9,#1
    CHECK(code[1] == 0xf9000c09u); // str x9,[x0,#24]   (r3)
    CHECK(code.back() == 0xd65f03c0u); // ret
    // Execution of this code against the interpreter: test_arm64_exec.
}
TEST_MAIN("e2e_ppc64_to_arm64")
