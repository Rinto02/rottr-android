// ppc_memory.h - big-endian guest memory access.
//
// The guest is a PowerPC: every multi-byte load/store is big-endian. All
// guest memory traffic goes through these helpers so native byte order never
// leaks into the interpreter or the emitted code.
#pragma once

#include <cstdint>

namespace rottr {

// Assemble a big-endian value from n bytes (n = 1, 2, 4 or 8).
inline uint64_t be_load(const uint8_t *p, unsigned n) {
    uint64_t v = 0;
    for (unsigned i = 0; i < n; ++i)
        v = (v << 8) | uint64_t(p[i]);
    return v;
}

// Write the low n bytes of v in big-endian order.
inline void be_store(uint8_t *p, unsigned n, uint64_t v) {
    for (unsigned i = 0; i < n; ++i)
        p[n - 1 - i] = uint8_t(v >> (8 * i));
}

inline bool be_size_ok(unsigned n) {
    return n == 1 || n == 2 || n == 4 || n == 8;
}

// A bounds-checked big-endian view of a guest memory region. Out-of-range or
// odd-sized accesses are refused instead of touching host memory.
struct BigEndianMem {
    uint8_t *data = nullptr;
    uint64_t size = 0;

    BigEndianMem() = default;
    BigEndianMem(void *base, uint64_t n)
        : data(static_cast<uint8_t *>(base)), size(n) {}

    bool valid(uint64_t addr, unsigned n) const {
        return data != nullptr && be_size_ok(n) && n <= size && addr <= size - n;
    }

    // Returns 0 for an invalid access (callers that care check valid()).
    uint64_t load(uint64_t addr, unsigned n) const {
        if (!valid(addr, n))
            return 0;
        return be_load(data + addr, n);
    }

    // Returns false and writes nothing if the access is out of range.
    bool store(uint64_t addr, unsigned n, uint64_t v) {
        if (!valid(addr, n))
            return false;
        be_store(data + addr, n, v);
        return true;
    }
};

} // namespace rottr
