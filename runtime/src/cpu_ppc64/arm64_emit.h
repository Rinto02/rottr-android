// arm64_emit.h - emit aarch64 machine code from lifted IR.
//
// Calling convention of an emitted block (a leaf function, AAPCS64):
//     void block(PpcContext *ctx /* x0 */, uint8_t *membase /* x1 */);
//   * Guest registers are NOT kept in host registers. Every guest access is a
//     load/store at [x0 + offsetof(PpcContext, ...)], through the scratch
//     registers x9..x15. So guest r30/r31/r18 cannot collide with the host
//     link register, zero register or platform register (task A7).
//   * Guest memory is big-endian. A guest address `a` is read at membase + a
//     and byte-swapped with rev/rev16. There is NO bounds check in emitted
//     code: the caller must map every address the guest can reach.
//   * The block ends with `ret`. ctx->pc holds the next guest pc (the branch
//     target, or the address after the last instruction on fall-through).
//   * x0, x1, x9..x15 are the only host registers touched; no stack use.
//
// Supported IR: integer ALU, loads/stores (+update forms), compares (CR),
// Rc record bit, addic/subfc carry, rotates, srawi/extsw, mflr/mtlr/mtctr and
// b/bc/bclr/bcctr. Floating-point IR is still refused (returns false).
#pragma once

#include "cpu_ppc64/ppc64_lift.h"

#include <cstdint>
#include <vector>

namespace rottr {

// Emit one IR instruction, appended to `out`. Non-branch ops continue to the
// next emitted word. Branch ops (Branch/BranchCond/BranchReg) emit their own
// terminal sequence (store ctx->pc, ret). Returns false for IR the emitter does
// not support; `out` is then left unchanged.
bool arm64_emit_ir(const IrInst &ir, std::vector<uint32_t> &out);

// Emit "ctx->pc = next_pc; ret" (the end of a block that falls through).
void arm64_emit_fallthrough(uint64_t next_pc, std::vector<uint32_t> &out);

// Emit a whole block: every IR op, then (if the last op is not a branch) the
// fall-through epilogue. A branch anywhere but last is refused. On failure
// `out` is left unchanged.
bool arm64_emit_block(const std::vector<IrInst> &block, std::vector<uint32_t> &out);

} // namespace rottr
