#include "cpu_ppc64/ppc_context.h"
#include "test_common.h"

#include <cstring>

using namespace rottr;

// Every field of PpcContext must be settable and readable, and no two fields
// may share storage (the old model aliased guest r30/r31 onto host registers).
static void run() {
    PpcContext c;

    // Default: everything zero, no garbage.
    bool all_zero = true;
    for (int i = 0; i < 32; ++i)
        all_zero = all_zero && c.r[i] == 0 && c.f[i] == 0.0;
    for (int i = 0; i < 128; ++i)
        all_zero = all_zero && c.v[i].w[0] == 0 && c.v[i].w[1] == 0 &&
                   c.v[i].w[2] == 0 && c.v[i].w[3] == 0;
    for (int i = 0; i < 8; ++i)
        all_zero = all_zero && c.cr[i].lt == 0 && c.cr[i].gt == 0 &&
                   c.cr[i].eq == 0 && c.cr[i].so == 0;
    CHECK(all_zero);
    CHECK(c.lr == 0 && c.ctr == 0 && c.pc == 0 && c.fpscr == 0);
    CHECK(c.xer.ca == 0 && c.xer.ov == 0 && c.xer.so == 0);

    // GPRs: write a value that is only valid in that index, read all back.
    for (int i = 0; i < 32; ++i)
        c.r[i] = 0x1000000000000000ull + uint64_t(i);
    for (int i = 0; i < 32; ++i)
        CHECK(c.r[i] == 0x1000000000000000ull + uint64_t(i));

    // FPRs: distinct bit patterns per register.
    for (int i = 0; i < 32; ++i)
        c.f[i] = -1.5 * double(i) + 0.25;
    for (int i = 0; i < 32; ++i)
        CHECK(c.f[i] == -1.5 * double(i) + 0.25);

    // Vector registers: all four words of all 128 registers.
    for (int i = 0; i < 128; ++i)
        for (int w = 0; w < 4; ++w)
            c.v[i].w[w] = uint32_t(i * 4 + w);
    for (int i = 0; i < 128; ++i)
        for (int w = 0; w < 4; ++w)
            CHECK(c.v[i].w[w] == uint32_t(i * 4 + w));

    // Condition register: all 8 fields, all 4 bits.
    for (int i = 0; i < 8; ++i) {
        c.cr[i].lt = (i & 1) ? 1 : 0;
        c.cr[i].gt = (i & 2) ? 1 : 0;
        c.cr[i].eq = (i & 4) ? 1 : 0;
        c.cr[i].so = (i & 3) == 3 ? 1 : 0;
    }
    for (int i = 0; i < 8; ++i) {
        CHECK(c.cr[i].lt == ((i & 1) ? 1 : 0));
        CHECK(c.cr[i].gt == ((i & 2) ? 1 : 0));
        CHECK(c.cr[i].eq == ((i & 4) ? 1 : 0));
        CHECK(c.cr[i].so == ((i & 3) == 3 ? 1 : 0));
    }

    // Link/count registers, XER carry, FPSCR, PC.
    c.lr = 0x82b00948ull;
    c.ctr = 0x000000000000000bull;
    c.xer.ca = 1;
    c.xer.ov = 1;
    c.xer.so = 1;
    c.fpscr = 0x0004a1c0u;
    c.pc = 0x82b00790ull;
    CHECK(c.lr == 0x82b00948ull);
    CHECK(c.ctr == 11);
    CHECK(c.xer.ca == 1 && c.xer.ov == 1 && c.xer.so == 1);
    CHECK(c.fpscr == 0x0004a1c0u);
    CHECK(c.pc == 0x82b00790ull);

    // The fields that used to collide must be independent storage now:
    // guest r30/r31 vs lr/pc, r0 vs zero, and gpr vs fpr numbering.
    c.r[30] = 0xdeadbeefull;
    c.r[31] = 0xcafef00dull;
    c.lr = 0x1111ull;
    c.pc = 0x2222ull;
    CHECK(c.r[30] == 0xdeadbeefull);
    CHECK(c.r[31] == 0xcafef00dull);
    CHECK(c.lr == 0x1111ull);
    CHECK(c.pc == 0x2222ull);
    c.r[0] = 0x5555ull; // guest r0 is a normal register, not hard-wired zero
    CHECK(c.r[0] == 0x5555ull);
    c.f[3] = 42.5;
    CHECK(c.r[3] == 0x1000000000000003ull);
    CHECK(c.f[3] == 42.5);

    // Size check: the context is passed by pointer, so it need only be sane.
    CHECK(sizeof(PpcContext) >= 32 * 8 + 32 * 8 + 128 * 16);
}
TEST_MAIN("ppc_context")
