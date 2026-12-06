// arm64_emit.h - emit aarch64 machine code from lifted IR.
//
// This is the back-end of the static recompiler: it turns the target-neutral
// IR into real AArch64 instructions (little-endian 32-bit words). The encoder
// is pure and host-testable; produced bytes are checked in tests by decoding
// them back. Register allocation here is a simple fixed mapping rN -> xN.
#pragma once

#include "cpu_ppc64/ppc64_lift.h"

#include <cstdint>
#include <vector>

namespace rottr {

// Emit one IR instruction as one or more AArch64 words appended to `out`.
// Guest PC is used only for branch fixups (not resolved here). Returns false
// for IR the emitter does not yet support.
bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out);

// Convenience: emit a whole block.
bool arm64_emit_block(const std::vector<IrInst> &block, std::vector<uint32_t> &out);

} // namespace rottr