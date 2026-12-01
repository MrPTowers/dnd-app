#pragma once

#include <cstdio>
#include <vector>

// Tiny dependency-free test harness. Use TEST(name) { CHECK(cond); }.
namespace testing {
struct TestCase {
    const char* name;
    void (*fn)();
};
inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}
inline int& failures() {
    static int count = 0;
    return count;
}
} // namespace testing

#define TEST(name)                                                                                                     \
    static void name();                                                                                                \
    static const bool name##_registered = (testing::registry().push_back({#name, name}), true);                        \
    static void name()

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "  %s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                            \
            ++testing::failures();                                                                                     \
        }                                                                                                              \
    } while (0)
