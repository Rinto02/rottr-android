// Drives the pipeline on the real decrypted game image when the file is
// available (no game bytes are stored in the repo). Set XEX to the decrypted
// default.xex, or ROTTR_GAME_DIR to the game folder; otherwise it skips.
#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/arm64_exec.h"
#include "cpu_ppc64/ppc64_interp.h"
#include "cpu_ppc64/ppc64_decode.h"
#include "cpu_ppc64/ppc64_lift.h"
#include "loader/xex_image.h"
#include "test_common.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace rottr;

static std::string find_image() {
    if (const char *x = std::getenv("XEX"); x && *x)
        return x;
    if (const char *g = std::getenv("ROTTR_GAME_DIR"); g && *g)
        return std::string(g) + "/../decrypted_default.xex";
    return {};
}

// Load the real image, map it, and run the first block of the entry point
// through decode -> lift -> emit. Reports the guest address it used.
static void run() {
    std::string path = find_image();
    XexImage img;
    std::string err;
    if (path.empty() || !load_xex_image(path, img, err)) {
        std::printf("SKIP: no decrypted image (set XEX=/path/decrypted_default.xex) %s\n",
                    err.c_str());
        return;
    }

    CHECK(img.image_base == 0x82000000u);
    CHECK(img.entry_va() == 0x82b00790ull); // measured from the XEX header

    std::vector<uint8_t> guest;
    uint64_t mapped = xex_map_guest(img, guest);
    CHECK(mapped != 0);
    CHECK(guest.size() >= size_t(img.entry_rva) + 4);

    // The entry point must land inside a section that was actually mapped.
    uint64_t off = img.entry_rva;
    CHECK(off + 4 <= guest.size());
    if (off + 4 > guest.size())
        return; // do not read past guest memory on a bad entry
    uint32_t w0 = ppc_read_be32(&guest[size_t(off)]);
    std::printf("entry %#llx first word %08x\n",
                (unsigned long long)img.entry_va(), w0);
    CHECK(w0 != 0);

    // Decode the first instructions at the entry and lift the block.
    std::vector<uint32_t> words;
    for (int i = 0; i < 8 && off + 4 * size_t(i + 1) <= guest.size(); ++i)
        words.push_back(ppc_read_be32(&guest[size_t(off) + 4 * size_t(i)]));

    PpcInsn first = ppc_decode(words[0]);
    CHECK(first.op != PpcOp::Invalid);
    CHECK(first.op != PpcOp::Unknown);

    std::vector<IrInst> ir = ppc_lift_block(words.data(), words.size());
    CHECK(!ir.empty());
    CHECK(ir[0].op != IrOp::Unknown);

    // Whatever the block is, the emitter must handle it and produce a block
    // that sets up its context register and returns to the host.
    std::vector<uint32_t> code;
    CHECK(arm64_emit_block(ir, code));
    CHECK(code.size() >= 3);
    CHECK((code.front() & 0xFFC003E0u) == 0xF9400000u); // ldr x9,[x0,#guest reg]
    CHECK(code.back() == 0xd65f03c0u);  // ret

    // On an aarch64 host run the real entry block natively and compare it with
    // the interpreter (registers start at 0, so memory operands stay in range).
    if (arm64_exec_supported()) {
        InterpState st;
        GuestMemory gm;
        gm.bytes = guest;
        interp_run(st, gm, ir);
        PpcContext ctx;
        std::vector<uint8_t> mem = guest;
        CHECK(arm64_execute(code, ctx, mem.data()));
        bool same = ctx.pc == st.pc && ctx.lr == st.lr && ctx.ctr == st.ctr && mem == gm.bytes;
        for (int i = 0; i < 32; ++i)
            same = same && ctx.r[i] == st.r[i];
        CHECK(same);
    }
}
TEST_MAIN("real_entry_block")
