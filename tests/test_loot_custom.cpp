#include "test_framework.h"

#include "core/loot_custom.h"

#include <algorithm>
#include <cstdio>

#ifndef DND_TEST_FIXTURES
#define DND_TEST_FIXTURES "tests/fixtures"
#endif

namespace {
dnd::Item item(const char* name, const char* rarity, const char* type, const char* source = "DMG",
               bool wondrous = false, bool staff = false) {
    dnd::Item i;
    i.name = name;
    i.rarity = rarity;
    i.type = type;
    i.source = source;
    i.wondrous = wondrous;
    i.staff = staff;
    return i;
}

dnd::ItemData sampleItems() {
    dnd::ItemData data;
    data.items = {item("Potion of Healing", "common", "P"),
                  item("Spell Scroll (Cantrip)", "common", "SC"),
                  item("Bag of Holding", "uncommon", "", "DMG", true),
                  item("Wand of Magic Missiles", "uncommon", "WD"),
                  item("Ring of Protection", "rare", "RG"),
                  item("Flame Blade Sword", "rare", "M"),
                  item("Staff of Power", "very rare", "", "DMG", false, true),
                  item("Vorpal Sword", "legendary", "M"),
                  item("Potion of Healing", "common", "P", "XDMG"),
                  item("Abacus", "none", "G")};
    return data;
}

const dnd::FiveToolsData& fixtureData() {
    static const dnd::FiveToolsData data = dnd::loadFiveToolsData(std::string(DND_TEST_FIXTURES) + "/5etools");
    return data;
}
} // namespace

TEST(loot_custom_classification) {
    CHECK(dnd::rarityIndex("very rare") == 3);
    CHECK(!dnd::rarityIndex("artifact").has_value());
    CHECK(dnd::categorize(item("x", "rare", "WD")) == dnd::ItemCategory::Wand);
    CHECK(dnd::categorize(item("x", "rare", "M", "DMG", false, true)) == dnd::ItemCategory::Staff);
    CHECK(dnd::categorize(item("x", "rare", "HA")) == dnd::ItemCategory::Armor);
    CHECK(dnd::categorize(item("x", "rare", "AF")) == dnd::ItemCategory::Ammunition);
    CHECK(dnd::categorize(item("x", "rare", "", "DMG", true)) == dnd::ItemCategory::Wondrous);
    CHECK(dnd::isMagicItem(item("x", "legendary", "")) && !dnd::isMagicItem(item("x", "none", "G")));
    CHECK(dnd::tableRarity("A") == 0 && dnd::tableRarity("I") == 4 && !dnd::tableRarity("Z"));
}

TEST(loot_custom_pick_respects_settings) {
    dnd::Rng rng(20);
    const auto items = sampleItems();
    dnd::LootConfig c;
    for (int i = 0; i < 200; ++i) {
        const auto picked = dnd::pickMagicItem(items, 0, c, rng);
        CHECK(picked && picked->rarity == "common");
    }
    // Category weight 0 removes potions; blocklist removes the scroll -> nothing common left.
    c.categoryWeights[static_cast<std::size_t>(dnd::ItemCategory::Potion)] = 0;
    c.blocked = {"Spell Scroll (Cantrip)"};
    CHECK(!dnd::pickMagicItem(items, 0, c, rng).has_value());
    // Sources: XDMG only -> only the XDMG potion qualifies (once potions are allowed again).
    c = dnd::LootConfig{};
    c.sources = {"XDMG"};
    const auto x = dnd::pickMagicItem(items, 0, c, rng);
    CHECK(x && x->name == "Potion of Healing");
    // Pins bias picks.
    c = dnd::LootConfig{};
    c.pinned = {"Bag of Holding"};
    int bags = 0;
    for (int i = 0; i < 600; ++i) bags += dnd::pickMagicItem(items, 1, c, rng)->name == "Bag of Holding" ? 1 : 0;
    CHECK(bags > 420); // weight 5 vs 1 -> ~83%
}

TEST(loot_custom_official_detection) {
    dnd::LootConfig c;
    CHECK(dnd::usesOfficialItemTables(c));
    c.rarityWeights[4] = 0; // rarity weights only change counts, tables still official
    CHECK(dnd::usesOfficialItemTables(c));
    c.sources.clear();
    CHECK(!dnd::usesOfficialItemTables(c));
}

