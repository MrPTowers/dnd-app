#include "core/fivetools.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

namespace dnd {

using nlohmann::json;

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string str(const json& j, const char* key, const std::string& fallback = "") {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
}

int integer(const json& j, const char* key, int fallback = 0) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<int>() : fallback;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> parts;
    std::string part;
    std::istringstream in(s);
    while (std::getline(in, part, sep)) parts.push_back(part);
    if (!s.empty() && s.back() == sep) parts.emplace_back();
    return parts;
}

CoinDice parseCoins(const json& j) {
    CoinDice coins;
    if (!j.is_object()) return coins;
    for (const auto& [denomination, dice] : j.items())
        if (dice.is_string()) coins[denomination] = dice.get<std::string>();
    return coins;
}

std::optional<TreasureRoll> parseTreasureRoll(const json& row, const char* key) {
    const auto it = row.find(key);
    if (it == row.end() || !it->is_object()) return std::nullopt;
    TreasureRoll roll{integer(*it, "type"), str(*it, "amount", "1")};
    if (roll.type == 0) return std::nullopt; // e.g. dragon hoards use typeTable instead
    return roll;
}

LootTable parseLootTable(const json& j) {
    LootTable table;
    table.name = str(j, "name");
    table.source = str(j, "source");
    table.crMin = integer(j, "crMin");
    table.crMax = integer(j, "crMax", 30);
    if (j.contains("coins")) table.coins = parseCoins(j["coins"]);
    for (const json& r : j.value("table", json::array())) {
        LootRow row;
        row.min = integer(r, "min");
        row.max = integer(r, "max", row.min);
        if (r.contains("coins")) row.coins = parseCoins(r["coins"]);
        row.gems = parseTreasureRoll(r, "gems");
        row.artObjects = parseTreasureRoll(r, "artObjects");
        for (const json& m : r.value("magicItems", json::array()))
            if (m.is_object()) row.magicItems.push_back({str(m, "type"), str(m, "amount", "1")});
        table.rows.push_back(std::move(row));
    }
    return table;
}

ValuedTable parseValuedTable(const json& j) {
    ValuedTable table;
    table.source = str(j, "source");
    table.type = integer(j, "type");
    for (const json& e : j.value("table", json::array()))
        if (e.is_string()) table.entries.push_back(stripTags(e.get<std::string>()));
    return table;
}

MagicItemEntry parseMagicItemEntry(const json& r) {
    MagicItemEntry entry;
    entry.min = integer(r, "min");
    entry.max = integer(r, "max", entry.min);
    entry.item = stripTags(str(r, "item"));
    if (r.contains("choose") && r["choose"].is_object()) {
        for (const auto& [kind, value] : r["choose"].items()) {
            entry.chooseKind = kind;
            if (value.is_array())
                for (const json& v : value)
                    if (v.is_string()) entry.choices.push_back(stripSource(v.get<std::string>()));
            // 2024: {"fromMatching": {"rarity": "rare"}} -> choices = {"rare"}
            if (value.is_object() && value.contains("rarity") && value["rarity"].is_string())
                entry.choices.push_back(value["rarity"].get<std::string>());
        }
        if (entry.item.empty() && !entry.choices.empty() && entry.chooseKind != "fromMatching")
            entry.item = entry.choices.front();
    }
    for (const json& sub : r.value("table", json::array())) entry.subtable.push_back(parseMagicItemEntry(sub));
    return entry;
}

template <typename T, typename Pred>
const T* findIn(const std::vector<T>& v, Pred pred) {
    const auto it = std::find_if(v.begin(), v.end(), pred);
    return it == v.end() ? nullptr : &*it;
}

const char* schoolName(const std::string& code) {
    static const std::map<std::string, const char*> names = {
        {"A", "Abjuration"}, {"C", "Conjuration"}, {"D", "Divination"},    {"E", "Enchantment"}, {"V", "Evocation"},
        {"I", "Illusion"},   {"N", "Necromancy"},  {"T", "Transmutation"}, {"P", "Psionic"}};
    const auto it = names.find(code);
    return it == names.end() ? "Unknown" : it->second;
}

std::optional<json> parseJson(const std::string& text, std::string& error) {
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        error = "invalid JSON";
        return std::nullopt;
    }
    return j;
}

} // namespace

// ---- Tags -----------------------------------------------------------------------------

