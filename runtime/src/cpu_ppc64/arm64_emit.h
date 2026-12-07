// arm64_emit.h - emit aarch64 machine code from lifted IR.
//
// This is the back-end of the static recompiler: it turns the target-neutral
// IR into real AArch64 instructions (little-endian 32-bit words). The encoder
// is pure and host-testable; produced bytes are checked in tests by decoding
// them back.
//
// Calling convention of emitted code (A7): a block is entered with
// x0 = PpcContext* and leaves with `ret`. The block keeps that pointer in x28
// and reads/writes guest registers ONLY in memory, so guest rN can never
// collide with a host register (guest r30 used to land in the arm64 link
// register x30, guest r31 in xzr).
#pragma once

#include "cpu_ppc64/ppc64_lift.h"

#include <cstdint>
#include <vector>

namespace rottr {

// Emit one IR instruction as AArch64 words appended to `out`. The words assume
// x28 already holds the PpcContext pointer (arm64_emit_block emits that move).
// Returns false for IR the emitter does not yet support; `out` is unchanged in
// that case.
bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out);

// Convenience: emit a whole block: `mov x28, x0`, the instructions, `ret`.
// On failure `out` is unchanged.
bool arm64_emit_block(const std::vector<IrInst> &block, std::vector<uint32_t> &out);

} // namespace rottr
