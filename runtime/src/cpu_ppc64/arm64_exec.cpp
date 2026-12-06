#include "cpu_ppc64/arm64_exec.h"

#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace rottr {

namespace {
// LDR Xt, [Xn, #imm]  (64-bit, imm scaled by 8, imm12)
uint32_t ldr(int rt, int rn, uint16_t imm12) {
    return 0xF9400000u | (uint32_t(imm12) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
// STR Xt, [Xn, #imm]
uint32_t str(int rt, int rn, uint16_t imm12) {
    return 0xF9000000u | (uint32_t(imm12) << 10) | (uint32_t(rn) << 5) | uint32_t(rt);
}
constexpr uint32_t kRet = 0xD65F03C0u;
} // namespace

bool arm64_execute(const std::vector<uint32_t> &code, Arm64Regs &regs) {
    if (code.empty())
        return false;

    // Build: prologue (load x1..x15 from the struct, keeping the pointer in
    // x16), the block, epilogue (store x1..x15 back), ret. x0 carries the
    // struct pointer on entry (AAPCS64). We move it to x16 and reload x0 too.
    std::vector<uint32_t> prog;
    prog.push_back(0xAA0003F0u); // mov x16, x0  (orr x16, xzr, x0)
    for (int i = 0; i <= 15; ++i)
        prog.push_back(ldr(i, 16, uint16_t(i))); // x[i] = [x16 + i*8]
    // The block, with its final `br x30` turned into a jump to the epilogue is
    // not expressible; instead we keep `br x30` and set x30 to the epilogue by
    // appending the epilogue inline and branching over it is impossible. So we
    // require the block to end in `br x30` and we place the epilogue at a fixed
    // offset by replacing `br x30` with `b <epilogue>` (same image, relative).
    std::vector<uint32_t> body = code;
    const size_t epilogue_index = prog.size() + body.size();
    if (body.back() == 0xD61F03C0u) { // br x30 -> b epilogue
        // PC-relative branch in instructions (imm26 = (target - pc)/4).
        int64_t delta = int64_t(epilogue_index) -
                        int64_t(prog.size() + body.size() - 1);
        body.back() = 0x14000000u | (uint32_t(delta & 0x3FFFFFF));
    }
    prog.insert(prog.end(), body.begin(), body.end());
    for (int i = 0; i <= 15; ++i)
        prog.push_back(str(i, 16, uint16_t(i))); // [x16 + i*8] = x[i]
    prog.push_back(kRet);

    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    size_t bytes = prog.size() * sizeof(uint32_t);
    size_t alloc = ((bytes + page - 1) / page) * page;
    void *mem = mmap(nullptr, alloc, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return false;
    std::memcpy(mem, prog.data(), bytes);
    if (mprotect(mem, alloc, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, alloc);
        return false;
    }
    using Fn = void (*)(Arm64Regs *);
    Fn fn = reinterpret_cast<Fn>(mem);
    fn(&regs);
    munmap(mem, alloc);
    return true;
}

} // namespace rottr