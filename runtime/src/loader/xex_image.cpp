#include "loader/xex_image.h"

#include <cstdio>
#include <cstring>

namespace rottr {

namespace {
uint32_t be32(const uint8_t *p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
uint16_t be16(const uint8_t *p) {
    return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}
} // namespace

bool parse_xex_image(const std::vector<uint8_t> &b, XexImage &out,
                     std::string &error) {
    if (b.size() < 0x24 || std::memcmp(b.data(), "XEX2", 4) != 0) {
        error = "not an XEX2 image";
        return false;
    }
    const uint32_t optcount = be32(&b[0x14]);
    uint32_t entry = 0, image_base = 0;
    bool have_entry = false, have_base = false;

    size_t o = 0x18;
    for (uint32_t i = 0; i < optcount && o + 8 <= b.size(); ++i) {
        uint32_t key = be32(&b[o]);
        uint32_t val = be32(&b[o + 4]);
        if (key == 0)
            break;
        if (key == 0x00010100) { entry = val; have_entry = true; }
        if (key == 0x00010201) { image_base = val; have_base = true; }
        o += 8;
    }
    if (!have_entry || !have_base) {
        error = "missing entry_point or image_base optional header";
        return false;
    }

    out.image_base = image_base;
    out.entry_rva = entry;

    // The security header gives the image size; without a load table we expose
    // a single section spanning the file body so the loader can map it.
    uint32_t image_size = 0;
    uint32_t sec = be32(&b[0x10]);
    if (sec + 8 <= b.size())
        image_size = be32(&b[sec + 4]);
    out.image_size = image_size;

    uint32_t pe = be32(&b[0x08]);
    if (pe < b.size()) {
        XexSection s;
        s.rva = 0;
        s.size = uint32_t(b.size() - pe);
        s.virtual_size = image_size ? image_size : s.size;
        s.data.assign(b.begin() + pe, b.end());
        out.sections.push_back(std::move(s));
    }
    return true;
}

bool load_xex_image(const std::string &path, XexImage &out, std::string &error) {
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) {
        error = "cannot open " + path;
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) {
        std::fclose(f);
        error = "cannot size " + path;
        return false;
    }
    std::vector<uint8_t> buf(static_cast<size_t>(n));
    size_t got = std::fread(buf.data(), 1, buf.size(), f);
    std::fclose(f);
    buf.resize(got);
    return parse_xex_image(buf, out, error);
}

} // namespace rottr