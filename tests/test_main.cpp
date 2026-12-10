#include <chrono>

#include "testing.hpp"

namespace gctest {
std::vector<Case>& registry() {
    static std::vector<Case> r;
    return r;
}
int g_failures = 0;
const char* g_current = "";
}  // namespace gctest

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    if (filter && std::strcmp(filter, "--list") == 0) {
        for (auto& c : gctest::registry()) std::printf("%s\n", c.name);
        return 0;
    }
    int run = 0, failed_cases = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (auto& c : gctest::registry()) {
        if (filter && !std::strstr(c.name, filter)) continue;
        gctest::g_current = c.name;
        int before = gctest::g_failures;
        c.fn();
        ++run;
        bool ok = gctest::g_failures == before;
        if (!ok) ++failed_cases;
        std::printf("[%s] %s\n", ok ? " OK " : "FAIL", c.name);
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("\n%d test cases, %d failed, %d failed checks (%.0f ms)\n", run, failed_cases, gctest::g_failures, ms);
    return failed_cases == 0 && run > 0 ? 0 : 1;
}
