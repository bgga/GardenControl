// Minimal self-contained test framework (no exceptions; failures are counted, REQUIRE returns).
#pragma once

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace gctest {

struct Case {
    const char* name;
    std::function<void()> fn;
};

std::vector<Case>& registry();
extern int g_failures;
extern const char* g_current;

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline void report(const char* file, int line, const std::string& msg) {
    ++g_failures;
    std::fprintf(stderr, "  FAIL [%s] %s:%d: %s\n", g_current, file, line, msg.c_str());
}

template <typename A, typename B>
std::string fmt_eq(const char* ea, const char* eb, const A& a, const B& b) {
    return std::string(ea) + " == " + eb + "  (" + std::to_string(a) + " vs " + std::to_string(b) + ")";
}
inline std::string fmt_eq(const char* ea, const char* eb, const std::string& a, const std::string& b) {
    return std::string(ea) + " == " + eb + "  (\"" + a + "\" vs \"" + b + "\")";
}
inline std::string fmt_eq(const char* ea, const char* eb, const char* a, const char* b) {
    return fmt_eq(ea, eb, std::string(a ? a : "(null)"), std::string(b ? b : "(null)"));
}
inline std::string fmt_eq(const char* ea, const char* eb, const std::string& a, const char* b) {
    return fmt_eq(ea, eb, a, std::string(b));
}
inline std::string fmt_eq(const char* ea, const char* eb, const char* a, const std::string& b) {
    return fmt_eq(ea, eb, std::string(a), b);
}

}  // namespace gctest

#define GC_CAT2(a, b) a##b
#define GC_CAT(a, b) GC_CAT2(a, b)
#define TEST(name)                                                                       \
    static void GC_CAT(test_fn_, __LINE__)();                                            \
    static gctest::Registrar GC_CAT(test_reg_, __LINE__)(name, GC_CAT(test_fn_, __LINE__)); \
    static void GC_CAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) gctest::report(__FILE__, __LINE__, "CHECK(" #cond ")"); \
    } while (0)

#define REQUIRE(cond)                                                    \
    do {                                                                 \
        if (!(cond)) {                                                   \
            gctest::report(__FILE__, __LINE__, "REQUIRE(" #cond ")");    \
            return;                                                      \
        }                                                                \
    } while (0)

#define CHECK_EQ(a, b)                                                          \
    do {                                                                        \
        auto _va = (a);                                                         \
        auto _vb = (b);                                                         \
        if (!(_va == _vb)) gctest::report(__FILE__, __LINE__, gctest::fmt_eq(#a, #b, _va, _vb)); \
    } while (0)
