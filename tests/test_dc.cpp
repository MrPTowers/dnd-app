#include "test_framework.h"

#include "core/dc.h"

TEST(dc_within_deviation_of_base) {
    dnd::Rng rng(1);
    for (auto d : dnd::kAllDifficulties) {
        if (d == dnd::Difficulty::Impossible) continue;
        for (int i = 0; i < 500; ++i) {
            const int dc = dnd::rollDC(d, rng);
            CHECK(dc >= dnd::baseDC(d) - dnd::kDCDeviation);
            CHECK(dc <= dnd::baseDC(d) + dnd::kDCDeviation);
        }
    }
}

TEST(dc_impossible_is_always_30) {
    dnd::Rng rng(2);
    for (int i = 0; i < 100; ++i) CHECK(dnd::rollDC(dnd::Difficulty::Impossible, rng) == 30);
}

TEST(dc_bases) {
    CHECK(dnd::baseDC(dnd::Difficulty::Easy) == 5);
    CHECK(dnd::baseDC(dnd::Difficulty::VeryHard) == 25);
}
