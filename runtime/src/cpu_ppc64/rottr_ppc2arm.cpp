// rottr_ppc2arm - CLI: compile a raw big-endian PPC64 basic block to AArch64.
//
// Reads big-endian PPC64 words from an input file (or stdin), decodes, lifts,
// and writes AArch64 instruction words (little-endian) to an output file (or
// stdout). This is the headless front-end used by CI and the Ghidra pipeline.
//
// Usage:
//   rottr_ppc2arm input.bin output.bin
//   rottr_ppc2arm -            # read stdin, write stdout
#include "cpu_ppc64/arm64_emit.h"
#include "cpu_ppc64/ppc64_decode.h"
#include "cpu_ppc64/ppc64_lift.h"

#include <cstdint>
#include <cstdio>
#include <vector>

using namespace rottr;

int main(int argc, char **argv) {
    const char *in_path = argc > 1 ? argv[1] : "-";
    const char *out_path = argc > 2 ? argv[2] : "-";

    std::FILE *in = (in_path[0] == '-' && in_path[1] == 0) ? stdin : std::fopen(in_path, "rb");
    if (!in) { std::fprintf(stderr, "cannot open %s\n", in_path); return 1; }
    std::fseek(in, 0, SEEK_END);
    long n = std::ftell(in);
    std::fseek(in, 0, SEEK_SET);
    if (n < 0) { std::fprintf(stderr, "cannot size input\n"); return 1; }
    std::vector<uint8_t> buf(static_cast<size_t>(n));
    size_t got = std::fread(buf.data(), 1, buf.size(), in);
    if (in != stdin) std::fclose(in);
    buf.resize(got);

    std::vector<uint32_t> ppc;
    for (size_t i = 0; i + 4 <= buf.size(); i += 4)
        ppc.push_back(ppc_read_be32(&buf[i]));

    std::vector<uint32_t> code;
    size_t ok = 0;
    bool ended_in_branch = false;
    size_t i = 0;
    for (; i < ppc.size();) {
        PpcInsn in2 = ppc_decode(ppc[i]);
        IrInst ir = ppc_lift(in2, uint32_t(i) * 4);
        std::vector<uint32_t> one;
        if (!arm64_emit_ir(ir, one)) {
            std::fprintf(stderr, "unsupported %s at +%zu\n", ppc_op_name(in2.op), i * 4);
            i += 1;
            continue;
        }
        code.insert(code.end(), one.begin(), one.end());
        ++ok;
        ++i;
        if (ir.op == IrOp::Branch || ir.op == IrOp::BranchReg ||
            ir.op == IrOp::BranchCond) {
            ended_in_branch = true;
            break;
        }
    }
    if (!ended_in_branch && ok)
        arm64_emit_fallthrough(uint64_t(i) * 4, code);

    std::FILE *out = (out_path[0] == '-' && out_path[1] == 0) ? stdout : std::fopen(out_path, "wb");
    if (!out) { std::fprintf(stderr, "cannot open %s\n", out_path); return 1; }
    for (uint32_t w : code) {
        uint8_t b[4] = {uint8_t(w), uint8_t(w >> 8), uint8_t(w >> 16), uint8_t(w >> 24)};
        std::fwrite(b, 1, 4, out);
    }
    if (out != stdout) std::fclose(out);
    std::fprintf(stderr, "lifted %zu/%zu instructions -> %zu arm64 words\n",
                 ok, ppc.size(), code.size());
    return 0;
}