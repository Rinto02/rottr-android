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
    // XEX2 stores the entry point as an absolute virtual address. Older dumps
    // carry an RVA there instead, so accept both: normalise to an RVA.
    out.entry_rva = (entry >= image_base) ? (entry - image_base) : entry;

    // The security header gives the image size; without a load table we expose
    // a single section spanning the file body so the loader can map it.
    uint32_t image_size = 0;
    uint32_t sec = be32(&b[0x10]);
    if (sec + 8 <= b.size())
        image_size = be32(&b[sec + 4]);
    out.image_size = image_size;

    uint32_t pe = be32(&b[0x08]);
    if (pe < b.size()) {
        // The decrypted XEX embeds a PE image at `pe`. Parse its section table
        // (PE32, little-endian headers) and map each section at its vaddr.
        const uint8_t *p = &b[pe];
        auto rd16 = [&](size_t o) { return uint16_t(p[o] | (p[o + 1] << 8)); };
        auto rd32 = [&](size_t o) {
            return uint32_t(p[o]) | (uint32_t(p[o + 1]) << 8) |
                   (uint32_t(p[o + 2]) << 16) | (uint32_t(p[o + 3]) << 24);
        };
        if (pe + 0x40 < b.size() && p[0] == 'M' && p[1] == 'Z') {
            uint32_t e_lfanew = rd32(0x3C);
            size_t coff = e_lfanew;
            if (coff + 24 < b.size() - pe && p[coff] == 'P' && p[coff + 1] == 'E') {
                uint16_t numsec = rd16(coff + 6);
                uint16_t sizeopt = rd16(coff + 20);
                size_t sec = coff + 24 + sizeopt;
                for (uint16_t i = 0; i < numsec; ++i) {
                    size_t o = sec + size_t(i) * 40;
                    if (o + 40 > b.size() - pe) break;
                    uint32_t vsize = rd32(o + 8);
                    uint32_t vaddr = rd32(o + 12);
                    uint32_t rsize = rd32(o + 16);
                    uint32_t raddr = rd32(o + 20);
                    XexSection s;
                    s.rva = vaddr;
                    s.size = rsize;
                    s.virtual_size = vsize;
                    size_t src = pe + raddr;
                    if (src >= b.size()) { s.size = 0; s.data.clear(); out.sections.push_back(std::move(s)); continue; }
                    size_t avail = b.size() - src;
                    size_t take = rsize < avail ? rsize : avail;
                    s.data.assign(b.begin() + src, b.begin() + src + take);
                    out.sections.push_back(std::move(s));
                }
                return true;
            }
        }
        // Fallback: one section spanning the body.
        XexSection s;
        s.rva = 0;
        s.size = uint32_t(b.size() - pe);
        s.virtual_size = image_size ? image_size : s.size;
        s.data.assign(b.begin() + pe, b.end());
        out.sections.push_back(std::move(s));
    }
    return true;
}

uint64_t xex_map_guest(const XexImage &img, std::vector<uint8_t> &guest) {
    uint64_t end = 0;
    for (const XexSection &s : img.sections) {
        uint64_t se = uint64_t(s.rva) + (s.virtual_size ? s.virtual_size : s.size);
        if (se > end) end = se;
    }
    guest.assign(size_t(end), 0);
    for (const XexSection &s : img.sections) {
        size_t off = size_t(s.rva);
        size_t n = s.data.size();
        if (off + n > guest.size()) n = (off < guest.size()) ? guest.size() - off : 0;
        for (size_t i = 0; i < n; ++i) guest[off + i] = s.data[i];
    }
    return end;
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