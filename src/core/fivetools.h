#pragma once

// Loading of 5etools (https://5e.tools) JSON data: loot tables, items and spells.
// The data itself is not bundled; point the app at a local copy of the 5etools "data" folder.

#include "core/bestiary.h"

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
};

struct ItemData {
    std::vector<Item> items;
    std::map<std::string, std::vector<std::string>> groups; // group name -> item names

    // Case-insensitive lookup by name, preferring the given source if several match.
    const Item* find(const std::string& name, const std::string& preferredSource = "") const;
};

std::optional<ItemData> parseItems(const std::string& jsonText, std::string& error);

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
// Fills Spell::classes from spells/sources.json content.
bool applySpellClasses(std::vector<Spell>& spells, const std::string& sourcesJson, std::string& error);

// Sorted, de-duplicated list of every class that appears in the spells' class lists.
std::vector<std::string> spellClassNames(const std::vector<Spell>& spells);

// Spells available to className (empty = any class) with level in [minLevel, maxLevel].
std::vector<const Spell*> filterSpells(const std::vector<Spell>& spells, const std::string& className, int minLevel,
                                       int maxLevel);

// ---- Whole data directory ---------------------------------------------------------------

struct FiveToolsData {
    std::optional<LootData> loot;
    std::optional<ItemData> items;
    std::vector<Spell> spells;
    std::vector<Monster> monsters;
    std::vector<std::string> warnings; // files that were missing or failed to parse
};

// Loads loot.json, items.json, the bestiary and all spell files listed in spells/index.json.
// Missing files are reported as warnings, not errors.
FiveToolsData loadFiveToolsData(const std::string& dataDir);

std::optional<std::string> readTextFile(const std::string& path);

} // namespace dnd
