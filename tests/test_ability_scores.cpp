#include "test_framework.h"

#include "core/ability_scores.h"

TEST(ability_bounded_total_in_range) {
    dnd::Rng rng(3);
    for (int i = 0; i < 200; ++i) {
        const auto scores = dnd::rollBoundedUniform(72, 90, rng);
        CHECK(scores.has_value());
        if (!scores) continue;
        const int total = dnd::totalOf(*scores);
        CHECK(total >= 72 && total <= 90);
        for (int s : *scores) CHECK(s >= 3 && s <= 18);
    }
}

TEST(ability_bounded_handles_bad_bounds) {
    dnd::Rng rng(4);
    // Inverted bounds are swapped; out-of-range bounds are clamped.
    const auto swapped = dnd::rollBoundedUniform(80, 70, rng);
    CHECK(swapped.has_value());
    if (swapped) CHECK(dnd::totalOf(*swapped) >= 70 && dnd::totalOf(*swapped) <= 80);
    const auto clamped = dnd::rollBoundedUniform(0, 1000, rng);
    CHECK(clamped.has_value());
    // A near-impossible range gives up instead of looping forever.
    const auto extreme = dnd::rollBoundedUniform(108, 108, rng, 1000);
    CHECK(!extreme.has_value() || dnd::totalOf(*extreme) == 108);
}

TEST(ability_4d6_in_range) {
    dnd::Rng rng(5);
    for (int i = 0; i < 500; ++i)
        for (int s : dnd::roll4d6DropLowest(rng)) CHECK(s >= 3 && s <= 18);
}

TEST(ability_modifier) {
    CHECK(dnd::abilityModifier(10) == 0);
    CHECK(dnd::abilityModifier(11) == 0);
    CHECK(dnd::abilityModifier(12) == 1);
    CHECK(dnd::abilityModifier(9) == -1);
    CHECK(dnd::abilityModifier(8) == -1);
    CHECK(dnd::abilityModifier(3) == -4);
    CHECK(dnd::abilityModifier(18) == 4);
}
