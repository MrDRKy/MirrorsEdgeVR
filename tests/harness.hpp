#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
namespace th {
struct Case { const char* name; void (*fn)(); };
inline std::vector<Case>& Registry() { static std::vector<Case> r; return r; }
inline int& Failures() { static int f = 0; return f; }
inline const char*& Current() { static const char* c = ""; return c; }
struct Reg { Reg(const char* n, void (*f)()) { Registry().push_back({n, f}); } };
inline void Fail(const char* file, int line, const char* expr) {
    ++Failures();
    std::printf("  FAIL %s  (%s:%d)  %s\n", Current(), file, line, expr);
}
inline int RunAll() {
    int failed_cases = 0;
    for (auto& c : Registry()) {
        Current() = c.name;
        if (std::getenv("TH_TRACE")) std::fprintf(stderr, "> %s\n", c.name);   // TH_TRACE=1: имя текущего теста в stderr без буфера (поиск падения)
        int before = Failures();
        c.fn();
        if (Failures() != before) ++failed_cases;
    }
    std::printf("%d tests, %d failed cases, %d failed checks\n", (int)Registry().size(), failed_cases, Failures());
    return failed_cases ? 1 : 0;
}
}  // namespace th
#define TEST(name) static void name(); static th::Reg reg_##name(#name, name); static void name()
#define CHECK(c) do { if (!(c)) th::Fail(__FILE__, __LINE__, #c); } while (0)
#define CHECK_NEAR(a, b, eps) do { double _a = (a), _b = (b); if (!(std::fabs(_a - _b) <= (eps))) { char _buf[160]; std::snprintf(_buf, sizeof _buf, "%s ~ %s  (%g vs %g)", #a, #b, _a, _b); th::Fail(__FILE__, __LINE__, _buf); } } while (0)
