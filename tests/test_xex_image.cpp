#include "loader/xex_image.h"
#include "test_common.h"

#include <vector>

using namespace rottr;

// Build a minimal synthetic *decrypted* XEX2 buffer.
static std::vector<uint8_t> make_xex(uint32_t entry, uint32_t base,
                                     uint32_t image_size) {
    std::vector<uint8_t> b(0x4000 + 0x100, 0);
    std::memcpy(b.data(), "XEX2", 4);
    auto put32 = [&](size_t o, uint32_t v) {
        b[o] = (v >> 24) & 0xFF;
        b[o + 1] = (v >> 16) & 0xFF;
        b[o + 2] = (v >> 8) & 0xFF;
        b[o + 3] = v & 0xFF;
    };
    put32(0x08, 0x4000);   // pe_data_offset
    put32(0x10, 0x98);     // security_info_offset
    put32(0x14, 2);        // optional header count
    // optional header 0: entry_point
    put32(0x18, 0x00010100);
    put32(0x1C, entry);
    // optional header 1: image_base
    put32(0x20, 0x00010201);
    put32(0x24, base);
    // security header image size at 0x98 + 4
    put32(0x98, 0x100);
    put32(0x9C, image_size);
    // a recognizable body byte
    b[0x4000] = 0xAB;
    return b;
}

static void run() {
    std::string err;
    XexImage img;
    auto buf = make_xex(0x82b00790u, 0x82000000u, 0x15b0000u);
    CHECK(parse_xex_image(buf, img, err));
    CHECK(img.image_base == 0x82000000u);
    CHECK(img.entry_rva == 0x82b00790u);
    CHECK(img.entry_va() == uint64_t(img.image_base) + img.entry_rva);
    CHECK(!img.sections.empty());
    CHECK(img.sections[0].data[0] == 0xAB);

    // Reject non-XEX.
    std::vector<uint8_t> bad(0x40, 0);
    CHECK(!parse_xex_image(bad, img, err));
}
TEST_MAIN("xex_image")