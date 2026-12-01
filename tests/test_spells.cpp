#include "test_framework.h"

#include "core/spells.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

TEST(spells_pick_distinct_and_count) {
    dnd::Rng rng(6);
    const dnd::SpellList all = {"A", "B", "C", "D", "E", "F", "G", "H"};
    for (int i = 0; i < 100; ++i) {
        const auto picked = dnd::pickSpells(all, 5, rng);
        CHECK(picked.size() == 5);
        CHECK(std::set<std::string>(picked.begin(), picked.end()).size() == 5);
        for (const auto& p : picked) CHECK(std::find(all.begin(), all.end(), p) != all.end());
    }
}

TEST(spells_pick_more_than_available) {
    dnd::Rng rng(7);
    CHECK(dnd::pickSpells({"A", "B"}, 10, rng).size() == 2);
    CHECK(dnd::pickSpells({"A", "B"}, -1, rng).empty());
    CHECK(dnd::pickSpells({}, 3, rng).empty());
}

TEST(spells_add_rejects_duplicates_and_blank) {
    dnd::SpellList list = {"Shield"};
    CHECK(!dnd::addSpell(list, "  shield "));
    CHECK(!dnd::addSpell(list, "   "));
    CHECK(dnd::addSpell(list, " Fireball "));
    CHECK(list.size() == 2 && list[1] == "Fireball");
}

TEST(spells_load_save_round_trip) {
    const std::string path = "test_spells.txt";
    {
        std::ofstream out(path);
        out << "Shield\n\n  Mage Armor  \r\n";
    }
    const auto loaded = dnd::loadSpellList(path);
    CHECK(loaded.has_value());
    if (loaded) {
        CHECK(loaded->size() == 2);
        CHECK((*loaded)[1] == "Mage Armor");
        CHECK(dnd::saveSpellList(path, *loaded));
        CHECK(dnd::loadSpellList(path) == loaded);
    }
    std::remove(path.c_str());
    CHECK(!dnd::loadSpellList("does/not/exist.txt").has_value());
}

TEST(spells_list_files) {
    namespace fs = std::filesystem;
    const std::string dir = "test_spell_lists";
    fs::remove_all(dir);
    fs::create_directories(dir);
    CHECK(dnd::listSpellListNames(dir).empty());
    CHECK(dnd::saveSpellList(dnd::spellListPath(dir, "wizard"), {"Shield"}));
    CHECK(dnd::saveSpellList(dnd::spellListPath(dir, "Cleric"), {"Bless"}));
    { std::ofstream(dir + "/notes.md") << "x"; }
    CHECK((dnd::listSpellListNames(dir) == std::vector<std::string>{"Cleric", "wizard"}));
    CHECK(dnd::listSpellListNames("does/not/exist").empty());
    fs::remove_all(dir);
}

TEST(spells_valid_list_names) {
    CHECK(dnd::isValidListName("Elara the Wizard"));
    CHECK(dnd::isValidListName("Cleric-2"));
    CHECK(!dnd::isValidListName(""));
    CHECK(!dnd::isValidListName(" padded"));
    CHECK(!dnd::isValidListName("a/b"));
    CHECK(!dnd::isValidListName("a\\b"));
    CHECK(!dnd::isValidListName("what?"));
    CHECK(!dnd::isValidListName(".."));
    CHECK(!dnd::isValidListName(std::string(65, 'a')));
}
