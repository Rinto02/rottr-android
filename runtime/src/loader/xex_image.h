// xex_image.h - map an (already decrypted) XEX2 image into guest memory.
//
// The Xbox 360 is a big-endian PowerPC64 console. Guest pointers are 64-bit
// addresses in the 0x8000'0000 range. This module is pure and host-testable:
// it does not know about Android, Vulkan, or the recompiler.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace rottr {

// A load region copied from the XEX into guest memory.
struct XexSection {
    uint32_t rva;          // guest RVA (relative to image base)
    uint32_t size;         // bytes in file (raw size)
    uint32_t virtual_size; // bytes to zero-fill in memory
    std::vector<uint8_t> data;
};

// Parsed, decrypted XEX image ready to be mapped.
struct XexImage {
    uint32_t image_base = 0;
    uint32_t entry_rva = 0;
    uint32_t image_size = 0;
    std::vector<XexSection> sections;

    // Guest VA of the entry point.
    uint64_t entry_va() const { return uint64_t(image_base) + entry_rva; }
};

// Parse a decrypted XEX2 byte buffer. Returns false and fills `error` on a
// malformed image. `bytes` must already be decrypted (low entropy body).
bool parse_xex_image(const std::vector<uint8_t> &bytes, XexImage &out,
                     std::string &error);

// Convenience: read + parse a file from disk.
bool load_xex_image(const std::string &path, XexImage &out, std::string &error);

// Map a parsed XexImage into a flat guest memory buffer at image_base.
// Each section is copied at image_base+rva and zero-filled to virtual_size.
// Returns the total guest size needed (max end address - image_base).
uint64_t xex_map_guest(const XexImage &img, std::vector<uint8_t> &guest);

} // namespace rottr