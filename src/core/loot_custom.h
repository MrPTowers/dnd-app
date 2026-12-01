#pragma once

// Customisable loot: DMG tables with multipliers, or a gp budget split between gold,
// objects (gems & art) and magic items, plus magic item weighting by rarity, category,
// source book and per-item block/pin lists. Configurations can be saved as presets.

#include "core/fivetools.h"
#include "core/loot.h"
#include "core/rng.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

// ---- Magic item classification ----------------------------------------------------------

inline constexpr int kRarityCount = 5;
inline constexpr std::array<const char*, kRarityCount> kRarityKeys = {"common", "uncommon", "rare", "very rare",
                                                                      "legendary"};
// Index into kRarityKeys, or nullopt for "none", "artifact", "varies", unknown...
std::optional<int> rarityIndex(const std::string& rarity);

enum class ItemCategory { Weapon, Ammunition, Armor, Shield, Potion, Scroll, Ring, Wand, Staff, Rod, Wondrous };
inline constexpr int kCategoryCount = 11;
inline constexpr std::array<const char*, kCategoryCount> kCategoryNames = {
    "Weapons", "Ammunition", "Armor",  "Shields", "Potions",       "Scrolls",
    "Rings",   "Wands",      "Staffs", "Rods",    "Wondrous items"};

ItemCategory categorize(const Item& item);
bool isMagicItem(const Item& item); // has a common..legendary rarity

// Rarity of a DMG magic item table ("A" -> common, "B" -> uncommon, ... "I" -> legendary).
std::optional<int> tableRarity(const std::string& table);

// ---- Configuration ----------------------------------------------------------------------

enum class LootMode { DmgTables = 0, Budget = 1 };
enum class BudgetScope { Encounter = 0, Hoard = 1, Level = 2 };
inline constexpr std::array<const char*, 3> kBudgetScopeNames = {"Encounter", "Hoard", "Whole level"};

struct PriceRange {
    int min = 0, max = 0;
    bool operator==(const PriceRange& o) const { return min == o.min && max == o.max; }
};

using BudgetTable = std::array<std::array<int, 3>, 20>; // [level-1][BudgetScope] gp for a party of 4

BudgetTable defaultBudgetTable();
std::array<PriceRange, kRarityCount> defaultRarityPrices(); // Xanathar's Guide ranges

struct LootConfig {
    std::string name = "Standard DMG";
    LootMode mode = LootMode::DmgTables;

    // Selection (kept when switching presets).
    bool hoard = false;
    int crTier = 0; // index into kCrTiers
    BudgetScope scope = BudgetScope::Hoard;
    int partyLevel = 5;
    int partySize = 4;

    // DMG tables mode: scale what the official tables produce (1 = as written).
    float coinMultiplier = 1.0f;
    float objectMultiplier = 1.0f;
    float magicMultiplier = 1.0f;

    // Budget mode: relative shares (normalised when used) and random spread.
    float goldShare = 50.0f;
    float objectShare = 30.0f;
    float magicShare = 20.0f;
    float variance = 0.2f; // budget is multiplied by a random factor in [1-v, 1+v]
    BudgetTable budgetTable = defaultBudgetTable();
    std::array<PriceRange, kRarityCount> prices = defaultRarityPrices();

    // Magic item weighting (both modes).
    std::array<float, kRarityCount> rarityWeights{1, 1, 1, 1, 1};
    std::array<float, kCategoryCount> categoryWeights{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    std::vector<std::string> sources{"DMG", "XDMG"}; // empty = every source book
    int edition = 2;                  // tables: 0 = 2014 DMG, 1 = 2024 XDMG, 2 = both (each roll picks one)
    std::string theme;                // 2024 magic item theme ("arcana", ...); "" = random
    std::vector<std::string> blocked; // item names that never appear
    std::vector<std::string> pinned;  // item names that appear more often

    bool operator==(const LootConfig& o) const;
    bool operator!=(const LootConfig& o) const { return !(*this == o); }

    // Copies everything except the selection fields (used when applying a preset).
    void applyPreset(const LootConfig& preset);
};

// Item books for an edition setting: {"DMG"}, {"XDMG"} or both.
std::vector<std::string> editionSources(int edition);

// True when item picking matches the official tables (no category, source or list changes).
bool usesOfficialItemTables(const LootConfig& config);

// gp budget for the configured party, before variance.
int baseBudget(const LootConfig& config);

std::vector<LootConfig> builtInLootPresets();

// ---- Presets file ------------------------------------------------------------------------

struct LootPresetFile {
    LootConfig last;                 // settings in use when the app last saved
    std::vector<LootConfig> presets; // user presets
};

std::string lootConfigToJson(const LootConfig& config);
std::optional<LootConfig> lootConfigFromJson(const std::string& json);
std::optional<LootPresetFile> loadLootPresets(const std::string& path);
bool saveLootPresets(const std::string& path, const LootPresetFile& file);

// ---- Generation ----------------------------------------------------------------------------

// A magic item of the given rarity chosen from items.json using the config's category,
// source, block and pin settings. nullopt when nothing qualifies.
std::optional<LootItem> pickMagicItem(const ItemData& items, int rarity, const LootConfig& config, Rng& rng);

// Generates loot for the config's mode. loot/items may be null (fallbacks are used and noted).
LootResult generateCustomLoot(const LootData* loot, const ItemData* items, const LootConfig& config, Rng& rng);

} // namespace dnd
