#include "test_framework.h"

int main() {
    int failedTests = 0;
    for (const auto& test : testing::registry()) {
        const int before = testing::failures();
        test.fn();
        const bool ok = testing::failures() == before;
        if (!ok) ++failedTests;
        std::printf("[%s] %s\n", ok ? " OK " : "FAIL", test.name);
    }
    std::printf("\n%zu tests, %d failed\n", testing::registry().size(), failedTests);
    return failedTests == 0 ? 0 : 1;
}
