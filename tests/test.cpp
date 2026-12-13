#include "test_framework.h"

#include <cstdio>
#include <cstring>

// ./dnd_tests runs every test; ./dnd_tests invite handout runs only the tests whose names contain one of the words.
int main(int argc, char** argv) {
    int failedTests = 0, ran = 0;
    for (const auto& test : testing::registry()) {
        bool wanted = argc < 2;
        for (int i = 1; i < argc && !wanted; ++i) wanted = std::strstr(test.name, argv[i]) != nullptr;
        if (!wanted) continue;
        ++ran;
        const int before = testing::failures();
        test.fn();
        const bool ok = testing::failures() == before;
        if (!ok) ++failedTests;
        std::printf("[%s] %s\n", ok ? " OK " : "FAIL", test.name);
        std::fflush(stdout); // a crash in the next test still shows which one it was (CI logs)
    }
    std::printf("\n%d tests, %d failed\n", ran, failedTests);
    return failedTests == 0 ? 0 : 1;
}
