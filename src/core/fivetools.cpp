#include "core/fivetools.h"
#include "core/json_util.h"

#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

namespace dnd {

// Fills Spell::classes from spells/sources.json content.
static bool applySpellClasses(std::vector<Spell>& spells, const std::string& sourcesJson, std::string& error);

using nlohmann::json;

namespace {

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
    TreasureRoll roll{jsonInt(*it, "type"), jsonString(*it, "amount", "1")};
    if (roll.type == 0) return std::nullopt; // e.g. dragon hoards use typeTable instead
    return roll;
}

LootTable parseLootTable(const json& j) {
    LootTable table;
    table.name = jsonString(j, "name");
    table.source = jsonString(j, "source");
    table.crMin = jsonInt(j, "crMin");
    table.crMax = jsonInt(j, "crMax", 30);
    if (j.contains("coins")) table.coins = parseCoins(j["coins"]);
    for (const json& r : j.value("table", json::array())) {
        LootRow row;
        row.min = jsonInt(r, "min");
        row.max = jsonInt(r, "max", row.min);
        if (r.contains("coins")) row.coins = parseCoins(r["coins"]);
        row.gems = parseTreasureRoll(r, "gems");
        row.artObjects = parseTreasureRoll(r, "artObjects");
        for (const json& m : r.value("magicItems", json::array()))
            if (m.is_object()) row.magicItems.push_back({jsonString(m, "type"), jsonString(m, "amount", "1")});
        table.rows.push_back(std::move(row));
    }
    return table;
}

ValuedTable parseValuedTable(const json& j) {
    ValuedTable table;
    table.source = jsonString(j, "source");
    table.type = jsonInt(j, "type");
    for (const json& e : j.value("table", json::array()))
        if (e.is_string()) table.entries.push_back(stripTags(e.get<std::string>()));
    return table;
}

MagicItemEntry parseMagicItemEntry(const json& r) {
    MagicItemEntry entry;
    entry.min = jsonInt(r, "min");
    entry.max = jsonInt(r, "max", entry.min);
    entry.item = stripTags(jsonString(r, "item"));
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
        MagicItemTable table{jsonString(t, "name"), jsonString(t, "source"), jsonString(t, "type"), {}};
        for (const json& r : t.value("table", json::array())) table.rows.push_back(parseMagicItemEntry(r));
        data.magicItems.push_back(std::move(table));
    }
    return data;
}

// ---- Items -----------------------------------------------------------------------------

const Item* ItemData::find(const std::string& name, const std::string& preferredSource) const {
    const std::string key = toLower(name);
    const Item* match = nullptr;
    for (const Item& item : items) {
        if (toLower(item.name) != key) continue;
        if (preferredSource.empty() || item.source == preferredSource) return &item;
        if (!match) match = &item;
    }
    return match;
}

namespace {
// "reqAttune": true / "by a wizard" -> "yes" / "by a wizard".
std::string attunementText(const json& i) {
    if (!i.contains("reqAttune")) return "";
    const json& a = i["reqAttune"];
    if (a.is_boolean()) return a.get<bool>() ? "yes" : "";
    return a.is_string() ? a.get<std::string>() : "";
}

void flattenItemEntries(const json& e, std::vector<std::string>& out, const std::string& prefix = "") {
    if (e.is_string()) {
        out.push_back(prefix + e.get<std::string>());
    } else if (e.is_array()) {
        for (const auto& x : e) flattenItemEntries(x, out, prefix);
    } else if (e.is_object()) {
        const std::string type = jsonString(e, "type");
        if (type == "list") {
            for (const auto& x : e.value("items", json::array())) flattenItemEntries(x, out, prefix + "\u2022 ");
        } else if (type == "table") {
            for (const auto& row : e.value("rows", json::array())) {
                std::string line;
                if (row.is_array())
                    for (const auto& cell : row)
                        line +=
                            (line.empty() ? "" : " | ") + (cell.is_string() ? cell.get<std::string>() : cell.dump());
                out.push_back(prefix + line);
            }
        } else {
            std::vector<std::string> inner;
            flattenItemEntries(e.value("entries", json::array()), inner);
            if (e.contains("entry")) flattenItemEntries(e["entry"], inner);
            const std::string name = jsonString(e, "name");
            for (std::size_t k = 0; k < inner.size(); ++k) {
                std::string line = prefix;
                if (k == 0 && !name.empty()) {
                    line += name;
                    line += ". ";
                }
                line += inner[k];
                out.push_back(std::move(line));
            }
        }
    }
}

} // namespace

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
        item.name = jsonString(i, "name");
        item.source = jsonString(i, "source");
        item.rarity = jsonString(i, "rarity");
        item.type = stripSource(jsonString(i, "type"));
        item.valueCp = jsonInt(i, "value");
        item.wondrous = i.value("wondrous", false);
        item.staff = i.value("staff", false);
        item.loot = !i.value("dndToolboxNoLoot", false);
        item.attunement = attunementText(i);
        if (i.contains("entries")) flattenItemEntries(i["entries"], item.entries);
        if (!item.name.empty()) data.items.push_back(std::move(item));
    }
    for (const json& g : j->value("itemGroup", json::array())) {
        auto& members = data.groups[jsonString(g, "name")];
        if (!members.empty()) continue; // keep the first (usually DMG) version of a group
        for (const json& m : g.value("items", json::array()))
            if (m.is_string()) members.push_back(stripSource(m.get<std::string>()));
    }
    return data;
}

