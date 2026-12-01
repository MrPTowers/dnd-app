#include "test_framework.h"

#include "core/difficulty.h"

TEST(difficulty_2014_multipliers) {
    CHECK(dnd::encounterMultiplier(1, 4) == 1.0);
    CHECK(dnd::encounterMultiplier(2, 4) == 1.5);
    CHECK(dnd::encounterMultiplier(6, 4) == 2.0);
    CHECK(dnd::encounterMultiplier(7, 4) == 2.5);
    CHECK(dnd::encounterMultiplier(15, 4) == 4.0);
    CHECK(dnd::encounterMultiplier(1, 2) == 1.5); // small party: one step up
    CHECK(dnd::encounterMultiplier(15, 2) == 5.0);
    CHECK(dnd::encounterMultiplier(1, 6) == 0.5); // large party: one step down
}

TEST(difficulty_2014_rating) {
    // DMG example: party of four level 3s (Easy 300, Medium 600, Hard 900, Deadly 1600).
    // A bugbear (200) and three hobgoblins (100 each) = 500 XP, x2 = 1000 adjusted -> Hard.
    const auto r = dnd::rateEncounter({3, 3, 3, 3}, {200, 100, 100, 100}, 2014);
    CHECK(r.thresholds == std::vector<int>({300, 600, 900, 1600}));
    CHECK(r.totalXp == 500 && r.multiplier == 2.0 && r.adjustedXp == 1000);
    CHECK(r.rating == 2 && dnd::difficultyLabel(2014, r.rating) == "Hard");
    const auto trivial = dnd::rateEncounter({5, 5, 5, 5}, {25}, 2014);
    CHECK(trivial.rating == -1 && dnd::difficultyLabel(2014, trivial.rating) == "Trivial");
    const auto deadly = dnd::rateEncounter({1}, {200}, 2014);
    CHECK(deadly.rating == 3);
}

TEST(difficulty_2024_rating) {
    const auto r = dnd::rateEncounter({5, 5, 5, 5}, {1800, 450}, 2024);
    CHECK(r.thresholds == std::vector<int>({2000, 3000, 4400}));
    CHECK(r.multiplier == 1.0 && r.adjustedXp == 2250);
    CHECK(r.rating == 0 && dnd::difficultyLabel(2024, r.rating) == "Low");
    const auto high = dnd::rateEncounter({1, 1, 1, 1}, {450}, 2024);
    CHECK(high.rating == 2 && dnd::difficultyLabel(2024, 2) == "High");
}

TEST(difficulty_empty_and_clamped) {
    CHECK(dnd::rateEncounter({}, {100}, 2014).rating == -1);
    CHECK(dnd::rateEncounter({3}, {}, 2014).rating == -1);
    const auto clamped = dnd::rateEncounter({0, 25}, {}, 2024);
    CHECK(clamped.thresholds[0] == 50 + 6400);
}
