#include "test_framework.h"

#include "core/loot.h"

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace {
const dnd::FiveToolsData& fixtureData() {
    static const dnd::FiveToolsData data = dnd::loadFiveToolsData(std::string(DND_TEST_FIXTURES) + "/5etools");
    return data;
}
} // namespace

TEST(loot_individual_rolls_coins) {
    dnd::Rng rng(12);
    const auto& data = fixtureData();
    CHECK(data.loot.has_value());
    if (!data.loot) return;
    for (int i = 0; i < 100; ++i) {
        const auto result = dnd::generateIndividualLoot(*data.loot, 2, rng);
        CHECK(result.warnings.empty());
        CHECK(result.coins.size() == 1);
        if (result.coins.count("cp")) CHECK(result.coins.at("cp") >= 5 && result.coins.at("cp") <= 30);
        if (result.coins.count("gp")) CHECK(result.coins.at("gp") >= 3 && result.coins.at("gp") <= 18);
    }
    const auto tier2 = dnd::generateIndividualLoot(*data.loot, 8, rng);
    CHECK(tier2.coins.count("gp") && tier2.coins.count("pp"));
    CHECK(!dnd::generateIndividualLoot(*data.loot, 25, rng).warnings.empty());
}

TEST(loot_hoard_contents) {
    dnd::Rng rng(13);
    const auto& data = fixtureData();
    if (!data.loot) return;
    bool sawTreasure = false;
    for (int i = 0; i < 200; ++i) {
        const auto r = dnd::generateHoardLoot(*data.loot, data.items ? &*data.items : nullptr, 1, rng);
        CHECK(r.warnings.empty());
        CHECK(r.coins.at("cp") >= 600 && r.coins.at("cp") <= 3600);
        CHECK(r.coins.at("gp") >= 20 && r.coins.at("gp") <= 120);
        if (!r.gems.empty()) {
            sawTreasure = true;
            CHECK(r.gems[0].gpEach == 10);
            CHECK(r.gems[0].entries.size() >= 2 && r.gems[0].entries.size() <= 12);
            CHECK(!r.artObjects.empty() && r.artObjects[0].entries[0] == "Silver ewer");
            CHECK(r.magicItems.size() >= 1 && r.magicItems.size() <= 4);
        }
        CHECK(r.totalValueGp() >= 26);
    }
    CHECK(sawTreasure);
}

TEST(loot_magic_item_resolution) {
    dnd::Rng rng(14);
    const auto& data = fixtureData();
    if (!data.loot || !data.items) return;
    const auto* table = data.loot->findMagicItemTable("DMG", "A");
    CHECK(table != nullptr);
    if (!table) return;
    bool sawHealing = false, sawGroupMember = false, sawHorn = false, sawFigurine = false;
    for (int i = 0; i < 500; ++i) {
        const auto item = dnd::rollMagicItem(*table, &*data.items, rng);
        if (item.name == "Potion of Healing") {
            sawHealing = true;
            CHECK(item.rarity == "common");
        }
        if (item.name == "Potion of Acid Resistance" || item.name == "Potion of Fire Resistance") sawGroupMember = true;
        if (item.name.rfind("Horn of Valhalla", 0) == 0) sawHorn = true;
        if (item.name.rfind("Figurine of Wondrous Power", 0) == 0) sawFigurine = true;
        CHECK(item.name != "Potion of Resistance"); // group expanded via items.json
        CHECK(item.name != "Figurine");             // subtable resolved
    }
    CHECK(sawHealing && sawGroupMember && sawHorn && sawFigurine);
}

TEST(loot_basic_fallback) {
    dnd::Rng rng(15);
    const auto r = dnd::generateBasicLoot(3, false, rng);
    CHECK(r.coins.at("gp") >= 3 && r.coins.at("gp") <= 18);
    CHECK(dnd::generateBasicLoot(20, true, rng).coins.at("gp") >= 12000);
}

TEST(loot_2024_random_by_level_and_themes) {
    const char* json = R"json({
      "individual": [],
      "hoard": [{"name": "Challenge 0-4", "source": "XDMG", "crMin": 0, "crMax": 4, "coins": {"gp": "2d4*100"},
                 "table": [{"min": 1, "max": 100, "magicItems": [{"type": "randomByLevel", "amount": "3"}]}]}],
      "magicItems": [
        {"name": "By Level - Levels 1-4", "source": "XDMG", "type": "byLevel.1-4",
         "table": [{"min": 1, "max": 100, "choose": {"fromMatching": {"rarity": "rare"}}}]},
        {"name": "Relics - Rare", "source": "XDMG", "type": "relics.rare",
         "table": [{"min": 1, "max": 100, "item": "{@item Amulet of Health|XDMG}"}]}
      ]})json";
    std::string error;
    const auto loot = dnd::parseLoot(json, error);
    CHECK(loot.has_value());
    if (!loot) return;
    dnd::ItemData items;
    items.items = {{"Amulet of Health", "XDMG", "rare", "", 0, true, false},
                   {"Amulet of Health", "DMG", "rare", "", 0, true, false},
                   {"Bag of Beans", "XDMG", "rare", "", 0, true, false}};
    dnd::Rng rng(3);
    const auto hoard = dnd::generateHoardLoot(*loot, &items, 2, rng, "XDMG", "relics");
    CHECK(hoard.magicItems.size() == 3);
    for (const auto& item : hoard.magicItems) {
        CHECK(item.name == "Amulet of Health" && item.source == "XDMG" && item.edition() == 2024);
        CHECK(item.table == "relics.rare");
    }
    // A theme without a table falls back to any item of the rarity from that book.
    const auto fallback = dnd::rollRandomByLevel(*loot, &items, 2, "arcana", rng);
    CHECK(fallback.rarity == "rare" && fallback.source == "XDMG");
    CHECK(dnd::LootItem{}.edition() == 0);
}