std::string stripTags(const std::string& text) {
    std::string out;
    std::size_t i = 0;
    while (i < text.size()) {
        if (text.compare(i, 2, "{@") != 0) {
            out += text[i++];
            continue;
        }
        // Find the matching closing brace, accounting for nested tags.
        int depth = 0;
        std::size_t end = i;
        for (; end < text.size(); ++end) {
            if (text[end] == '{')
                ++depth;
            else if (text[end] == '}' && --depth == 0)
                break;
        }
        if (end >= text.size()) { // unbalanced: keep the rest verbatim
            out += text.substr(i);
            break;
        }
        const std::string inner = text.substr(i + 2, end - i - 2); // "item Name|SRC|display"
        const auto space = inner.find(' ');
        const std::string content = space == std::string::npos ? "" : stripTags(inner.substr(space + 1));
        const auto parts = split(content, '|');
        if (!parts.empty()) out += parts.size() >= 3 && !parts[2].empty() ? parts[2] : parts[0];
        i = end + 1;
    }
    return out;
}

std::string stripSource(const std::string& reference) { return reference.substr(0, reference.find('|')); }

// ---- Loot ------------------------------------------------------------------------------

const LootTable* LootData::findIndividual(const std::string& source, int cr) const {
    return findIn(individual, [&](const LootTable& t) { return t.source == source && cr >= t.crMin && cr <= t.crMax; });
}

const LootTable* LootData::findHoard(const std::string& source, int cr) const {
    return findIn(hoard, [&](const LootTable& t) { return t.source == source && cr >= t.crMin && cr <= t.crMax; });
}

const ValuedTable* LootData::findGems(const std::string& source, int gpValue) const {
    return findIn(gems, [&](const ValuedTable& t) { return t.source == source && t.type == gpValue; });
}

const ValuedTable* LootData::findArtObjects(const std::string& source, int gpValue) const {
    return findIn(artObjects, [&](const ValuedTable& t) { return t.source == source && t.type == gpValue; });
}

const MagicItemTable* LootData::findMagicItemTable(const std::string& source, const std::string& type) const {
    return findIn(magicItems, [&](const MagicItemTable& t) { return t.source == source && t.type == type; });
}

std::optional<LootData> parseLoot(const std::string& jsonText, std::string& error) {
    const auto j = parseJson(jsonText, error);
    if (!j) return std::nullopt;
    if (!j->is_object() || !j->contains("hoard") || !j->contains("individual")) {
        error = "not a 5etools loot.json (missing \"individual\"/\"hoard\")";
        return std::nullopt;
    }
    LootData data;
    for (const json& t : j->value("individual", json::array())) data.individual.push_back(parseLootTable(t));
    for (const json& t : j->value("hoard", json::array())) data.hoard.push_back(parseLootTable(t));
    for (const json& t : j->value("gems", json::array())) data.gems.push_back(parseValuedTable(t));
    for (const json& t : j->value("artObjects", json::array())) data.artObjects.push_back(parseValuedTable(t));
    for (const json& t : j->value("magicItems", json::array())) {
        MagicItemTable table{str(t, "name"), str(t, "source"), str(t, "type"), {}};
        for (const json& r : t.value("table", json::array())) table.rows.push_back(parseMagicItemEntry(r));
        data.magicItems.push_back(std::move(table));
    }
    return data;
}

// ---- Items -----------------------------------------------------------------------------

const Item* ItemData::find(const std::string& name, const std::string& preferredSource) const {
    const std::string key = lower(name);
    const Item* match = nullptr;
    for (const Item& item : items) {
        if (lower(item.name) != key) continue;
        if (preferredSource.empty() || item.source == preferredSource) return &item;
        if (!match) match = &item;
    }
    return match;
}

std::optional<ItemData> parseItems(const std::string& jsonText, std::string& error) {
    const auto j = parseJson(jsonText, error);
    if (!j) return std::nullopt;
    if (!j->is_object() || !j->contains("item")) {
        error = "not a 5etools items.json (missing \"item\")";
        return std::nullopt;
    }
    ItemData data;
    for (const json& i : (*j)["item"]) {
        Item item;
        item.name = str(i, "name");
        item.source = str(i, "source");
        item.rarity = str(i, "rarity");
        item.type = stripSource(str(i, "type"));
        item.valueCp = integer(i, "value");
        item.wondrous = i.value("wondrous", false);
        item.staff = i.value("staff", false);
        if (!item.name.empty()) data.items.push_back(std::move(item));
    }
    for (const json& g : j->value("itemGroup", json::array())) {
        auto& members = data.groups[str(g, "name")];
        if (!members.empty()) continue; // keep the first (usually DMG) version of a group
        for (const json& m : g.value("items", json::array()))
            if (m.is_string()) members.push_back(stripSource(m.get<std::string>()));
    }
    return data;
}

// ---- Spells ----------------------------------------------------------------------------