std::string expandMagicVariants(const std::string& baseJson, const std::string& variantsJson) {
    json out = {{"item", json::array()}};
    const json base = json::parse(baseJson, nullptr, false), variants = json::parse(variantsJson, nullptr, false);
    if (!base.is_object() || !variants.is_object()) return out.dump();
    const auto matches = [](const json& b, const json& want) { // {"sword": true} or {"type": "M"}
        if (!want.is_object()) return false;
        for (auto it = want.begin(); it != want.end(); ++it) {
            const auto have = b.find(it.key());
            if (have == b.end()) return false;
            if (*have == it.value()) continue;
            // "type": "M" also matches "M|XPHB".
            if (have->is_string() && it.value().is_string() &&
                have->get<std::string>().rfind(it.value().get<std::string>() + "|", 0) == 0)
                continue;
            return false;
        }
        return true;
    };
    for (const json& v : variants.value("magicvariant", json::array())) {
        if (!v.is_object()) continue;
        const json inherits = v.value("inherits", json::object());
        for (const json& b : base.value("baseitem", json::array())) {
            if (!b.is_object()) continue;
            bool ok = false;
            for (const json& r : v.value("requires", json::array())) ok = ok || matches(b, r);
            const json excludes = v.value("excludes", json::object());
            for (auto it = excludes.begin(); ok && it != excludes.end(); ++it) {
                const auto have = b.find(it.key());
                if (have == b.end()) continue;
                const json list = it.value().is_array() ? it.value() : json::array({it.value()});
                for (const auto& x : list)
                    ok = ok && *have != x &&
                         !(have->is_string() && x.is_string() &&
                           equalsIgnoreCase(have->get<std::string>(), x.get<std::string>()));
            }
            if (!ok) continue;
            json item = b;
            for (auto it = inherits.begin(); it != inherits.end(); ++it)
                if (it.key() != "namePrefix" && it.key() != "nameSuffix" && it.key() != "nameRemove")
                    item[it.key()] = it.value();
            std::string name = jsonString(b, "name");
            if (const std::string remove = jsonString(inherits, "nameRemove"); !remove.empty())
                if (const auto at = name.find(remove); at != std::string::npos) name.erase(at, remove.size());
            item["name"] = jsonString(inherits, "namePrefix") + name + jsonString(inherits, "nameSuffix");
            item["baseItem"] = jsonString(b, "name") + "|" + jsonString(b, "source");
            if (v.value("dndToolboxNoLoot", false)) item["dndToolboxNoLoot"] = true;
            // {=bonusWeapon}, {=dmgType} and the like: the item's own values.
            std::string text = item.value("entries", json::array()).dump();
            for (std::size_t open = text.find("{="); open != std::string::npos; open = text.find("{=", open)) {
                const auto close = text.find('}', open);
                if (close == std::string::npos) break;
                const std::string key = text.substr(open + 2, close - open - 2);
                std::string value = item.contains(key) && item[key].is_string() ? item[key].get<std::string>() : "";
                if (key == "dmgType") {
                    static const std::map<std::string, std::string> types = {
                        {"B", "bludgeoning"}, {"P", "piercing"}, {"S", "slashing"}};
                    const auto t = types.find(value);
                    if (t != types.end()) value = t->second;
                }
                text.replace(open, close - open + 1, value);
            }
            item["entries"] = json::parse(text, nullptr, false).is_discarded() ? json::array() : json::parse(text);
            out["item"].push_back(std::move(item));
        }
    }
    return out.dump();
}

