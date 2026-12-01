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
    std::vector<ShopItem> stock;
};

// Highest magic item rarity for sale: village common ... metropolis very rare (index into
// kRarityKeys of loot_custom.h: 0 common .. 4 legendary).
int maxRarityFor(Settlement settlement);
// Number of items in stock for a settlement size.
int stockSizeFor(Settlement settlement);

// Generates a shop. `sources` limits the books (empty = any); prices come from items.json,
// or the rarity price ranges for magic items without one.
Shop generateShop(const ItemData& items, ShopKind kind, Settlement settlement, const std::vector<std::string>& sources,
                  Rng& rng);

// A shop name fitting the kind ("The Gilded Anvil", "Bubbling Cauldron Remedies").
std::string generateShopName(ShopKind kind, Rng& rng);

// Price after a markup percentage (e.g. 120 = +20%), at least 1 gp for priced items.
int priceWithMarkup(int priceGp, int markupPercent);

// Haggling: a Persuasion roll against DC 15 moves the price 10% per 5 points of margin
// (at most 30% either way). Returns the new markup percentage.
int haggle(int markupPercent, int rollTotal);

// Markdown note text for the shop: frontmatter (tags shop, settlement, type, owner) and a
// stock table. `ownerLines` describe the shopkeeper.
std::string shopNoteText(const Shop& shop, int markupPercent, const std::string& owner,
                         const std::vector<std::string>& ownerLines);

// "2026-12-01 - Hoard CR 5-10 (4,509 gp)" -> 4509; 0 if no value.
int lootEntryValue(const std::string& heading);

} // namespace dnd
