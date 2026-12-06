// ppc_context.h - the guest CPU state of the Xbox 360's PowerPC64 core.
//
// Everything a recompiled block or the interpreter reads and writes lives in
// this one plain struct: it is passed by pointer, never kept in host registers,
// so no guest register can collide with a host register (e.g. guest r31 with
// the arm64 xzr).
#pragma once

#include <cstdint>

namespace rottr {

// One 4-bit condition-register field (CR0..CR7).
struct CrField {
    uint8_t lt = 0; // less than
    uint8_t gt = 0; // greater than
    uint8_t eq = 0; // equal
    uint8_t so = 0; // summary overflow
};

// The XER bits this recompiler models. Real XER has more fields; they are
// added here as the instructions that use them are implemented.
struct PpcXer {
    uint8_t so = 0; // summary overflow
    uint8_t ov = 0; // overflow
    uint8_t ca = 0; // carry
};

// A 128-bit vector register (Xenon VMX128; v0..v127).
struct Vec128 {
    uint32_t w[4] = {0, 0, 0, 0};
};

struct PpcContext {
    uint64_t r[32] = {};    // GPRs r0..r31 (64-bit)
    double f[32] = {};      // FPRs f0..f31
    Vec128 v[128] = {};     // vector registers v0..v127
    CrField cr[8] = {};     // condition register fields CR0..CR7

    uint64_t lr = 0;        // link register
    uint64_t ctr = 0;       // count register
    PpcXer xer = {};        // XER (carry / overflow)
    uint32_t fpscr = 0;     // floating-point status and control

    uint64_t pc = 0;        // guest instruction address
};

} // namespace rottr
