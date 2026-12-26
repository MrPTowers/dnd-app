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
    CHECK(text.find("  - building") == std::string::npos);
    shop.place = "Port"; // one of the town's buildings
    CHECK(dnd::shopNoteText(shop, 120, "", {}).find("  - shop\n  - building\n") != std::string::npos);
    CHECK(text.find("| Longsword | mundane | 2 | 18 gp |") != std::string::npos);
    CHECK(text.find("+1 Shield \\| test") != std::string::npos);
    CHECK(text.find("20% markup") != std::string::npos);
    CHECK(dnd::lootEntryValue("2026-12-01 - Hoard CR 5-10 (4,509 gp)") == 4509);
    CHECK(dnd::lootEntryValue("no value") == 0);
}

TEST(shop_options) {
    dnd::ShopOptions o;
    CHECK(dnd::parseShopOptions(dnd::serializeShopOptions(o)) == o);
    o.wealth = dnd::Wealth::Opulent;
    o.stock = dnd::StockAmount::Many;
    o.magic = dnd::MagicAmount::Scarce;
    o.maxRarity = 2;
    o.categories = 5;
    o.price = dnd::PriceLevel::Pricey;
    o.theme = dnd::ShopTheme::Underdark;
    o.attitude = dnd::Attitude::Hostile;
    CHECK(dnd::parseShopOptions(dnd::serializeShopOptions(o)) == o);
    CHECK((dnd::parseShopOptions("w9 junk r7 t2") == [] {
        dnd::ShopOptions d;
        d.theme = dnd::ShopTheme::Dwarven;
        return d;
    }()));
    CHECK(dnd::startingMarkup({}) == 100);
    CHECK(dnd::startingMarkup(o) == 175); // pricey 130 + opulent 25 + hostile 20
    CHECK(dnd::haggleDc(dnd::Attitude::Friendly) == 10 && dnd::haggleDc(dnd::Attitude::Hostile) == 20);
    CHECK(dnd::haggle(100, 10, 10) == 90 && dnd::haggle(100, 19, 20) == 110);
    dnd::ShopOptions poor;
    poor.wealth = dnd::Wealth::Poor;
    CHECK(dnd::effectiveMaxRarity(dnd::Settlement::City, poor) == 1);
    CHECK(dnd::effectiveMaxRarity(dnd::Settlement::City, o) == 2); // opulent 3, capped at 2
    poor.magic = dnd::MagicAmount::None;
    CHECK(dnd::effectiveMaxRarity(dnd::Settlement::Metropolis, poor) == -1);
}

TEST(shop_options_generation) {
    const auto items = sampleItems();
    dnd::Rng rng(9);
    dnd::ShopOptions few;
    few.stock = dnd::StockAmount::Few;
    CHECK(dnd::generateShop(items, dnd::ShopKind::GeneralStore, dnd::Settlement::Town, {}, rng, few).stock.size() == 6);
    // No magic: a general store sells no potions; excluding gear empties it.
    dnd::ShopOptions noMagic;
    noMagic.magic = dnd::MagicAmount::None;
    for (int i = 0; i < 10; ++i)
        for (const auto& item :
             dnd::generateShop(items, dnd::ShopKind::GeneralStore, dnd::Settlement::City, {}, rng, noMagic).stock)
            CHECK(!item.magic);
    dnd::ShopOptions noGear;
    noGear.categories = dnd::kAllStockCategories & ~(1U << static_cast<unsigned>(dnd::StockCategory::Gear));
    noGear.magic = dnd::MagicAmount::None;
    CHECK(dnd::generateShop(items, dnd::ShopKind::GeneralStore, dnd::Settlement::City, {}, rng, noGear).stock.empty());
    // Alchemists always have at least two potions of healing; a rich city with plenty of magic
    // also stocks greater ones.
    for (int i = 0; i < 10; ++i) {
        const auto village = dnd::generateShop(items, dnd::ShopKind::Alchemist, dnd::Settlement::Village, {}, rng);
        bool healing = false;
        for (const auto& item : village.stock) healing |= item.name == "Potion of Healing" && item.quantity >= 2;
        CHECK(healing);
    }
    dnd::ShopOptions rich;
    rich.wealth = dnd::Wealth::Opulent;
    rich.magic = dnd::MagicAmount::Plentiful;
    const auto city = dnd::generateShop(items, dnd::ShopKind::Alchemist, dnd::Settlement::City, {}, rng, rich);
    int greater = 0;
    for (const auto& item : city.stock)
        if (item.name == "Potion of Greater Healing") greater = item.quantity;
    CHECK(greater >= 2);
    dnd::ShopOptions themed;
    themed.theme = dnd::ShopTheme::Nautical;
    CHECK(!dnd::generateShopName(dnd::ShopKind::Jeweler, rng, themed.theme).empty());
}