bool parseItemVariants(ItemData& items, const std::string& baseJson, const std::string& variantsJson,
                       std::string& error) {
    const auto base = parseJson(baseJson, error);
    const auto variants = parseJson(variantsJson, error);
    if (!base || !variants || !base->is_object() || !variants->is_object()) return false;
    for (const json& b : base->value("baseitem", json::array())) {
        BaseItem item;
        item.name = jsonString(b, "name");
        item.source = jsonString(b, "source");
        item.type = jsonString(b, "type");
        item.edition = jsonString(b, "edition");
        item.valueCp = jsonInt(b, "value");
        for (auto it = b.begin(); it != b.end(); ++it)
            if (it.value().is_boolean()) item.flags[it.key()] = it.value().get<bool>();
        if (!item.name.empty()) items.baseItems.push_back(std::move(item));
    }
    for (const json& v : variants->value("magicvariant", json::array())) {
        MagicVariant variant;
        variant.name = jsonString(v, "name");
        const json inherits = v.value("inherits", json::object());
        variant.source = jsonString(inherits, "source");
        variant.edition = jsonString(v, "edition", jsonString(inherits, "edition"));
        variant.prefix = jsonString(inherits, "namePrefix");
        variant.suffix = jsonString(inherits, "nameSuffix");
        variant.rarity = jsonString(inherits, "rarity");
        variant.attunement = attunementText(inherits);
        for (const json& r : v.value("requires", json::array())) {
            std::map<std::string, std::string> req;
            for (auto it = r.begin(); it != r.end(); ++it)
                req[it.key()] = it.value().is_string()    ? it.value().get<std::string>()
                                : it.value().is_boolean() ? (it.value().get<bool>() ? "true" : "false")
                                                          : it.value().dump();
            variant.requirements.push_back(std::move(req));
        }
        const json excludes = v.value("excludes", json::object());
        for (auto it = excludes.begin(); it != excludes.end(); ++it) {
            auto& list = variant.excludes[it.key()];
            if (it.value().is_array())
                for (const auto& x : it.value()) list.push_back(x.is_string() ? x.get<std::string>() : x.dump());
            else
                list.push_back(it.value().is_string()    ? it.value().get<std::string>()
                               : it.value().is_boolean() ? (it.value().get<bool>() ? "true" : "false")
                                                         : it.value().dump());
        }
        std::vector<std::string> entries;
        if (inherits.contains("entries")) flattenItemEntries(inherits["entries"], entries);
        // Fill {=bonusWeapon} style placeholders from the variant's own properties.
        for (auto& e : entries)
            for (std::size_t open; (open = e.find("{=")) != std::string::npos;) {
                const auto close = e.find('}', open);
                if (close == std::string::npos) break;
                const std::string key = e.substr(open + 2, close - open - 2);
                const std::string value =
                    inherits.contains(key) && inherits[key].is_string() ? inherits[key].get<std::string>() : "";
                e.replace(open, close - open + 1, value);
            }
        variant.entries = std::move(entries);
        if (!variant.name.empty()) items.variants.push_back(std::move(variant));
    }
    return true;
}

const MagicVariant* findVariant(const ItemData& items, const std::string& name, const std::string& source) {
    const MagicVariant* match = nullptr;
    for (const auto& v : items.variants) {
        if (!equalsIgnoreCase(v.name, name)) continue;
        if (source.empty() || v.source == source) return &v;
        if (!match) match = &v;
    }
    return match;
}

