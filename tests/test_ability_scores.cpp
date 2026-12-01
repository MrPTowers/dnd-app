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

TEST(ability_point_buy) {
    CHECK(dnd::pointBuyCost(8) == 0 && dnd::pointBuyCost(13) == 5 && dnd::pointBuyCost(14) == 7);
    CHECK(dnd::pointBuyCost(15) == 9 && dnd::pointBuyCost(16) == -1 && dnd::pointBuyCost(7) == -1);
    CHECK(dnd::pointBuyTotal({15, 15, 15, 8, 8, 8}) == 27);
    CHECK(dnd::pointBuyTotal(dnd::kStandardArray) == 27); // the standard array is a legal 27-point buy
    CHECK(dnd::pointBuyTotal({16, 8, 8, 8, 8, 8}) == -1);
}

TEST(ability_bonuses_and_ancestries) {
    const auto& list = dnd::ancestries2014();
    bool halfElf = false;
    for (const auto& a : list)
        if (a.name == "Half-Elf") halfElf = a.fixed[5] == 2 && a.freeChoices == 2;
    CHECK(halfElf);
    const auto final = dnd::applyBonuses({15, 14, 13, 12, 10, 19}, {2, 0, 1, 0, 0, 2});
    CHECK(final[0] == 17 && final[2] == 14 && final[5] == 20); // capped at 20
}

TEST(ability_scores_into_note) {
    const std::string note = "---\ntags:\n  - pc\nstr: 10\n---\n# Elm\n\nBody stays.\n";
    const dnd::AbilityScores scores = {15, 14, 13, 12, 10, 8};
    const auto conflicts = dnd::conflictingScores(note, scores);
    CHECK(conflicts.size() == 1 && conflicts[0] == "STR");
    const std::string updated = dnd::scoresIntoNote(note, scores);
    CHECK(updated.find("str: 15") != std::string::npos && updated.find("cha: 8") != std::string::npos);
    CHECK(updated.find("  - pc") != std::string::npos && updated.find("Body stays.") != std::string::npos);
    CHECK(dnd::conflictingScores(updated, scores).empty());
}
