#pragma once

// Shop inventories: stock for a kind of shop in a settlement of some size, drawn from the
// 5etools items (mundane gear, base weapons/armor, magic items up to the settlement's max
// rarity), with prices, haggling and a note for the vault.

#include "core/fivetools.h"
#include "core/rng.h"

#include <array>
#include <string>
#include <vector>

namespace dnd {

enum class Settlement { Village = 0, Town = 1, City = 2, Metropolis = 3 };
inline constexpr std::array<const char*, 4> kSettlementNames = {"Village", "Town", "City", "Metropolis"};

enum class ShopKind { GeneralStore = 0, Blacksmith, Alchemist, MagicShop, Bookseller, Jeweler, Temple };
inline constexpr std::array<const char*, 7> kShopKindNames = {"General store", "Blacksmith", "Alchemist", "Magic shop",
                                                              "Bookseller",    "Jeweler",    "Temple"};

// Generation options beyond the kind and settlement size (Shops page "More options").
enum class Wealth { Poor = 0, Modest, Wealthy, Opulent };
inline constexpr std::array<const char*, 4> kWealthNames = {"Poor", "Modest", "Wealthy", "Opulent"};
enum class StockAmount { Few = 0, Normal, Many };
inline constexpr std::array<const char*, 3> kStockAmountNames = {"Few", "Normal", "Many"};
enum class MagicAmount { None = 0, Scarce, Normal, Plentiful };
inline constexpr std::array<const char*, 4> kMagicAmountNames = {"None", "Scarce", "Normal", "Plentiful"};
enum class PriceLevel { Cheap = 0, Fair, Pricey };
inline constexpr std::array<const char*, 3> kPriceLevelNames = {"Cheap", "Fair", "Pricey"};
enum class ShopTheme { Any = 0, Elven, Dwarven, Nautical, Underdark, Frontier };
inline constexpr std::array<const char*, 6> kShopThemeNames = {"Any",      "Elven",     "Dwarven",
                                                               "Nautical", "Underdark", "Frontier"};
enum class Attitude { Friendly = 0, Neutral, Hostile };
inline constexpr std::array<const char*, 3> kAttitudeNames = {"Friendly", "Neutral", "Hostile"};
// Item categories that can be left out of the stock (bit flags in ShopOptions::categories).
enum class StockCategory { Weapons = 0, Armor, Potions, Scrolls, Tools, Gear, Wondrous };
inline constexpr std::array<const char*, 7> kStockCategoryNames = {"Weapons", "Armor", "Potions", "Scrolls",
                                                                   "Tools",   "Gear",  "Wondrous"};
inline constexpr unsigned kAllStockCategories = (1U << kStockCategoryNames.size()) - 1;

struct ShopOptions {
    Wealth wealth = Wealth::Modest;          // prices, item quality, magic chance and rarity
    StockAmount stock = StockAmount::Normal; // number of items
    MagicAmount magic = MagicAmount::Normal; // share of magic items
    int maxRarity = -1;                      // cap on magic rarity (0 common .. 4 legendary), -1 = by settlement
    unsigned categories = kAllStockCategories;
    PriceLevel price = PriceLevel::Fair;   // starting markup
    ShopTheme theme = ShopTheme::Any;      // nudges the items and the name
    Attitude attitude = Attitude::Neutral; // haggling DC and starting markup

    bool allows(StockCategory c) const { return (categories & (1U << static_cast<unsigned>(c))) != 0; }
    bool operator==(const ShopOptions& o) const;
};

// "w1 s1 m2 r-1 c127 p1 t0 a1" (settings storage); unknown or bad parts keep the defaults.
std::string serializeShopOptions(const ShopOptions& options);
ShopOptions parseShopOptions(const std::string& text);

// Starting markup percentage from the price level, wealth and attitude (100 = list price).
int startingMarkup(const ShopOptions& options);
// Persuasion DC to haggle: friendly 10, neutral 15, hostile 20.
int haggleDc(Attitude attitude);
// Highest magic rarity for sale with these options (-1 = none).
int effectiveMaxRarity(Settlement settlement, const ShopOptions& options);

struct ShopItem {
    std::string name;
    std::string source;
    std::string rarity; // "none" for mundane items
    int priceGp = 0;    // list price (before markup)
    int quantity = 1;
    bool magic = false;
};

struct Shop {
    std::string name; // "The Gilded Anvil"
    ShopKind kind = ShopKind::GeneralStore;
    Settlement settlement = Settlement::Town;
    std::string place; // the settlement note it's in ("Arcas"), "" for none (#452)
    ShopOptions options;
    std::vector<ShopItem> stock;
};

// Highest magic item rarity for sale: village common ... metropolis very rare (index into
// kRarityKeys of loot_custom.h: 0 common .. 4 legendary).
int maxRarityFor(Settlement settlement);
// Number of items in stock for a settlement size.
int stockSizeFor(Settlement settlement);

// Generates a shop. `sources` limits the books (empty = any); prices come from items.json,
// or the rarity price ranges for magic items without one. Alchemists always stock healing
// potions: more, and of higher rarities, in bigger and wealthier places with more magic.
Shop generateShop(const ItemData& items, ShopKind kind, Settlement settlement, const std::vector<std::string>& sources,
                  Rng& rng, const ShopOptions& options = {});

// A shop name fitting the kind and theme ("The Gilded Anvil", "Moonlit Phial Remedies").
std::string generateShopName(ShopKind kind, Rng& rng, ShopTheme theme = ShopTheme::Any);

// Price after a markup percentage (e.g. 120 = +20%), at least 1 gp for priced items.
int priceWithMarkup(int priceGp, int markupPercent);

// Haggling: a Persuasion roll against the DC (15 by default) moves the price 10% per 5 points
// of margin (at most 30% either way). Returns the new markup percentage.
int haggle(int markupPercent, int rollTotal, int dc = 15);

// Markdown note text for the shop: frontmatter (tags shop, settlement, type, owner) and a
// stock table. `ownerLines` describe the shopkeeper.
std::string shopNoteText(const Shop& shop, int markupPercent, const std::string& owner,
                         const std::vector<std::string>& ownerLines);

// "2026-12-01 - Hoard CR 5-10 (4,509 gp)" -> 4509; 0 if no value.
int lootEntryValue(const std::string& heading);

} // namespace dnd
