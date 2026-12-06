// Minimal dependency-free test harness for the host build.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>

namespace rottrtest {
inline int &failures() { static int f = 0; return f; }
inline int &checks() { static int c = 0; return c; }

inline void ok(bool cond, const char *expr, const char *file, int line) {
    ++checks();
    if (!cond) {
        ++failures();
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
    }
}

inline int report(const char *name) {
    std::printf("%s: %d checks, %d failures\n", name, checks(), failures());
    return failures() == 0 ? 0 : 1;
}
} // namespace rottrtest

#define CHECK(cond) rottrtest::ok((cond), #cond, __FILE__, __LINE__)

#define TEST_MAIN(name)                                                        \
    int main() {                                                               \
        run();                                                                 \
        return rottrtest::report(name);                                        \
    }