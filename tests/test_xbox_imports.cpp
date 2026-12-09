#include "xbox/xbox_imports.h"
#include "test_common.h"

#include <cstring>
#include <vector>

using namespace rottr;

// Build a synthetic *decrypted* XEX2 with an import table obfuscated with the
// fixed import key (0x1844). One library "xboxkrnl.exe" with 3 function thunks.
static std::vector<uint8_t> make_xex_with_imports() {
    const uint32_t imp_off = 0x200;
    std::vector<uint8_t> b(0x400, 0);
    std::memcpy(b.data(), "XEX2", 4);
    auto put32be = [&](size_t o, uint32_t v) {
        b[o] = (v >> 24) & 0xFF; b[o + 1] = (v >> 16) & 0xFF;
        b[o + 2] = (v >> 8) & 0xFF; b[o + 3] = v & 0xFF;
    };
    put32be(0x10, 0x98);   // security_info_offset
    put32be(0x14, 3);      // optional header count
    put32be(0x18, 0x00010100); put32be(0x1C, 0x82b00790u); // entry
    put32be(0x20, 0x00010201); put32be(0x24, 0x82000000u); // image base
    put32be(0x28, 0x000200FF); put32be(0x2C, imp_off);     // import_libraries

    // Import block (plaintext, then XOR-masked with key bytes 18 44 00 00).
    std::vector<uint8_t> blk(0x100, 0);
    auto put32blk = [&](size_t o, uint32_t v) {
        blk[o] = (v >> 24) & 0xFF; blk[o + 1] = (v >> 16) & 0xFF;
        blk[o + 2] = (v >> 8) & 0xFF; blk[o + 3] = v & 0xFF;
    };
    put32blk(0, 0x40);          // block_size
    put32blk(4, 0);             // next = end
    put32blk(8, 0x18);          // entry_size
    put32blk(12, 0x40);         // name_rva (relative to imp_off)
    put32blk(16, 3);            // func_count
    // 3 thunks (8 bytes each) at off+16.
    put32blk(20, 0x100); put32blk(24, 0x82000100u);
    put32blk(28, 0x100); put32blk(32, 0x82000104u);
    put32blk(36, 0x100); put32blk(40, 0x82000108u);
    // module name "XBOXKRNL\0" at name_rva 0x40.
    const char *nm = "xboxkrnl.exe";
    for (size_t i = 0; i <= std::strlen(nm); ++i)
        blk[0x40 + i] = uint8_t(nm[i]);

    static const uint8_t kb[4] = {0x18, 0x44, 0x00, 0x00};
    for (size_t i = 0; i < blk.size(); ++i) b[imp_off + i] = blk[i] ^ kb[i & 3];
    return b;
}

// Resolver: bind ordinal 0 and 2, leave 1 unresolved (UNIMPL).
static uint64_t resolver(const std::string &module, int ordinal, void *) {
    if (module != "xboxkrnl.exe") return 0;
    if (ordinal == 0) return 0x90000000ull;
    if (ordinal == 2) return 0x90000002ull;
    return 0;
}

static void run() {
    auto buf = make_xex_with_imports();
    ImportBinding ib = bind_imports(buf, 0x82000000u, resolver, nullptr);
    CHECK(ib.total == 3);
    CHECK(ib.resolved == 2);
    CHECK(ib.bound.size() == 3);
    CHECK(ib.unimpl.size() == 1);
    CHECK(ib.unimpl[0] == "UNIMPL xboxkrnl.exe!1");

    // Thunk 0 bound to the resolver's handler; thunk 1 is the failure stub.
    CHECK(ib.bound[0].handler_va == 0x90000000ull);
    CHECK(ib.bound[1].handler_va == 0);
    CHECK(ib.bound[2].handler_va == 0x90000002ull);
    CHECK(ib.bound[0].module == "xboxkrnl.exe");

    // A null resolver leaves everything unresolved.
    ImportBinding none = bind_imports(buf, 0x82000000u, nullptr, nullptr);
    CHECK(none.total == 3);
    CHECK(none.resolved == 0);
    CHECK(none.unimpl.size() == 3);

    // Non-XEX input yields an empty binding.
    std::vector<uint8_t> bad(0x40, 0);
    ImportBinding e = bind_imports(bad, 0x82000000u, resolver, nullptr);
    CHECK(e.total == 0);
}
TEST_MAIN("xbox_imports")