#include "cpu_ppc64/arm64_exec.h"

#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace rottr {

bool arm64_execute(const std::vector<uint32_t> &code, PpcContext &ctx,
                   uint8_t *membase) {
#if !defined(__aarch64__)
    (void)code; (void)ctx; (void)membase;
    return false;
#else
    if (code.empty())
        return false;
    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    const size_t bytes = code.size() * sizeof(uint32_t);
    const size_t alloc = ((bytes + page - 1) / page) * page;
    void *mem = mmap(nullptr, alloc, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return false;
    std::memcpy(mem, code.data(), bytes);
    if (mprotect(mem, alloc, PROT_READ | PROT_EXEC) != 0) {
        munmap(mem, alloc);
        return false;
    }
    // The instruction cache is not coherent with the data cache on arm64.
    __builtin___clear_cache(static_cast<char *>(mem),
                            static_cast<char *>(mem) + bytes);
    using Fn = void (*)(PpcContext *, uint8_t *);
    reinterpret_cast<Fn>(mem)(&ctx, membase);
    munmap(mem, alloc);
    return true;
#endif
}

} // namespace rottr