TEST(loot_custom_budget_scales_with_party) {
    dnd::LootConfig c;
    c.partyLevel = 5;
    c.scope = dnd::BudgetScope::Hoard;
    const int four = dnd::baseBudget(c);
    c.partySize = 6;
    CHECK(dnd::baseBudget(c) == static_cast<int>(four * 1.5 + 0.5));
    c.partyLevel = 99; // clamped
    CHECK(dnd::baseBudget(c) > 0);
}

TEST(loot_custom_budget_mode_spends_budget) {
    dnd::Rng rng(21);
    const auto items = sampleItems();
    const auto& data = fixtureData();
    dnd::LootConfig c;
    c.mode = dnd::LootMode::Budget;
    c.partyLevel = 10;
    c.variance = 0.0f;
    const int budget = dnd::baseBudget(c);
    for (int i = 0; i < 50; ++i) {
        const auto r = dnd::generateCustomLoot(data.loot ? &*data.loot : nullptr, &items, c, rng);
        int magic = 0;
        for (const auto& m : r.magicItems) magic += m.valueGp;
        const int total = r.totalValueGp() + magic;
        CHECK(total > budget * 0.95 && total <= budget * 1.01);
        CHECK(magic <= budget * 0.21);
    }
    // Gold only.
    c.objectShare = c.magicShare = 0;
    const auto gold = dnd::generateCustomLoot(nullptr, &items, c, rng);
    CHECK(gold.gems.empty() && gold.artObjects.empty() && gold.magicItems.empty() && !gold.coins.empty());
    // Magic only, legendary excluded.
    c.goldShare = 0;
    c.magicShare = 100;
    c.rarityWeights[4] = 0;
    const auto magicOnly = dnd::generateCustomLoot(nullptr, &items, c, rng);
    CHECK(!magicOnly.magicItems.empty());
    for (const auto& m : magicOnly.magicItems) CHECK(m.rarity != "legendary");
}

TEST(loot_custom_dmg_multipliers) {
    dnd::Rng rng(22);
    const auto& data = fixtureData();
    if (!data.loot || !data.items) return;
    dnd::LootConfig c;
    c.hoard = true;
    c.coinMultiplier = 0.0f;
    c.magicMultiplier = 0.0f;
    for (int i = 0; i < 50; ++i) {
        const auto r = dnd::generateCustomLoot(&*data.loot, &*data.items, c, rng);
        CHECK(r.coins.empty());
        CHECK(r.magicItems.empty());
    }
    // Objects x3: whenever gems appear there are at least 6 (fixture rolls 2d6 gems).
    c = dnd::LootConfig{};
    c.hoard = true;
    c.objectMultiplier = 3.0f;
    c.magicMultiplier = 2.0f;
    bool sawGems = false;
    for (int i = 0; i < 100; ++i) {
        const auto r = dnd::generateCustomLoot(&*data.loot, &*data.items, c, rng);
        if (!r.gems.empty()) {
            sawGems = true;
            CHECK(r.gems[0].entries.size() >= 6);
            CHECK(r.magicItems.size() >= 2); // 1d4 items, each doubled
        }
    }
    CHECK(sawGems);
}

TEST(loot_custom_json_round_trip) {
    dnd::LootConfig c = dnd::builtInLootPresets()[1];
    c.mode = dnd::LootMode::Budget;
    c.blocked = {"Bag of Holding"};
    c.budgetTable[3][1] = 12345;
    c.prices[2] = {600, 4000};
    const auto back = dnd::lootConfigFromJson(dnd::lootConfigToJson(c));
    CHECK(back.has_value() && *back == c);
    CHECK(!dnd::lootConfigFromJson("not json").has_value());

    const std::string path = "test_loot_presets.json";
    dnd::LootPresetFile file{c, {dnd::builtInLootPresets()[2]}};
    CHECK(dnd::saveLootPresets(path, file));
    const auto loaded = dnd::loadLootPresets(path);
    CHECK(loaded && loaded->last == c && loaded->presets.size() == 1 && loaded->presets[0].name == "High magic");
    std::remove(path.c_str());
}

TEST(loot_custom_apply_preset_keeps_selection) {
    dnd::LootConfig c;
    c.hoard = true;
    c.crTier = 2;
    c.partyLevel = 12;
    c.applyPreset(dnd::builtInLootPresets()[3]);
    CHECK(c.name == "Coin-heavy" && c.hoard && c.crTier == 2 && c.partyLevel == 12 && c.coinMultiplier == 2.0f);
}
