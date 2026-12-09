// Legacy host-side import binder for the original hand-written runtime.
// The Android/ReXGlue build uses the generated import table instead; this
// file is kept for the host tests only. Its synthetic-test table is not the
// production loader: the real XEX uses XEX_HEADER_IMPORT_LIBRARIES (0x103FF)
// and plaintext entries.

#include "xbox/xbox_imports.h"

#include <cstring>

namespace rottr {

namespace {
uint32_t be32(const uint8_t *p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// XOR-deobfuscate a buffer with the import key (key bytes big-endian, i%4).
void deobf(const uint8_t *src, uint8_t *dst, size_t n) {
    static const uint8_t kb[4] = {0x18, 0x44, 0x00, 0x00}; // 0x00001844 BE
    for (size_t i = 0; i < n; ++i) dst[i] = src[i] ^ kb[i & 3];
}
} // namespace

ImportBinding bind_imports(const std::vector<uint8_t> &b, uint32_t image_base,
                           ImportResolver resolver, void *ctx) {
    ImportBinding out;
    if (b.size() < 0x24 || std::memcmp(b.data(), "XEX2", 4) != 0)
        return out;

    // Find the import_libraries optional header (key 0x000200FF).
    const uint32_t optcount = be32(&b[0x14]);
    uint32_t imp_off = 0;
    bool have_imp = false;
    size_t o = 0x18;
    for (uint32_t i = 0; i < optcount && o + 8 <= b.size(); ++i) {
        uint32_t key = be32(&b[o]);
        uint32_t val = be32(&b[o + 4]);
        if (key == 0) break;
        if (key == 0x000200FF) { imp_off = val; have_imp = true; }
        o += 8;
    }
    if (!have_imp || imp_off + 4 > b.size())
        return out;

    // Decode the import block (up to 0x4000 bytes is enough for the table).
    size_t avail = b.size() - imp_off;
    size_t n = avail < 0x4000 ? avail : 0x4000;
    std::vector<uint8_t> dec(n);
    deobf(&b[imp_off], dec.data(), n);
    if (n < 4) return out;

    const uint32_t block_size = be32(dec.data());
    const uint32_t limit = block_size < n ? block_size : uint32_t(n);

    uint32_t off = 4;
    std::vector<uint32_t> seen;
    while (off + 16 <= limit) {
        bool dup = false;
        for (uint32_t s : seen) if (s == off) { dup = true; break; }
        if (dup) break;
        seen.push_back(off);

        uint32_t nxt = be32(&dec[off]);
        uint32_t entry_size = be32(&dec[off + 4]);
        uint32_t name_rva = be32(&dec[off + 8]);
        uint32_t func_count = be32(&dec[off + 12]);
        if (name_rva == 0 && entry_size == 0 && func_count == 0) break;

        // Deobfuscate the module name (masked at imp_off + name_rva).
        std::string module;
        if (imp_off + name_rva + 16 <= b.size()) {
            uint8_t nm[32];
            deobf(&b[imp_off + name_rva], nm, 32);
            nm[31] = 0;
            module.assign(reinterpret_cast<char *>(nm));
        }

        uint32_t tbase = off + 16;
        uint32_t produced = 0;
        for (uint32_t t = 0; t < func_count; ++t) {
            uint64_t tp = uint64_t(tbase) + uint64_t(t) * 8;
            if (tp + 8 > limit) break;
            uint32_t thunk_rva = be32(&dec[tp + 4]);
            uint64_t handler = resolver ? resolver(module, int(t), ctx) : 0;
            BoundImport bi;
            bi.thunk_rva = thunk_rva;
            bi.handler_va = handler;
            bi.module = module;
            bi.ordinal = int(t);
            out.bound.push_back(bi);
            ++out.total;
            ++produced;
            if (handler)
                ++out.resolved;
            else
                out.unimpl.push_back("UNIMPL " + module + "!" +
                                     std::to_string(t));
        }
        if (produced == 0 && func_count)
            break; // not a real per-library entry
        if (nxt == 0 || nxt <= off) break;
        off = nxt;
    }
    (void)image_base; // thunk RVA + image_base is applied by the loader
    return out;
}

} // namespace rottr