#include "cpu_ppc64/ppc64_interp.h"
#include "cpu_ppc64/ppc_memory.h"
#include "test_common.h"

using namespace rottr;

// The guest is PowerPC: 0x11223344 stored at address 0 must appear in memory
// as the bytes 11 22 33 44, not 44 33 22 11.
static void run() {
    uint8_t buf[16] = {};
    BigEndianMem mem(buf, sizeof(buf));

    CHECK(mem.store(0, 4, 0x11223344u));
    CHECK(buf[0] == 0x11);
    CHECK(buf[1] == 0x22);
    CHECK(buf[2] == 0x33);
    CHECK(buf[3] == 0x44);
    CHECK(mem.load(0, 4) == 0x11223344u);

    // Each width, same pattern.
    CHECK(mem.store(4, 1, 0xABu));
    CHECK(buf[4] == 0xAB);
    CHECK(mem.load(4, 1) == 0xABu);

    CHECK(mem.store(5, 2, 0xBEEFu));
    CHECK(buf[5] == 0xBE && buf[6] == 0xEF);
    CHECK(mem.load(5, 2) == 0xBEEFu);

    CHECK(mem.store(8, 8, 0x0102030405060708ull));
    CHECK(buf[8] == 0x01 && buf[9] == 0x02 && buf[10] == 0x03 && buf[11] == 0x04);
    CHECK(buf[12] == 0x05 && buf[13] == 0x06 && buf[14] == 0x07 && buf[15] == 0x08);
    CHECK(mem.load(8, 8) == 0x0102030405060708ull);

    // Bounds: refused, and memory is left untouched.
    BigEndianMem tail(buf, sizeof(buf));
    CHECK(!tail.store(14, 4, 0xFFFFFFFFu)); // would run past the end
    CHECK(buf[14] == 0x07 && buf[15] == 0x08); // unchanged by the refused store
    CHECK(tail.load(14, 4) == 0);

    // Unaligned accesses are legal on PowerPC and must still be big-endian.
    CHECK(mem.store(3, 4, 0xCAFEBABEu));
    CHECK(buf[3] == 0xCA && buf[4] == 0xFE && buf[5] == 0xBA && buf[6] == 0xBE);

    // Odd widths are rejected rather than silently truncated.
    CHECK(!mem.store(0, 3, 0x123456u));

    // The interpreter's GuestMemory must use the same big-endian rule.
    GuestMemory gm;
    gm.resize(0x100);
    IrInst store;
    store.op = IrOp::Store;
    store.rd = 3;
    store.ra = 4;
    store.imm = 0x10;
    InterpState st;
    st.r[3] = 0x11223344u;
    st.r[4] = 0x20;
    CHECK(interp_step(st, gm, store));
    // IrOp::Store is the 8-byte store (std); stw lifts to IrOp::Store32, which
    // writes exactly four bytes, so the value occupies the last four here.
    CHECK(gm.bytes[0x34] == 0x11);
    CHECK(gm.bytes[0x35] == 0x22);
    CHECK(gm.bytes[0x36] == 0x33);
    CHECK(gm.bytes[0x37] == 0x44);
    CHECK(gm.load(0x30, 8) == 0x11223344u);
    CHECK(gm.load(0x34, 4) == 0x11223344u);

    // Round-trip through IR load as well.
    IrInst load;
    load.op = IrOp::Load;
    load.rd = 5;
    load.ra = 4;
    load.imm = 0x10;
    CHECK(interp_step(st, gm, load));
    CHECK(st.r[5] == 0x11223344u);

    // Halfword and byte loads go through the same path.
    gm.store(0x40, 2, 0xBEEF);
    CHECK(gm.bytes[0x40] == 0xBE && gm.bytes[0x41] == 0xEF);
    gm.store(0x42, 1, 0x7F);
    CHECK(gm.bytes[0x42] == 0x7F);
}
TEST_MAIN("ppc_memory")
