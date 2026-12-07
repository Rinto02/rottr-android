// End-to-end: PPC64 words -> decode -> lift -> (a) interpret, (b) emit arm64.
// Proves the whole static-recompilation front-to-back path is self-consistent.
#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/arm64_exec.h"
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

    // (b) arm64 emission. The block sets up its context register, performs each
    // IR op through PpcContext memory and returns to the host.
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    CHECK(code.front() == 0xaa0003fcu); // mov x28, x0   (context pointer)
    CHECK(code.back() == 0xd65f03c0u);  // ret

#if defined(__aarch64__)
    // ... and it produces the interpreter's result when actually executed.
    PpcContext ctx;
    CHECK(arm64_execute(code, ctx));
    CHECK(ctx.r[3] == st.r[3]);
    CHECK(ctx.r[4] == st.r[4]);
#endif
}
TEST_MAIN("e2e_ppc64_to_arm64")
