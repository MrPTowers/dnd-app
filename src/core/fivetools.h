#pragma once

// Loading of 5etools (https://5e.tools) JSON data: loot tables, items and spells.
// The data itself is not bundled; point the app at a local copy of the 5etools "data" folder.

#include "core/bestiary.h"
#include "core/rng.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

// Removes 5etools inline tags: "{@item Potion of Healing|DMG}" -> "Potion of Healing",
// "{@item Spell Scroll (1st Level)|DMG|scroll}" -> "scroll". Nested tags are handled.
std::string stripTags(const std::string& text);

// "Potion of Healing|DMG" -> "Potion of Healing".
std::string stripSource(const std::string& reference);

// ---- Loot (loot.json) ---------------------------------------------------------------

using CoinDice = std::map<std::string, std::string>; // "gp" -> "3d6*10"

struct TreasureRoll {
    int type = 0;       // gp value of the gem / art object table
    std::string amount; // dice expression
};

struct MagicItemRoll {
    std::string table;  // magic item table type, e.g. "A"
    std::string amount; // dice expression
};

struct LootRow {
    int min = 0;
    int max = 0;
    CoinDice coins;
    std::optional<TreasureRoll> gems;
    std::optional<TreasureRoll> artObjects;
    std::vector<MagicItemRoll> magicItems;
};

struct LootTable {
    std::string name;
    std::string source;
    int crMin = 0;
    int crMax = 0;
    CoinDice coins; // hoards: coins always rolled, independent of the d100 row
    std::vector<LootRow> rows;
};

// Gemstones or art objects of one value tier.
struct ValuedTable {
    std::string source;
    int type = 0; // gp value
    std::vector<std::string> entries;
};

struct MagicItemEntry {
    int min = 0;
    int max = 0;
    std::string item;                 // tags already stripped
    std::vector<std::string> choices; // "choose" rows: candidate names (or a group/generic name)
    std::string chooseKind;           // "fromItems", "fromGroup", "fromGeneric", ...
    std::vector<MagicItemEntry> subtable;
};

struct MagicItemTable {
    std::string name;
    std::string source;
    std::string type; // "A".."I" for the DMG tables
    std::vector<MagicItemEntry> rows;
};

struct LootData {
    std::vector<LootTable> individual;
    std::vector<LootTable> hoard;
    std::vector<ValuedTable> gems;
    std::vector<ValuedTable> artObjects;
    std::vector<MagicItemTable> magicItems;

    const LootTable* findIndividual(const std::string& source, int cr) const;
    const LootTable* findHoard(const std::string& source, int cr) const;
    const ValuedTable* findGems(const std::string& source, int gpValue) const;
    const ValuedTable* findArtObjects(const std::string& source, int gpValue) const;
    const MagicItemTable* findMagicItemTable(const std::string& source, const std::string& type) const;
};

std::optional<LootData> parseLoot(const std::string& jsonText, std::string& error);

// ---- Items (items.json) ---------------------------------------------------------------

struct Item {
    std::string name;
    std::string source;
    std::string rarity; // "none", "common", ..., may be empty
    std::string type;   // 5etools type code without source, e.g. "P", "RG", "SCF"
    int valueCp = 0;    // 0 when unknown
    bool wondrous = false;
    bool staff = false;
    std::string attunement;           // "" none, "yes", or a condition ("by a wizard")
    std::vector<std::string> entries; // description paragraphs (5etools tags kept)
    bool loot = true;                 // can come up in random loot and shops ("dndToolboxNoLoot" turns it off)
};

// Mundane base items (items-base.json), used to resolve magic variants.
struct BaseItem {
    std::string name;
    std::string source;
    std::string type;                  // "M", "LA", "A|XPHB" (as written, with the book for 2024 types)
    std::string edition;               // 5etools "edition": "one" (2024), "classic" (2014) or ""
    std::map<std::string, bool> flags; // weapon, armor, sword, net, ...
    int valueCp = 0;
};

