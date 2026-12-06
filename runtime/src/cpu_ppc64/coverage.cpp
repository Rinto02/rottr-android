// coverage.cpp - decode a raw PPC64 binary and report opcode coverage.
// Skips nothing; tallies Unknown vs known so we can find decoder gaps.
#include "cpu_ppc64/ppc64_decode.h"
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>

using namespace rottr;

int main(int argc, char **argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: coverage file.bin\n"); return 1; }
    std::FILE *f = std::fopen(argv[1], "rb");
    if (!f) { std::perror("open"); return 1; }
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> b(static_cast<size_t>(n));
    std::fread(b.data(), 1, b.size(), f); std::fclose(f);
    std::map<int, uint64_t> unknown;
    uint64_t total = 0, unk = 0;
    for (size_t i = 0; i + 4 <= b.size(); i += 4) {
        uint32_t w = ppc_read_be32(&b[i]);
        PpcInsn in = ppc_decode(w);
        ++total;
        if (in.op == PpcOp::Unknown) { ++unk; unknown[w >> 26]++; }
    }
    std::printf("words=%llu unknown=%llu (%.1f%%)\n",
                (unsigned long long)total, (unsigned long long)unk,
                total ? 100.0 * unk / total : 0.0);
    std::printf("unknown primary opcodes:\n");
    for (auto &kv : unknown)
        std::printf("  op %2d : %llu\n", kv.first, (unsigned long long)kv.second);
    return 0;
}