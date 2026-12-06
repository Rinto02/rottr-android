// decode_dump - read hex instruction words from stdin, print our decoded op name.
// Used by tools/decode_audit.py to compare the decoder against llvm-mc.
#include "cpu_ppc64/ppc64_decode.h"

#include <cstdio>

using namespace rottr;

int main() {
    unsigned w = 0;
    while (std::scanf("%x", &w) == 1) {
        const PpcInsn in = ppc_decode(w);
        std::printf("%s\n", in.op == PpcOp::Unknown ? "UNKNOWN" : ppc_op_name(in.op));
    }
    return 0;
}
