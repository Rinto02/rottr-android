#include "cpu_ppc64/arm64_exec.h"

#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace rottr {

namespace {
// stp x28, x30, [sp, #-16]!  /  ldp x28, x30, [sp], #16
constexpr uint32_t kStpX28X30 = 0xA9BF7BFDu;
constexpr uint32_t kLdpX28X30 = 0xA8C17BFDu;
constexpr uint32_t kRet = 0xD65F03C0u;
} // namespace

bool arm64_execute(const std::vector<uint32_t> &code, PpcContext &ctx) {
    if (code.empty())
        return false;

    // The block is a function: x0 = PpcContext*, and it ends in `ret`. Its own
    // prologue (`mov x28, x0`) sets up the context register, so the host only
    // has to preserve x28/x30 around the call.
    // A block's final `ret` (the end of a block, or the `blr` of a returning
    // leaf) must not return to the host directly: that would leave our stack
    // frame pushed. It becomes a `b <epilogue>` instead.
    std::vector<uint32_t> body = code;
    // Trailing returns are the block's own (`blr` lifts to `ret`, and
    // arm64_emit_block appends one more), so strip the whole run.
    size_t body_len = body.size();
    while (body_len > 0 && body[body_len - 1] == kRet)
        --body_len;
    const bool repoint_return = body_len != body.size();
    body.resize(body_len);

    std::vector<uint32_t> prog;
    prog.reserve(body.size() + 4);
    prog.push_back(kStpX28X30);
    prog.insert(prog.end(), body.begin(), body.end());
    if (repoint_return) {
        // `b` targets are PC-relative in instruction words. This placeholder is
        // the last word before the epilogue, so the epilogue follows it.
        prog.push_back(0x14000000u | 1u);
    }
    prog.push_back(kLdpX28X30);
    prog.push_back(kRet);

    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    const size_t bytes = prog.size() * sizeof(uint32_t);
    const size_t alloc = ((bytes + page - 1) / page) * page;
    void *mem = mmap(nullptr, alloc, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return false;
    std::memcpy(mem, prog.data(), bytes);
    if (mprotect(mem, alloc, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, alloc);
        return false;
    }
    using Fn = void (*)(PpcContext *);
    Fn fn = reinterpret_cast<Fn>(mem);
    fn(&ctx);
    munmap(mem, alloc);
    return true;
}

} // namespace rottr
