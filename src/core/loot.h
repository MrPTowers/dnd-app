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
inline constexpr CrTier kCrTiers[] = {{"CR 0-4", 2}, {"CR 5-10", 7}, {"CR 11-16", 13}, {"CR 17+", 20}};
// Index into kCrTiers for a CR.
inline int crTierFor(int cr) { return cr <= 4 ? 0 : cr <= 10 ? 1 : cr <= 16 ? 2 : 3; }

struct LootItem {
    std::string name;
    std::string rarity;  // from items.json when known
    std::string note;    // e.g. "choose a type" for generic entries
    std::string table;   // DMG magic item table it was rolled on ("A".."I"), if any
    int valueGp = 0;     // price used by budget mode (0 = not priced)
    std::string source;  // book from items.json ("DMG", "XDMG", ...), "" if unknown
    std::string variant; // generic it was resolved from ("+1 Weapon"), "" if none
    std::string base;    // base item for a resolved variant ("Longsword")

    // 2024 for the 2024 core books (XDMG, XPHB, ...), else 2014; 0 when the book is unknown.
    int edition() const { return source.empty() ? 0 : is2024Source(source) ? 2024 : 2014; }
};

// 2024 magic item themes (XDMG): arcana, armaments, implements, relics.
inline constexpr const char* kItemThemes[] = {"arcana", "armaments", "implements", "relics"};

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
    std::string tables; // "2014 (DMG)" / "2024 (XDMG)" when rolled on official tables

    int totalValueGp() const; // coins + gems + art (magic items excluded)
};

// Rolls on the 5etools/DMG individual-treasure table for the given CR.
LootResult generateIndividualLoot(const LootData& loot, int cr, Rng& rng, const std::string& source = "DMG");

// Rolls a treasure hoard: fixed coins plus one d100 row of gems/art/magic items.
// items (optional) is used to annotate rarity and expand item groups.
// For 2024 (XDMG) hoards, "randomByLevel" rolls use `theme` ("" = random theme).
LootResult generateHoardLoot(const LootData& loot, const ItemData* items, int cr, Rng& rng,
                             const std::string& source = "DMG", const std::string& theme = "");

// 2024 random magic item for a CR: rarity from the "by level" table, then the theme table
// of that rarity (theme "" = random).
LootItem rollRandomByLevel(const LootData& loot, const ItemData* items, int cr, const std::string& theme, Rng& rng);

// Rolls one item from a magic item table ("A".."I").
LootItem rollMagicItem(const MagicItemTable& table, const ItemData* items, Rng& rng);

// Rerolls the base item of a resolved variant ("+1 Longsword" -> "+1 Dagger"). False if the
// item isn't a variant or nothing else fits.
bool rerollVariant(LootItem& item, const ItemData& items, Rng& rng);

// Coin-only fallback used when no 5etools data is available.
LootResult generateBasicLoot(int cr, bool hoard, Rng& rng);

// Canonical display order of coin denominations.
inline constexpr const char* kCoinOrder[] = {"pp", "gp", "ep", "sp", "cp"};

} // namespace dnd