std::optional<std::vector<Spell>> parseSpellFile(const std::string& jsonText, std::string& error) {
    const auto j = parseJson(jsonText, error);
    if (!j) return std::nullopt;
    if (!j->is_object() || !j->contains("spell")) {
        error = "not a 5etools spell file (missing \"spell\")";
        return std::nullopt;
    }
    std::vector<Spell> spells;
    for (const json& s : (*j)["spell"]) {
        Spell spell;
        spell.name = str(s, "name");
        spell.source = str(s, "source");
        spell.level = integer(s, "level");
        spell.school = schoolName(str(s, "school"));
        if (!spell.name.empty()) spells.push_back(std::move(spell));
    }
    return spells;
}

bool applySpellClasses(std::vector<Spell>& spells, const std::string& sourcesJson, std::string& error) {
    const auto j = parseJson(sourcesJson, error);
    if (!j) return false;
    for (Spell& spell : spells) {
        const auto bySource = j->find(spell.source);
        if (bySource == j->end() || !bySource->is_object()) continue;
        const auto entry = bySource->find(spell.name);
        if (entry == bySource->end() || !entry->is_object()) continue;
        std::set<std::string> unique;
        for (const json& c : entry->value("class", json::array()))
            if (c.is_object() && !c.contains("definedInSource")) unique.insert(str(c, "name"));
        spell.classes.assign(unique.begin(), unique.end());
    }
    return true;
}

std::vector<std::string> spellClassNames(const std::vector<Spell>& spells) {
    std::set<std::string> names;
    for (const Spell& spell : spells) names.insert(spell.classes.begin(), spell.classes.end());
    return {names.begin(), names.end()};
}

std::vector<const Spell*> filterSpells(const std::vector<Spell>& spells, const std::string& className, int minLevel,
                                       int maxLevel) {
    std::vector<const Spell*> out;
    for (const Spell& spell : spells) {
        if (spell.level < minLevel || spell.level > maxLevel) continue;
        if (!className.empty() &&
            std::find(spell.classes.begin(), spell.classes.end(), className) == spell.classes.end())
            continue;
        out.push_back(&spell);
    }
    return out;
}

// ---- Data directory --------------------------------------------------------------------

std::optional<std::string> readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

FiveToolsData loadFiveToolsData(const std::string& dataDir) {
    FiveToolsData data;
    std::string error;
    auto warn = [&](const std::string& file, const std::string& why) { data.warnings.push_back(file + ": " + why); };

    if (auto text = readTextFile(dataDir + "/loot.json")) {
        data.loot = parseLoot(*text, error);
        if (!data.loot) warn("loot.json", error);
    } else {
        warn("loot.json", "not found");
    }

    if (auto text = readTextFile(dataDir + "/items.json")) {
        data.items = parseItems(*text, error);
        if (!data.items) warn("items.json", error);
    } else {
        warn("items.json", "not found");
    }

    // Monsters: every file listed in bestiary/index.json, parsed together for _copy.
    if (const auto bestiaryIndex = readTextFile(dataDir + "/bestiary/index.json")) {
        const auto files = parseJson(*bestiaryIndex, error);
        std::vector<std::string> texts;
        if (files && files->is_object())
            for (const auto& [source, file] : files->items()) {
                if (!file.is_string()) continue;
                if (auto text = readTextFile(dataDir + "/bestiary/" + file.get<std::string>()))
                    texts.push_back(std::move(*text));
                else
                    warn("bestiary/" + file.get<std::string>(), "not found");
            }
        else
            warn("bestiary/index.json", "unexpected format");
        data.monsters = parseBestiary(texts, &data.warnings);
    } // no bestiary: optional (older data folders); the tracker shows how to get it

    const auto indexText = readTextFile(dataDir + "/spells/index.json");
    if (!indexText) {
        warn("spells/index.json", "not found");
        return data;
    }
    const auto index = parseJson(*indexText, error);
    if (!index || !index->is_object()) {
        warn("spells/index.json", error.empty() ? "unexpected format" : error);
        return data;
    }
    for (const auto& [source, file] : index->items()) {
        if (!file.is_string()) continue;
        const std::string name = "spells/" + file.get<std::string>();
        std::string path = dataDir;
        path += '/';
        path += name;
        const auto text = readTextFile(path);
        if (!text) {
            warn(name, "not found");
            continue;
        }
        if (auto spells = parseSpellFile(*text, error))
            data.spells.insert(data.spells.end(), spells->begin(), spells->end());
        else
            warn(name, error);
    }
    if (auto sources = readTextFile(dataDir + "/spells/sources.json")) {
        if (!applySpellClasses(data.spells, *sources, error)) warn("spells/sources.json", error);
    } else {
        warn("spells/sources.json", "not found (spells won't have class lists)");
    }
    std::sort(data.spells.begin(), data.spells.end(),
              [](const Spell& a, const Spell& b) { return a.level != b.level ? a.level < b.level : a.name < b.name; });
    return data;
}

} // namespace dnd
