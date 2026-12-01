#include "test_framework.h"

#include "core/shop.h"

namespace {
dnd::ItemData sampleItems() {
    dnd::ItemData items;
    auto add = [&](const char* name, const char* type, const char* rarity, int valueCp, const char* source = "PHB") {
        dnd::Item i;
        i.name = name;
        i.type = type;
        i.rarity = rarity;
        i.valueCp = valueCp;
        i.source = source;
        items.items.push_back(i);
    };
    for (int n = 0; n < 30; ++n) add(("Gear " + std::to_string(n)).c_str(), "G", "none", 100 + n);
    add("Potion of Healing", "P", "common", 5000, "DMG");
    add("Potion of Greater Healing", "P", "uncommon", 0, "DMG");
    add("Potion of Supreme Healing", "P", "very rare", 0, "DMG");
    add("Acid (vial)", "G", "none", 2500);
    dnd::BaseItem sword;
    sword.name = "Longsword";
    sword.source = "PHB";
    sword.type = "M";
    sword.flags["weapon"] = true;
    sword.valueCp = 1500;
    items.baseItems.push_back(sword);
    return items;
}
} // namespace

TEST(shop_generation_limits) {
    const auto items = sampleItems();
    dnd::Rng rng(4);
    CHECK(dnd::stockSizeFor(dnd::Settlement::Village) == 6 && dnd::maxRarityFor(dnd::Settlement::City) == 2);
    const auto store = dnd::generateShop(items, dnd::ShopKind::GeneralStore, dnd::Settlement::Town, {}, rng);
    CHECK(!store.name.empty() && store.stock.size() <= 10 && store.stock.size() >= 8);
    const auto alchemist = dnd::generateShop(items, dnd::ShopKind::Alchemist, dnd::Settlement::Village, {}, rng);
    for (const auto& item : alchemist.stock) {
        CHECK(item.name != "Potion of Greater Healing" && item.name != "Potion of Supreme Healing"); // village: common
        if (item.name == "Potion of Healing") CHECK(item.priceGp == 50 && item.magic);
    }
    const auto smith = dnd::generateShop(items, dnd::ShopKind::Blacksmith, dnd::Settlement::Town, {}, rng);
    bool sword = false;
    for (const auto& item : smith.stock) sword |= item.name == "Longsword" && item.priceGp == 15;
    CHECK(sword);
}

TEST(shop_prices_haggle_note) {
    CHECK(dnd::priceWithMarkup(100, 120) == 120 && dnd::priceWithMarkup(1, 50) == 1 &&
          dnd::priceWithMarkup(0, 150) == 0);
    CHECK(dnd::haggle(100, 15) == 90);  // meets the DC: -10%
    CHECK(dnd::haggle(100, 25) == 70);  // beats it by 10: -30%
    CHECK(dnd::haggle(100, 14) == 110); // fails: +10%
    CHECK(dnd::haggle(100, 0) == 130);  // capped at 30%
    dnd::Shop shop;
    shop.name = "The Gilded Anvil";
    shop.kind = dnd::ShopKind::Blacksmith;
    shop.stock = {{"Longsword", "PHB", "none", 15, 2, false}, {"+1 Shield | test", "DMG", "uncommon", 400, 1, true}};
    const std::string text = dnd::shopNoteText(shop, 120, "Brom Ironfist", {"- **Voice:** gravelly"});
    CHECK(text.find("  - shop") != std::string::npos && text.find("owner: \"[[Brom Ironfist]]\"") != std::string::npos);
    CHECK(text.find("| Longsword | mundane | 2 | 18 gp |") != std::string::npos);
    CHECK(text.find("+1 Shield \\| test") != std::string::npos);
    CHECK(text.find("20% markup") != std::string::npos);
    CHECK(dnd::lootEntryValue("2026-12-01 - Hoard CR 5-10 (4,509 gp)") == 4509);
    CHECK(dnd::lootEntryValue("no value") == 0);
}
