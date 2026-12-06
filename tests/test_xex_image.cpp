#include "loader/xex_image.h"
#include "test_common.h"

#include <cstdint>
#include <cstring>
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
    // The header field is an absolute VA; the loader normalises it to an RVA.
    CHECK(img.entry_rva == 0x00b00790u);
    CHECK(img.entry_va() == 0x82b00790ull);
    CHECK(!img.sections.empty());
    CHECK(img.sections[0].data[0] == 0xAB);

    // Reject non-XEX.
    std::vector<uint8_t> bad(0x40, 0);
    CHECK(!parse_xex_image(bad, img, err));

    // PE section table: a synthetic XEX with an embedded PE32.
    {
        std::vector<uint8_t> b(0x400 + 0x400, 0);
        std::memcpy(b.data(), "XEX2", 4);
        auto put32 = [&](size_t o, uint32_t v) {
            b[o] = (v >> 24) & 0xFF; b[o+1] = (v >> 16) & 0xFF;
            b[o+2] = (v >> 8) & 0xFF; b[o+3] = v & 0xFF;
        };
        auto put32le = [&](size_t o, uint32_t v) {
            b[o] = v & 0xFF; b[o+1] = (v >> 8) & 0xFF;
            b[o+2] = (v >> 16) & 0xFF; b[o+3] = (v >> 24) & 0xFF;
        };
        put32(0x08, 0x400); put32(0x10, 0x98); put32(0x14, 2);
        put32(0x18, 0x00010100); put32(0x1C, 0x82b00790u);
        put32(0x20, 0x00010201); put32(0x24, 0x82000000u);
        put32(0x98, 0x100); put32(0x9C, 0x1000);
        size_t pe = 0x400;
        b[pe] = 'M'; b[pe+1] = 'Z';
        put32le(pe + 0x3C, 0x100);           // e_lfanew
        b[pe+0x100]='P'; b[pe+0x101]='E';
        b[pe+0x106]=1; b[pe+0x107]=0;        // num sections = 1
        put32le(pe+0x114, 0xF0);             // size of optional header
        size_t sec = pe + 0x100 + 24 + 0xF0;
        std::memcpy(&b[sec], ".text", 5);
        put32le(sec+8, 0x200);               // vsize
        put32le(sec+12, 0x1000);             // vaddr
        put32le(sec+16, 0x200);              // raw size
        put32le(sec+20, 0x200);              // raw ptr
        XexImage im2; std::string e2;
        CHECK(parse_xex_image(b, im2, e2));
        CHECK(im2.sections.size() == 1);
        CHECK(im2.sections[0].rva == 0x1000);

        // Map into guest memory and check the section lands at its rva.
        std::vector<uint8_t> guest;
        uint64_t gsize = xex_map_guest(im2, guest);
        CHECK(gsize == 0x1200); // vaddr 0x1000 + vsize 0x200
        CHECK(guest.size() == 0x1200);

        // virtual_size (0x200) is zero-filled beyond the raw data, and the
        // first raw byte is copied at the section rva.
        CHECK(guest[0x1000] == 0);          // raw data was all-zero here
        // Tail of the section (within vsize, past raw) must be zero.
        CHECK(guest[0x1000 + 0x1FF] == 0);
    }

    // Zero-fill check: a section with virtual_size > raw size must read back
    // as zero in the gap between the copied data and vsize.
    {
        std::vector<uint8_t> b(0x400 + 0x400, 0);
        std::memcpy(b.data(), "XEX2", 4);
        auto put32 = [&](size_t o, uint32_t v) {
            b[o] = (v >> 24) & 0xFF; b[o+1] = (v >> 16) & 0xFF;
            b[o+2] = (v >> 8) & 0xFF; b[o+3] = v & 0xFF;
        };
        auto put32le = [&](size_t o, uint32_t v) {
            b[o] = v & 0xFF; b[o+1] = (v >> 8) & 0xFF;
            b[o+2] = (v >> 16) & 0xFF; b[o+3] = (v >> 24) & 0xFF;
        };
        put32(0x08, 0x400); put32(0x10, 0x98); put32(0x14, 2);
        put32(0x18, 0x00010100); put32(0x1C, 0x82b00790u);
        put32(0x20, 0x00010201); put32(0x24, 0x82000000u);
        put32(0x98, 0x100); put32(0x9C, 0x1000);
        size_t pe = 0x400;
        b[pe] = 'M'; b[pe+1] = 'Z';
        put32le(pe + 0x3C, 0x100);
        b[pe+0x100]='P'; b[pe+0x101]='E';
        b[pe+0x106]=1; b[pe+0x107]=0;
        put32le(pe+0x114, 0xF0);
        size_t sec = pe + 0x100 + 24 + 0xF0;
        std::memcpy(&b[sec], ".data", 6);
        put32le(sec+8, 0x400);               // vsize = 0x400
        put32le(sec+12, 0x2000);             // vaddr
        put32le(sec+16, 0x100);              // raw size = 0x100
        put32le(sec+20, 0x300);              // raw ptr
        b[pe + 0x300] = 0xCC;                // one raw byte
        XexImage im3; std::string e3;
        CHECK(parse_xex_image(b, im3, e3));
        std::vector<uint8_t> guest;
        uint64_t gsize = xex_map_guest(im3, guest);
        CHECK(gsize == 0x2400);              // vaddr 0x2000 + vsize 0x400
        CHECK(guest[0x2000] == 0xCC);        // raw byte copied
        CHECK(guest[0x2000 + 0xFF] == 0);    // end of raw region zero
        CHECK(guest[0x2000 + 0x3FF] == 0);   // tail of vsize zero-filled
    }
}
TEST_MAIN("xex_image")