// Generic magic items such as "+1 Weapon" (magicvariants.json).
struct MagicVariant {
    std::string name;
    std::string source;
    std::string edition; // 5etools "edition": "one" (2024), "classic" (2014) or ""
    std::vector<std::map<std::string, std::string>> requirements; // any one must match ("weapon" -> "true")
    std::map<std::string, std::vector<std::string>> excludes;     // none may match
    std::string prefix, suffix, rarity, attunement;
    std::vector<std::string> entries; // {=bonusWeapon} style placeholders already filled in
};

struct ItemData {
    std::vector<Item> items;
    std::map<std::string, std::vector<std::string>> groups; // group name -> item names
    std::vector<BaseItem> baseItems;
    std::vector<MagicVariant> variants;

    // Case-insensitive lookup by name, preferring the given source if several match.
    const Item* find(const std::string& name, const std::string& preferredSource = "") const;
};

std::optional<ItemData> parseItems(const std::string& jsonText, std::string& error);

// Adds base items (items-base.json) and magic variants (magicvariants.json) to `items`.
bool parseItemVariants(ItemData& items, const std::string& baseJson, const std::string& variantsJson,
                       std::string& error);

// Generic magic variants ("magicvariant": "Flametongue" for any sword) expanded into one item per
// base item they apply to, as a 5etools document {"item": [...]}: base item fields, then the
// variant's "inherits" ({=bonusWeapon} style placeholders filled in), named prefix + base + suffix.
std::string expandMagicVariants(const std::string& baseJson, const std::string& variantsJson);

// The variant called `name` (e.g. "+1 Weapon"), preferring `source`. nullptr if unknown.
const MagicVariant* findVariant(const ItemData& items, const std::string& name, const std::string& source = "");

// Base items a variant can apply to (same edition as the variant when possible).
std::vector<const BaseItem*> variantBases(const ItemData& items, const MagicVariant& variant);

// "+1 Weapon" -> "+1 Longsword" (random fitting base item); "" if no base fits.
// `base` receives the base item's name.
std::string resolveVariant(const ItemData& items, const MagicVariant& variant, Rng& rng, std::string* base = nullptr);

// ---- Spells (spells/index.json, spells/sources.json, spells/spells-*.json) -------------

struct Spell {
    std::string name;
    std::string source;
    int level = 0;
    std::string school; // full name, e.g. "Evocation"
    std::vector<std::string> classes;
};

// Parses one spells-*.json file.
std::optional<std::vector<Spell>> parseSpellFile(const std::string& jsonText, std::string& error);

// Sorted, de-duplicated list of every class that appears in the spells' class lists.
std::vector<std::string> spellClassNames(const std::vector<Spell>& spells);

// Spells available to className (empty = any class) with level in [minLevel, maxLevel].
std::vector<const Spell*> filterSpells(const std::vector<Spell>& spells, const std::string& className, int minLevel,
                                       int maxLevel);

// ---- Whole data directory ---------------------------------------------------------------

// How many of each kind the data folder has, for the Settings status (#432). Each is nullopt when its file is missing.
// Names are counted once (a 2014 and a 2024 version of a class are one class).
struct FiveToolsCounts {
    std::optional<int> classes, species, backgrounds, feats, conditions, rules, randomTables, books, adventures;
};
FiveToolsCounts countFiveToolsData(const std::string& dataDir);

struct FiveToolsData {
    FiveToolsCounts counts; // filled by countFiveToolsData() (not by loadFiveToolsData)
    std::optional<LootData> loot;
    std::optional<ItemData> items;
    std::vector<Spell> spells;
    std::vector<Monster> monsters;
    std::vector<std::string> warnings; // files that were missing or failed to parse
};

// Loads loot.json, items.json, the bestiary and all spell files listed in spells/index.json.
// Missing files are reported as warnings, not errors. `homebrew`: the text of homebrew files
// (5etools format) whose monsters, spells and items are added.
// `progress` (optional) is called with 0-100 and what is being read, from the loading thread.
using LoadProgress = std::function<void(int percent, const char* step)>;
FiveToolsData loadFiveToolsData(const std::string& dataDir, const std::vector<std::string>& homebrew = {},
                                const LoadProgress& progress = {});

std::optional<std::string> readTextFile(const std::string& path);

} // namespace dnd