std::vector<const BaseItem*> variantBases(const ItemData& items, const MagicVariant& variant) {
    std::vector<const BaseItem*> same, any;
    const int edition = editionOf(variant.edition, variant.source);
    for (const auto& b : items.baseItems) {
        auto matchesReq = [&b](const std::map<std::string, std::string>& req) {
            for (const auto& [key, value] : req) {
                if (key == "type") {
                    if (!equalsIgnoreCase(b.type, value)) return false;
                } else if (key == "name") {
                    if (!equalsIgnoreCase(b.name, value)) return false;
                } else {
                    const auto f = b.flags.find(key);
                    if ((f != b.flags.end() && f->second ? "true" : "false") != value) return false;
                }
            }
            return true;
        };
        if (!variant.requirements.empty() &&
            std::none_of(variant.requirements.begin(), variant.requirements.end(), matchesReq))
            continue;
        bool excluded = false;
        for (const auto& [key, values] : variant.excludes)
            for (const auto& value : values) {
                const auto f = b.flags.find(key);
                const bool flagMatch = f != b.flags.end() && (f->second ? "true" : "false") == value;
                excluded = excluded || (key == "name" && equalsIgnoreCase(b.name, value)) ||
                           (key == "type" && equalsIgnoreCase(b.type, value)) || flagMatch;
            }
        if (excluded) continue;
        any.push_back(&b);
        if (editionOf(b.edition, b.source) == edition) same.push_back(&b);
    }
    return same.empty() ? any : same;
}

std::string resolveVariant(const ItemData& items, const MagicVariant& variant, Rng& rng, std::string* base) {
    const auto bases = variantBases(items, variant);
    if (bases.empty()) return "";
    const BaseItem* b = bases[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(bases.size()) - 1))];
    if (base) *base = b->name;
    return variant.prefix + b->name + variant.suffix;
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
        spell.name = jsonString(s, "name");
        spell.source = jsonString(s, "source");
        spell.level = jsonInt(s, "level");
        spell.school = schoolName(jsonString(s, "school"));
        // Homebrew spells may list their classes themselves (official ones use sources.json).
        if (s.contains("classes") && s["classes"].is_object())
            for (const json& c : s["classes"].value("fromClassList", json::array())) {
                const std::string name = jsonString(c, "name");
                if (!name.empty() && std::find(spell.classes.begin(), spell.classes.end(), name) == spell.classes.end())
                    spell.classes.push_back(name);
            }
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
            if (c.is_object() && !c.contains("definedInSource")) unique.insert(jsonString(c, "name"));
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

FiveToolsCounts countFiveToolsData(const std::string& dataDir) {
    // The distinct names in the arrays `keys` of each file; nullopt when none of the files is there.
    const auto count = [&dataDir](std::initializer_list<const char*> files,
                                  std::initializer_list<const char*> keys) -> std::optional<int> {
        std::set<std::string> names;
        bool found = false;
        for (const char* file : files) {
            const auto text = readTextFile(std::string(dataDir).append("/").append(file));
            if (!text) continue;
            found = true;
            const json j = json::parse(*text, nullptr, false);
            if (!j.is_object()) continue;
            for (const char* key : keys)
                if (const auto it = j.find(key); it != j.end() && it->is_array())
                    for (const auto& e : *it)
                        if (e.is_object() && e.contains("name") && e["name"].is_string())
                            names.insert(toLower(e["name"].get<std::string>()));
        }
        return found ? std::optional<int>(static_cast<int>(names.size())) : std::nullopt;
    };
    FiveToolsCounts c;
    std::vector<std::string> classFiles;
    if (const auto index = readTextFile(dataDir + "/class/index.json")) {
        const json j = json::parse(*index, nullptr, false);
        if (j.is_object())
            for (const auto& [source, file] : j.items())
                if (file.is_string()) classFiles.push_back("class/" + file.get<std::string>());
        std::set<std::string> names;
        for (const auto& file : classFiles)
            if (const auto text = readTextFile(std::string(dataDir).append("/").append(file))) {
                const json cj = json::parse(*text, nullptr, false);
                if (cj.is_object() && cj.contains("class") && cj["class"].is_array())
                    for (const auto& e : cj["class"])
                        if (e.is_object() && e.contains("name") && e["name"].is_string())
                            names.insert(toLower(e["name"].get<std::string>()));
            }
        c.classes = static_cast<int>(names.size());
    }
    c.species = count({"races.json"}, {"race"});
    c.backgrounds = count({"backgrounds.json"}, {"background"});
    c.feats = count({"feats.json"}, {"feat"});
    c.conditions = count({"conditionsdiseases.json"}, {"condition", "disease", "status"});
    c.rules = count({"actions.json", "variantrules.json"}, {"action", "variantrule"});
    c.randomTables = count({"generated/gendata-tables.json"}, {"table"});
    c.books = count({"books.json"}, {"book"});
    c.adventures = count({"adventures.json"}, {"adventure"});
    return c;
}

