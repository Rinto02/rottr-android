// emit_vectors - dump arm64 emitter test vectors as text for a test-harness check.
//
// For every case in tests/arm64_cases.h this prints the emitted AArch64 words,
// the initial PpcContext/memory and the interpreter's expected PpcContext/memory.
// tools/arm64_unicorn_check.py runs the words in the Unicorn arm64 test harness and
// compares. This is how the emitter is verified on a non-arm64 machine.
#include "../tests/arm64_cases.h"

#include <cstdio>
#include <cstdlib>

using namespace rottr;
using namespace rottr::cases;

static void hex(const char *tag, const void *p, size_t n) {
    std::printf("%s ", tag);
    const uint8_t *b = static_cast<const uint8_t *>(p);
    for (size_t i = 0; i < n; ++i) std::printf("%02x", b[i]);
    std::printf("\n");
}

int main(int argc, char **argv) {
    const int n = argc > 1 ? std::atoi(argv[1]) : 3000;
    const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 0x1234567ull;
    std::printf("sizeof_ctx %zu\n", sizeof(PpcContext));
    size_t skipped = 0;
    for (const Case &c : make_cases(seed, n)) {
        Result ref;
        std::vector<uint32_t> code;
        if (!reference(c, ref) || !arm64_emit_block(lift(c), code)) { ++skipped; continue; }
        std::printf("case %s\n", c.name.c_str());
        std::printf("code");
        for (uint32_t w : code) std::printf(" %08x", w);
        std::printf("\n");
        hex("ctx", &c.init, sizeof(PpcContext));
        hex("mem", c.mem.data(), c.mem.size());
        hex("xctx", &ref.ctx, sizeof(PpcContext));
        hex("xmem", ref.mem.data(), ref.mem.size());
        std::printf("end\n");
    }
    std::fprintf(stderr, "skipped %zu cases the emitter or lifter cannot handle\n", skipped);
    return 0;
}
