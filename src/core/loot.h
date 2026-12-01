#pragma once

#include "core/fivetools.h"
#include "core/rng.h"

#include <map>
#include <string>
#include <vector>

namespace dnd {

// Challenge rating tiers used by the DMG treasure tables.
struct CrTier {
    const char* label;
    int representativeCr; // any CR inside the tier, used for table lookup
};
inline constexpr CrTier kCrTiers[] = {
    {"CR 0-4", 2}, {"CR 5-10", 7}, {"CR 11-16", 13}, {"CR 17+", 20}};

struct LootItem {
    std::string name;
    std::string rarity; // from items.json when known
    std::string note;   // e.g. "choose a type" for generic entries
    std::string table;  // DMG magic item table it was rolled on ("A".."I"), if any
    int valueGp = 0;    // price used by budget mode (0 = not priced)
};

struct TreasureGroup {
    int gpEach = 0;
    std::vector<std::string> entries; // one entry per rolled gem / art object
};

struct LootResult {
    std::map<std::string, int> coins; // "cp" -> amount
    std::vector<TreasureGroup> gems;
    std::vector<TreasureGroup> artObjects;
    std::vector<LootItem> magicItems;
    std::vector<std::string> warnings;

    int totalValueGp() const; // coins + gems + art (magic items excluded)
};

// Rolls on the 5etools/DMG individual-treasure table for the given CR.
LootResult generateIndividualLoot(const LootData& loot, int cr, Rng& rng,
                                  const std::string& source = "DMG");

// Rolls a treasure hoard: fixed coins plus one d100 row of gems/art/magic items.
// items (optional) is used to annotate rarity and expand item groups.
LootResult generateHoardLoot(const LootData& loot, const ItemData* items, int cr, Rng& rng,
                             const std::string& source = "DMG");

// Rolls one item from a magic item table ("A".."I").
LootItem rollMagicItem(const MagicItemTable& table, const ItemData* items, Rng& rng);

// Coin-only fallback used when no 5etools data is available.
LootResult generateBasicLoot(int cr, bool hoard, Rng& rng);

// Canonical display order of coin denominations.
inline constexpr const char* kCoinOrder[] = {"pp", "gp", "ep", "sp", "cp"};

} // namespace dnd