std::optional<std::string> readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

FiveToolsData loadFiveToolsData(const std::string& dataDir, const std::vector<std::string>& homebrew,
                                const LoadProgress& progress) {
    auto report = [&](int percent, const char* step) {
        if (progress) progress(percent, step);
    };
    FiveToolsData data;
    report(0, "loot tables");
    std::string error;
    auto warn = [&](const std::string& file, const std::string& why) { data.warnings.push_back(file + ": " + why); };

    if (auto text = readTextFile(dataDir + "/loot.json")) {
        data.loot = parseLoot(*text, error);
        if (!data.loot) warn("loot.json", error);
    } else {
        warn("loot.json", "not found");
    }

    report(5, "items");
    if (auto text = readTextFile(dataDir + "/items.json")) {
        data.items = parseItems(*text, error);
        if (!data.items) warn("items.json", error);
    } else {
        warn("items.json", "not found");
    }
    // Optional: base items and magic variants ("+1 Weapon" -> "+1 Longsword").
    if (data.items)
        if (const auto base = readTextFile(dataDir + "/items-base.json"))
            if (const auto variants = readTextFile(dataDir + "/magicvariants.json"))
                if (!parseItemVariants(*data.items, *base, *variants, error)) warn("magicvariants.json", error);

    // Monsters: every file listed in bestiary/index.json, parsed together for _copy.
    report(25, "monsters");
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
        texts.insert(texts.end(), homebrew.begin(), homebrew.end());
        data.monsters = parseBestiary(texts, &data.warnings);
    } else if (!homebrew.empty()) {
        data.monsters = parseBestiary(homebrew, &data.warnings);
    } // no bestiary: optional (older data folders); the tracker shows how to get it

    // Homebrew items (shops, loot cards, the Reference).
    report(70, "spells");
    std::optional<std::string> baseItems;
    for (const auto& text : homebrew) {
        // Generic variants become one item per base item they fit.
        if (text.find("\"magicvariant\"") != std::string::npos) {
            if (!baseItems) baseItems = readTextFile(dataDir + "/items-base.json").value_or("{}");
            std::string ignored;
            if (auto items = parseItems(expandMagicVariants(*baseItems, text), ignored)) {
                if (!data.items) data.items = ItemData{};
                data.items->items.insert(data.items->items.end(), items->items.begin(), items->items.end());
            }
        }
        if (text.find("\"item\"") == std::string::npos) continue;
        std::string ignored;
        if (auto items = parseItems(text, ignored)) {
            if (!data.items) data.items = ItemData{};
            data.items->items.insert(data.items->items.end(), items->items.begin(), items->items.end());
        }
    }
    auto addHomebrewSpells = [&] {
        for (const auto& text : homebrew) {
            if (text.find("\"spell\"") == std::string::npos) continue;
            std::string ignored;
            if (auto spells = parseSpellFile(text, ignored))
                data.spells.insert(data.spells.end(), spells->begin(), spells->end());
        }
        std::sort(data.spells.begin(), data.spells.end(), [](const Spell& a, const Spell& b) {
            return a.level != b.level ? a.level < b.level : a.name < b.name;
        });
    };

    const auto indexText = readTextFile(dataDir + "/spells/index.json");
    if (!indexText) {
        warn("spells/index.json", "not found");
        addHomebrewSpells();
        return data;
    }
    const auto index = parseJson(*indexText, error);
    if (!index || !index->is_object()) {
        warn("spells/index.json", error.empty() ? "unexpected format" : error);
        addHomebrewSpells();
        return data;
    }
    const std::size_t spellFiles = std::max<std::size_t>(index->size(), 1);
    std::size_t spellFile = 0;
    for (const auto& [source, file] : index->items()) {
        report(70 + static_cast<int>(28 * spellFile++ / spellFiles), "spells");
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
    addHomebrewSpells();
    return data;
}

} // namespace dnd
