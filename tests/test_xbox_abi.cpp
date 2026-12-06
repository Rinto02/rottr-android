#include "xbox/xbox_abi.h"
#include "test_common.h"

using namespace rottr;

static void run() {
    Ppc64Regs r;
    r.r[3] = 0x1111;
    r.r[4] = 0x2222;
    r.r[5] = 0x3333;
    CHECK(ppc_arg(r, 0) == 0x1111);
    CHECK(ppc_arg(r, 1) == 0x2222);
    CHECK(ppc_arg(r, 2) == 0x3333);
    // r3..r10 = 8 register slots.
    CHECK(ppc_arg(r, 7) == 0);
    CHECK(ppc_arg(r, 8) == 0); // beyond r10 -> 0 (stack not modelled)
    CHECK(ppc_register_arg_slots() == 8);

    ppc_set_ret(r, 0xCAFEBABE);
    CHECK(r.r[3] == 0xCAFEBABE);
    CHECK(ppc_arg(r, 0) == 0xCAFEBABE);
}
TEST_MAIN("xbox_abi")