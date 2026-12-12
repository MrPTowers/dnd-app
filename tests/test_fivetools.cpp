#include "test_framework.h"

#include "core/dice.h"
#include "core/fivetools.h"

#include <algorithm>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace {
const std::string kDataDir = std::string(DND_TEST_FIXTURES) + "/5etools";
}

TEST(dice_expressions) {
    dnd::Rng rng(11);
    for (int i = 0; i < 200; ++i) {
        const auto a = dnd::rollDice("3d6", rng);
        CHECK(a && *a >= 3 && *a <= 18);
        const auto b = dnd::rollDice("6d6*100", rng);
        CHECK(b && *b >= 600 && *b <= 3600 && *b % 100 == 0);
        const auto c = dnd::rollDice("1d4-1", rng);
        CHECK(c && *c >= 0 && *c <= 3);
        const auto d = dnd::rollDice("d20 + 5", rng);
        CHECK(d && *d >= 6 && *d <= 25);
    }
    CHECK(dnd::rollDice("7", rng) == 7);
    CHECK(dnd::rollDice("2*3+1", rng) == 7);
    CHECK(!dnd::rollDice("", rng));
    CHECK(!dnd::rollDice("3d", rng));
    CHECK(!dnd::rollDice("1d6 banana", rng));
    CHECK(!dnd::rollDice("1d0", rng));
}

TEST(fivetools_strip_tags) {
    CHECK(dnd::stripTags("{@item Azurite} (opaque)") == "Azurite (opaque)");
    CHECK(dnd::stripTags("{@item Bead of Nourishment|XDMG}") == "Bead of Nourishment");
    CHECK(dnd::stripTags("a {@item Spell Scroll (1st Level)|DMG|scroll} b") == "a scroll b");
    CHECK(dnd::stripTags("{@b bold {@i nested}} end") == "bold nested end");
    CHECK(dnd::stripTags("no tags") == "no tags");
    CHECK(dnd::stripTags("broken {@item x") == "broken {@item x");
    CHECK(dnd::stripSource("Horn of Valhalla, Silver|DMG") == "Horn of Valhalla, Silver");
}

TEST(fivetools_parse_loot_fixture) {
    const auto text = dnd::readTextFile(kDataDir + "/loot.json");
    CHECK(text.has_value());
    if (!text) return;
    std::string error;
    const auto loot = dnd::parseLoot(*text, error);
    CHECK(loot.has_value());
    if (!loot) return;
    CHECK(loot->individual.size() == 2);
    const auto* tier2 = loot->findIndividual("DMG", 7);
    CHECK(tier2 && tier2->name == "Challenge 5-10");
    CHECK(tier2 && tier2->rows[0].coins.at("gp") == "4d6*10");
    const auto* hoard = loot->findHoard("DMG", 3);
    CHECK(hoard && hoard->coins.size() == 2 && hoard->rows.size() == 2);
    if (hoard) {
        const auto& row = hoard->rows[1];
        CHECK(row.gems && row.gems->type == 10 && row.gems->amount == "2d6");
        CHECK(row.artObjects && row.artObjects->type == 25);
        CHECK(row.magicItems.size() == 1 && row.magicItems[0].table == "A");
    }
    const auto* gems = loot->findGems("DMG", 10);
    CHECK(gems && gems->entries[0] == "Azurite (opaque mottled deep blue)");
    const auto* table = loot->findMagicItemTable("DMG", "A");
    CHECK(table && table->rows.size() == 4);
    if (table) {
        CHECK(table->rows[0].item == "Potion of Healing");
        CHECK(table->rows[1].chooseKind == "fromGroup" && table->rows[1].item == "Potion of Resistance");
        CHECK(table->rows[2].choices.size() == 2 && table->rows[2].choices[1] == "Horn of Valhalla, Brass");
        CHECK(table->rows[3].subtable.size() == 2 && table->rows[3].subtable[0].max == 1);
    }
    CHECK(!loot->findHoard("XDMG", 3));
}

TEST(fivetools_parse_rejects_bad_input) {
    std::string error;
    CHECK(!dnd::parseLoot("{not json", error) && !error.empty());
    CHECK(!dnd::parseLoot("{\"foo\": 1}", error));
    CHECK(!dnd::parseItems("[]", error));
    CHECK(!dnd::parseSpellFile("{}", error));
}

TEST(fivetools_parse_items_fixture) {
    std::string error;
    const auto text = dnd::readTextFile(kDataDir + "/items.json");
    CHECK(text.has_value());
    if (!text) return;
    const auto items = dnd::parseItems(*text, error);
    CHECK(items.has_value());
    if (!items) return;
    CHECK(items->items.size() == 4);
    const auto* potion = items->find("potion of healing", "XDMG");
    CHECK(potion && potion->source == "XDMG" && potion->type == "P");
    const auto* dmgPotion = items->find("Potion of Healing", "DMG");
    CHECK(dmgPotion && dmgPotion->valueCp == 5000 && dmgPotion->rarity == "common");
    CHECK(items->find("Abacus", "MISSING") != nullptr);
    CHECK(items->groups.at("Potion of Resistance").size() == 2);
}

TEST(fivetools_load_data_dir) {
    const auto data = dnd::loadFiveToolsData(kDataDir);
    CHECK(data.loot.has_value());
    CHECK(data.items.has_value());
    CHECK(data.spells.size() == 3);
    // spells-missing.json is listed in the index but absent -> one warning.
    CHECK(data.warnings.size() == 1);
    const auto fireball =
        std::find_if(data.spells.begin(), data.spells.end(), [](const dnd::Spell& s) { return s.name == "Fireball"; });
    CHECK(fireball != data.spells.end());
    if (fireball != data.spells.end()) {
        CHECK(fireball->level == 3 && fireball->school == "Evocation");
        CHECK((fireball->classes == std::vector<std::string>{"Sorcerer", "Wizard"}));
    }
    const auto shield =
        std::find_if(data.spells.begin(), data.spells.end(), [](const dnd::Spell& s) { return s.name == "Shield"; });
    CHECK(shield != data.spells.end() && shield->classes == std::vector<std::string>{"Wizard"});
    CHECK(data.spells.front().name == "Fire Bolt"); // sorted by level

    const auto empty = dnd::loadFiveToolsData("does/not/exist");
    CHECK(!empty.loot && !empty.items && empty.spells.empty() && empty.warnings.size() == 3);
}

TEST(fivetools_counts) {
    const auto c = dnd::countFiveToolsData(kDataDir);
    CHECK(c.classes == 1);                          // the 2014 and 2024 Fighter are one class
    CHECK(c.species == 2);                          // Elf twice, Dwarf
    CHECK(c.conditions == 3);                       // conditions and diseases
    CHECK(!c.feats && !c.books && !c.randomTables); // their files aren't in the fixture
    const auto none = dnd::countFiveToolsData("does/not/exist");
    CHECK(!none.classes && !none.species && !none.rules);
}

TEST(fivetools_filter_spells) {
    const auto data = dnd::loadFiveToolsData(kDataDir);
    CHECK((dnd::spellClassNames(data.spells) == std::vector<std::string>{"Sorcerer", "Wizard"}));
    CHECK(dnd::filterSpells(data.spells, "Wizard", 0, 9).size() == 3);
    CHECK(dnd::filterSpells(data.spells, "Sorcerer", 0, 9).size() == 2);
    CHECK(dnd::filterSpells(data.spells, "Wizard", 1, 2).size() == 1);
    CHECK(dnd::filterSpells(data.spells, "", 0, 0).size() == 1);
    CHECK(dnd::filterSpells(data.spells, "Bard", 0, 9).empty());
}
