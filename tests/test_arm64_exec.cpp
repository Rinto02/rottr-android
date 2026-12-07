// Run emitted arm64 for real and compare against the reference interpreter.
// On a non-aarch64 host only the emission step is checked (execution SKIPs).
#include "arm64_cases.h"
#include "cpu_ppc64/arm64_exec.h"
#include "test_common.h"

#include <cstdio>

using namespace rottr;
using namespace rottr::cases;

static void run() {
    const std::vector<Case> cs = make_cases(0x1234567ull, 3000);
    size_t emitted = 0, executed = 0, mismatches = 0;
    for (const Case &c : cs) {
        Result ref;
        if (!reference(c, ref))
            continue;
        std::vector<uint32_t> code;
        if (!arm64_emit_block(lift(c), code))
            continue;
        ++emitted;
        CHECK(!code.empty() && code.back() == 0xD65F03C0u); // every block ends in ret

        if (!arm64_exec_supported())
            continue;
        PpcContext ctx = c.init;
        std::vector<uint8_t> mem = c.mem;
        CHECK(arm64_execute(code, ctx, mem.data()));
        ++executed;
        std::string why;
        if (!ctx_equal(ctx, ref.ctx, &why) || mem != ref.mem) {
            if (++mismatches <= 10)
                std::printf("MISMATCH %s: %s\n", c.name.c_str(),
                            why.empty() ? "memory" : why.c_str());
        }
    }
    // The corpus must really be emitted, not silently skipped.
    CHECK(emitted * 10 >= cs.size() * 9);
    if (!arm64_exec_supported()) {
        std::printf("SKIP execution: needs an aarch64 host (emitted %zu/%zu blocks)\n",
                    emitted, cs.size());
        return;
    }
    CHECK(executed == emitted);
    CHECK(mismatches == 0);
    std::printf("arm64_exec: %zu blocks identical to the interpreter\n", executed);
}
TEST_MAIN("arm64_exec")
