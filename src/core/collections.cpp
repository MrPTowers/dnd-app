#include "core/collections.h"

#include "core/ability_scores.h"
#include "core/bestiary.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <set>

namespace dnd {

using nlohmann::json;

namespace {

std::string str(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

const char* shareName(CollectionShare s) {
    switch (s) {
    case CollectionShare::Everyone: return "everyone";
    case CollectionShare::Some: return "some";
    case CollectionShare::Nobody: break;
    }
    return "nobody";
}

} // namespace

bool Collection::sharedWithCharacter(const std::string& character) const {
    if (share == CollectionShare::Everyone) return true;
    if (share != CollectionShare::Some) return false;
    return std::any_of(sharedWith.begin(), sharedWith.end(),
                       [&character](const std::string& n) { return equalsIgnoreCase(n, character); });
}

bool Collection::contains(const CollectionEntry& e) const {
    return std::find(entries.begin(), entries.end(), e) != entries.end();
}

bool Collection::add(const CollectionEntry& e) {
    if (e.name.empty() || contains(e)) return false;
    entries.push_back(e);
    return true;
}

std::string collectionsPath(const std::string& worldFolder) {
    return (worldFolder.empty() ? std::string() : worldFolder + "/") + "DnD Toolbox/Collections.json";
}

std::vector<Collection> parseCollections(const std::string& text, std::string* error) {
    std::vector<Collection> out;
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("collections") || !j["collections"].is_array()) {
        if (error) *error = "not a collections file";
        return out;
    }
    std::set<std::string> ids;
    for (const auto& c : j["collections"]) {
        if (!c.is_object()) continue;
        Collection col;
        col.id = str(c, "id");
        col.name = str(c, "name");
        if (col.name.empty()) continue;
        const std::string share = str(c, "share");
        col.share = share == "everyone" ? CollectionShare::Everyone
                    : share == "some"   ? CollectionShare::Some
                                        : CollectionShare::Nobody;
        for (const auto& n : c.value("sharedWith", json::array()))
            if (n.is_string() && !n.get<std::string>().empty()) col.sharedWith.push_back(n.get<std::string>());
        for (const auto& e : c.value("entries", json::array())) {
            if (!e.is_object()) continue;
            col.add({str(e, "kind"), str(e, "name"), str(e, "source")});
        }
        if (col.id.empty() || ids.count(col.id)) col.id = newCollectionId(out);
        ids.insert(col.id);
        out.push_back(std::move(col));
    }
    return out;
}

std::string collectionsJson(const std::vector<Collection>& collections) {
    json arr = json::array();
    for (const auto& c : collections) {
        json entries = json::array();
        for (const auto& e : c.entries) entries.push_back({{"kind", e.kind}, {"name", e.name}, {"source", e.source}});
        json o = {{"id", c.id}, {"name", c.name}, {"share", shareName(c.share)}, {"entries", entries}};
        if (c.share == CollectionShare::Some) o["sharedWith"] = c.sharedWith;
        arr.push_back(std::move(o));
    }
    return json{{"version", 1}, {"collections", arr}}.dump(2) + "\n";
}

std::string newCollectionId(const std::vector<Collection>& collections) {
    for (int n = 1;; ++n) {
        const std::string id = "c" + std::to_string(n);
        if (std::none_of(collections.begin(), collections.end(), [&id](const Collection& c) { return c.id == id; }))
            return id;
    }
}

std::string uniqueCollectionName(const std::vector<Collection>& collections, const std::string& rawName) {
    const std::string name = trim(rawName).empty() ? std::string("Collection") : trim(rawName);
    auto taken = [&collections](const std::string& n) {
        return std::any_of(collections.begin(), collections.end(),
                           [&n](const Collection& c) { return equalsIgnoreCase(c.name, n); });
    };
    if (!taken(name)) return name;
    for (int n = 2;; ++n)
        if (!taken(name + " " + std::to_string(n))) return name + " " + std::to_string(n);
}

std::string collectionKindLabel(const std::string& kind) {
    static const std::vector<std::pair<std::string, std::string>> labels = {
        {"spell", "Spell"},     {"item", "Item"},     {"creature", "Monster"}, {"condition", "Condition"},
        {"disease", "Disease"}, {"status", "Status"}, {"action", "Action"},    {"variantrule", "Rule"},
        {"race", "Species"},    {"class", "Class"},   {"feat", "Feat"},        {"background", "Background"},
        {"quickref", "Rule"}};
    for (const auto& [k, label] : labels)
        if (equalsIgnoreCase(k, kind)) return label;
    return kind;
}

std::string collectionsPageJson(const std::vector<Collection>& collections, const std::string& character,
                                const std::function<std::string(const CollectionEntry&)>& text) {
    json arr = json::array();
    for (const auto& c : collections) {
        const bool include = character.empty() ? c.share == CollectionShare::Everyone
                                               : c.share == CollectionShare::Some && c.sharedWithCharacter(character);
        if (!include) continue;
        json entries = json::array();
        for (const auto& e : c.entries)
            entries.push_back({{"n", e.name}, {"k", collectionKindLabel(e.kind)}, {"s", e.source}, {"t", text(e)}});
        arr.push_back({{"id", c.id}, {"name", c.name}, {"entries", entries}});
    }
    return arr.dump();
}

std::string statblockMarkdown(const Statblock& s) {
    std::string md;
    if (!s.sizeType.empty() || !s.alignment.empty())
        md += "*" + s.sizeType + (s.alignment.empty() ? "" : ", " + s.alignment) + "*\n\n";
    md += "**Armor Class** " + std::to_string(s.armorClass) + "  \n";
    md += "**Hit Points** " + std::to_string(s.hitPoints) + (s.hitDice.empty() ? "" : " (" + s.hitDice + ")") + "  \n";
    if (!s.speed.empty()) md += "**Speed** " + s.speed + "  \n";
    md += "\n";
    static const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    std::vector<std::string> scores;
    for (std::size_t i = 0; i < 6; ++i) {
        const int mod = abilityModifier(s.stats[i]);
        scores.push_back(std::string("**") + names[i] + "** " + std::to_string(s.stats[i]) + " (" +
                         (mod >= 0 ? "+" : "") + std::to_string(mod) + ")");
    }
    std::string line;
    for (std::size_t i = 0; i < scores.size(); ++i) line += (i ? " · " : "") + scores[i];
    md += line + "\n\n";
    const std::pair<const char*, const std::string*> facts[] = {{"Vulnerabilities", &s.vulnerabilities},
                                                                {"Resistances", &s.resistances},
                                                                {"Immunities", &s.immunities},
                                                                {"Condition Immunities", &s.conditionImmunities},
                                                                {"Senses", &s.senses},
                                                                {"Languages", &s.languages}};
    bool any = false;
    for (const auto& [label, value] : facts)
        if (!value->empty()) {
            md += std::string("**") + label + "** " + *value + "  \n";
            any = true;
        }
    if (!s.challenge.empty()) {
        md += "**Challenge** " + s.challenge + "  \n";
        any = true;
    }
    if (any) md += "\n";
    const std::pair<const char*, const Statblock::Features*> sections[] = {{"", &s.traits},
                                                                           {"Actions", &s.actions},
                                                                           {"Bonus Actions", &s.bonusActions},
                                                                           {"Reactions", &s.reactions},
                                                                           {"Legendary Actions", &s.legendary}};
    for (const auto& [title, list] : sections) {
        if (list->empty()) continue;
        if (*title) md += std::string("### ") + title + "\n\n";
        for (const auto& [name, desc] : *list)
            md += (name.empty() ? "" : "***" + name + ".*** ") + monsterPlainText(desc) + "\n\n";
    }
    return md;
}

} // namespace dnd
