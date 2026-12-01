#include "test_framework.h"

#include "core/text.h"

TEST(text_basics) {
    CHECK(dnd::trim("  a b \r\n") == "a b");
    CHECK(dnd::trim("   ").empty());
    CHECK(dnd::toLower("FiReBaLL") == "fireball");
    CHECK(dnd::equalsIgnoreCase("Shield", "sHIELD"));
    CHECK(!dnd::equalsIgnoreCase("Shield", "Shields"));
    CHECK(dnd::containsIgnoreCase("Magic Missile", "MISS"));
    CHECK(dnd::containsIgnoreCase("anything", ""));
    CHECK(!dnd::containsIgnoreCase("Shield", "fire"));
}

TEST(text_fuzzy_score) {
    CHECK(dnd::fuzzyScore("Roll Hard DC", "rhd") > 0);
    CHECK(dnd::fuzzyScore("Roll Hard DC", "hard dc") > 0);
    CHECK(dnd::fuzzyScore("Roll Hard DC", "xyz") == -1);
    CHECK(dnd::fuzzyScore("Roll Hard DC", "cd") == -1); // order matters
    CHECK(dnd::fuzzyScore("anything", "") == 0);
    // Word starts and consecutive matches rank higher.
    CHECK(dnd::fuzzyScore("Generate names", "gen") > dnd::fuzzyScore("Open settings", "gen"));
    CHECK(dnd::fuzzyScore("Loot", "loot") > dnd::fuzzyScore("Load other things", "loot"));
}
