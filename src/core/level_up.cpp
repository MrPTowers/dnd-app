#include "core/level_up.h"

#include "core/bestiary.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>

namespace dnd {

using nlohmann::json;

namespace {

// The number a text starts with ("12 ft." -> 12), or `fallback`.
int leadingNumber(const std::string& text, int fallback) {
    char* end = nullptr;
    const long v = std::strtol(text.c_str(), &end, 10);
    return end == text.c_str() ? fallback : static_cast<int>(v);
}

// "Level 3: Spellcasting" -> 3 and "Spellcasting" (0 if the name isn't like that).
int featureLevel(const std::string& sectionName, std::string& name) {
    if (sectionName.rfind("Level ", 0) != 0) return 0;
    const auto colon = sectionName.find(": ");
    if (colon == std::string::npos) return 0;
    name = sectionName.substr(colon + 2);
    return leadingNumber(sectionName.substr(6, colon - 6), 0);
}

json features(const std::vector<EntryNode>& nodes, int maxLevel) {
    json out = json::array();
    for (const auto& n : nodes) {
        if (n.kind != EntryNode::Kind::Section || n.collapsible) continue;
        std::string name;
        const int level = featureLevel(n.name, name);
        if (level < 1 || level > maxLevel) continue;
        json f{{"level", level}, {"name", name}, {"text", nodesMarkdown(n.children)}};
        const json meta = n.meta.empty() ? json() : json::parse(n.meta, nullptr, false);
        if (meta.is_object() && meta.contains("resource")) f["resource"] = meta["resource"];
        if (meta.is_object() && meta.value("optional", false)) f["optional"] = true;
        out.push_back(f);
    }
    return out;
}

int hitDie(const RefEntry& e) {
    for (const auto& [k, v] : e.facts)
        if (k == "Hit Die" && v.size() > 1) return leadingNumber(v.substr(1), 8);
    return 8;
}

const RefEntry* classEntry(const ReferenceData& data, const std::string& name, int edition) {
    const RefEntry* best = nullptr;
    for (const auto& e : data.entries) {
        if (e.kind != RefKind::Class || e.subtitle != "Class" || !equalsIgnoreCase(e.name, name)) continue;
        if (e.edition() == edition) return &e;
        if (!best) best = &e;
    }
    return best;
}

// "School of Evocation (PHB)" -> "School of Evocation", "PHB".
void splitSource(const std::string& text, std::string& name, std::string& source) {
    name = text;
    source.clear();
    const auto open = text.rfind(" (");
    if (open != std::string::npos && text.back() == ')') {
        name = text.substr(0, open);
        source = text.substr(open + 2, text.size() - open - 3);
    }
}

// How many spells the class prepares (see the "Prepared Spells" fact): {"ability":"wis","half":false},
// {"table":[4,5,...]}, or null when it doesn't prepare spells.
json preparedRule(const RefEntry& e) {
    for (const auto& [k, v] : e.facts) {
        if (k != "Prepared Spells") continue;
        if (v.find("(by level)") != std::string::npos) {
            json table = json::array();
            std::size_t start = 0;
            while (start < v.size()) {
                char* end = nullptr;
                const long n = std::strtol(v.c_str() + start, &end, 10);
                if (end == v.c_str() + start) break;
                table.push_back(n);
                start = static_cast<std::size_t>(end - v.c_str());
                while (start < v.size() && (v[start] == ',' || v[start] == ' ')) ++start;
            }
            return {{"table", table}};
        }
        static const std::pair<const char*, const char*> kAbilities[] = {
            {"Strength", "str"},     {"Dexterity", "dex"}, {"Constitution", "con"},
            {"Intelligence", "int"}, {"Wisdom", "wis"},    {"Charisma", "cha"}};
        for (const auto& [name, key] : kAbilities)
            if (v.find(name) != std::string::npos) return {{"ability", key}, {"half", v.rfind("Half", 0) == 0}};
    }
    return nullptr;
}

// "2,2,3" -> [2,2,3].
json numberList(const std::string& text) {
    json out = json::array();
    std::size_t start = 0;
    while (start < text.size()) {
        const auto comma = std::min(text.find(',', start), text.size());
        out.push_back(std::atoi(text.substr(start, comma - start).c_str()));
        start = comma + 1;
    }
    return out;
}

// The class table's number columns ({"Rages":[2,2,3,...]}) and spell counts by level.
void addTables(json& out, const RefEntry& e) {
    json tables = json::object();
    for (const auto& [k, v] : e.filters)
        if (k.rfind("table:", 0) == 0) tables[k.substr(6)] = numberList(v);
    out["tables"] = tables;
    const auto cantrips = e.filters.find("progression:cantrips");
    out["cantrips"] = cantrips == e.filters.end() ? json() : numberList(cantrips->second);
    const auto known = e.filters.find("progression:known");
    out["known"] = known == e.filters.end() ? json() : numberList(known->second);
}

// Feats for the ASI step: name, category, prerequisite and ability increase as 5etools has them.
json featList(const ReferenceData& data, int edition) {
    json out = json::array();
    for (const auto& e : data.entries) {
        if (e.kind != RefKind::Feat || e.name == "Ability Score Improvement") continue;
        if (edition == 2024 ? e.reprinted : e.edition() == 2024) continue;
        json f{{"name", e.name}, {"source", e.source}, {"category", e.subtitle}, {"text", nodesMarkdown(e.body)}};
        const auto field = [&](const char* key) -> json {
            const auto it = e.filters.find(key);
            if (it == e.filters.end()) return nullptr;
            const json parsed = json::parse(it->second, nullptr, false);
            return parsed.is_discarded() ? json() : parsed;
        };
        f["pre"] = field("pre");
        f["ability"] = field("ability");
        f["repeatable"] = e.filters.count("repeatable") > 0;
        f["raw"] = e.raw.empty() ? json::object() : json::parse(e.raw, nullptr, false);
        f["homebrew"] = e.homebrew;
        out.push_back(f);
    }
    return out;
}

// 5etools casterProgression -> level up's caster kind ("" for none).
std::string casterOf(const std::string& progression) {
    if (progression == "full") return "full";
    if (progression == "1/2") return "half";
    if (progression == "1/3") return "third";
    if (progression == "pact") return "pact";
    if (progression == "artificer") return "artificer";
    return "";
}

std::string metaCaster(const std::string& meta) {
    const json m = meta.empty() ? json() : json::parse(meta, nullptr, false);
    return m.is_object() && m.contains("caster") && m["caster"].is_string() ? casterOf(m["caster"].get<std::string>())
                                                                            : "";
}

json classJson(const ReferenceData& data, const RefEntry& entry, int maxLevel) {
    // The class with the workshop's subclasses for it (their own entries, "Cleric: Ember Domain")
    // folded in like the book ones. Edition -1 keeps them out of the subclass level below.
    RefEntry e = entry;
    for (const auto& o : data.entries) {
        if (o.kind != RefKind::Class || o.subtitle != "Subclass of " + entry.name) continue;
        EntryNode sub;
        sub.kind = EntryNode::Kind::Section;
        sub.collapsible = true;
        sub.edition = -1;
        const auto colon = o.name.find(": ");
        sub.name = (colon == std::string::npos ? o.name : o.name.substr(colon + 2)) + " (" + o.source + ")";
        sub.children = o.body;
        const auto caster = o.filters.find("caster");
        if (caster != o.filters.end()) sub.meta = json{{"caster", caster->second}}.dump();
        e.body.push_back(std::move(sub));
    }
    json subs = json::array();
    // The level the subclass is chosen at: its first feature (only this edition's subclasses count:
    // a 2024 class also lists the older subclasses, which start earlier).
    int subclassLevel = 0;
    for (const auto& n : e.body) {
        if (n.kind != EntryNode::Kind::Section || !n.collapsible) continue;
        std::string name, source;
        splitSource(n.name, name, source);
        if ((n.edition ? n.edition : editionOf("", source)) != e.edition()) continue;
        for (const auto& f : n.children) {
            std::string ignored;
            const int level = featureLevel(f.name, ignored);
            if (level > 0 && (subclassLevel == 0 || level < subclassLevel)) subclassLevel = level;
        }
    }
    if (subclassLevel == 0) subclassLevel = 3;
    // Every subclass up to the class's level: Manage character can switch to any of them.
    for (const auto& n : e.body) {
        if (n.kind != EntryNode::Kind::Section || !n.collapsible) continue;
        std::string name, source;
        splitSource(n.name, name, source);
        json sub{{"name", name},
                 {"source", source},
                 {"caster", metaCaster(n.meta)},
                 {"features", features(n.children, maxLevel)}};
        const json meta = n.meta.empty() ? json() : json::parse(n.meta, nullptr, false);
        // Its picks (Maneuvers...) and its always-prepared spells with the class level each comes at (they go
        // when it's swapped out or the level is lost).
        if (meta.is_object() && meta.contains("options")) sub["options"] = meta["options"];
        if (meta.is_object() && meta.contains("spells") && meta["spells"].is_array()) {
            json names = json::array();
            for (const auto& group : meta["spells"]) {
                if (!group.is_object() || !group.contains("prepared") || !group["prepared"].is_object()) continue;
                for (const auto& [lvl, list] : group["prepared"].items())
                    for (const auto& item : list)
                        if (item.is_string()) {
                            std::string spell = item.get<std::string>();
                            spell = spell.substr(0, spell.find('|'));
                            spell = spell.substr(0, spell.find('#'));
                            const RefEntry* sp = data.find(RefKind::Spell, spell, "", e.edition() == 2024);
                            names.push_back({{"name", sp ? sp->name : spell}, {"level", leadingNumber(lvl, 1)}});
                        }
            }
            sub["spells"] = names;
        }
        subs.push_back(sub);
    }
    json out{{"name", e.name},
             {"source", e.source},
             {"edition", e.edition()},
             {"hitDie", hitDie(e)},
             {"subclassLevel", subclassLevel},
             {"caster", e.filters.count("caster") ? casterOf(e.filters.at("caster")) : ""},
             {"prepared", preparedRule(e)},
             {"features", features(e.body, maxLevel)},
             {"subclasses", subs},
             {"start", e.raw.empty() ? json::object() : json::parse(e.raw, nullptr, false)},
             {"homebrew", e.homebrew}};
    addTables(out, e);
    return out;
}

// A spell's short details for Manage spells (spells.json): subtitle, casting time, range, duration,
// components and the text (plain, capped).
json spellInfoJson(const RefEntry& e) {
    json out{{"s", e.subtitle}};
    for (const auto& [k, v] : e.facts) {
        if (k == "Casting Time") out["t"] = v;
        if (k == "Range") out["r"] = v;
        if (k == "Duration") out["d"] = v;
        if (k == "Components") out["c"] = v;
    }
    std::string text = referenceNoteText(e);
    if (text.rfind("---", 0) == 0) { // drop the note's front matter
        const auto end = text.find("\n---", 3);
        if (end != std::string::npos) text = trim(text.substr(end + 4));
    }
    if (text.size() > 1500) text = text.substr(0, 1500) + "...";
    out["x"] = text;
    return out;
}

// A class's spells of one edition as [name, level, legacy]: legacy is 1 for a 2014 spell (D&D Beyond's
// "Legacy" tag). With `info`, also fills "<edition>|<name>" -> spellInfoJson for each.
json spellList(const ReferenceData& data, const std::string& className, int edition, json* info = nullptr) {
    json out = json::array();
    for (const auto& e : data.entries) {
        if (e.kind != RefKind::Spell) continue;
        if (edition == 2024 ? e.reprinted : e.edition() == 2024) continue;
        const auto cls = e.filters.find("class");
        if (cls == e.filters.end() && className != "*") continue;
        bool listed = false;
        std::size_t start = 0;
        while (className != "*" && start <= cls->second.size() && !listed) { // "Bard, Sorcerer, Wizard"
            const auto comma = std::min(cls->second.find(',', start), cls->second.size());
            listed = equalsIgnoreCase(trim(cls->second.substr(start, comma - start)), className);
            start = comma + 1;
        }
        if (!listed && className != "*") continue;
        const auto lv = e.filters.find("level");
        const int level = lv == e.filters.end() ? 0 : leadingNumber(lv->second, 0); // "Cantrip" -> 0
        const int own = e.edition() == 2024 ? 2024 : 2014;
        out.push_back(json::array({e.name, level, own == 2014 ? 1 : 0}));
        if (info) {
            const std::string key = std::to_string(own) + "|" + e.name;
            if (!info->contains(key)) (*info)[key] = spellInfoJson(e);
        }
    }
    return out;
}

// The character builder's species and backgrounds of one edition: name, source, homebrew, the
// Reference facts and text, and the 5etools choice fields ("raw"); a subrace names its species.
json builderEntries(const ReferenceData& data, RefKind kind, int edition) {
    json out = json::array();
    for (const auto& e : data.entries) {
        if (e.kind != kind || e.source.rfind("UA", 0) == 0) continue;
        if (edition == 2024 ? e.reprinted : e.edition() == 2024) continue;
        json facts = json::array();
        for (const auto& [k, v] : e.facts) facts.push_back(json::array({k, v}));
        json item{{"name", e.name},
                  {"source", e.source},
                  {"homebrew", e.homebrew},
                  {"facts", facts},
                  {"text", nodesMarkdown(e.body)},
                  {"raw", e.raw.empty() ? json::object() : json::parse(e.raw, nullptr, false)}};
        static const std::string kSub = "Subrace of ";
        if (e.subtitle.rfind(kSub, 0) == 0) {
            item["parent"] = e.subtitle.substr(kSub.size());
            // Its text starts with its species' (the page shows both): keep only its own part.
            for (const auto& p : out)
                if (p["name"] == item["parent"] && !p.contains("parent") &&
                    p["source"] == item["raw"].value("_parentSource", std::string())) {
                    const std::string own = item["text"].get<std::string>(), base = p["text"].get<std::string>();
                    if (own.rfind(base, 0) == 0) item["text"] = own.substr(base.size());
                }
        }
        out.push_back(item);
    }
    return out;
}

// A builder slot's chosen class and subclass ("Name|Source" in its draft), as a class line, so
// level-up data has them in full for a higher starting level.
std::optional<CharacterClass> draftClass(const Character& c) {
    if (c.buildState != "building" || c.buildDraft.empty()) return std::nullopt;
    const json d = json::parse(c.buildDraft, nullptr, false);
    if (!d.is_object() || !d.contains("class") || !d["class"].is_string()) return std::nullopt;
    CharacterClass k;
    const std::string cls = d["class"].get<std::string>();
    k.name = cls.substr(0, cls.find('|'));
    if (k.name.empty()) return std::nullopt;
    const json sub = d.value("picks", json::object()).value("class.sub", json::array());
    if (sub.is_array() && !sub.empty() && sub[0].is_string())
        k.subclass = sub[0].get<std::string>().substr(0, sub[0].get<std::string>().find('|'));
    return k;
}

} // namespace

std::pair<std::shared_ptr<const std::string>, std::shared_ptr<const std::string>>
splitBuilderData(std::shared_ptr<const std::string> text) {
    if (!text || text->find("\"builder\"") == std::string::npos) return {std::move(text), nullptr};
    json all = json::parse(*text, nullptr, false);
    if (!all.is_object() || !all.contains("builder")) return {std::move(text), nullptr};
    auto builder = std::make_shared<const std::string>(all["builder"].dump());
    all.erase("builder");
    return {std::make_shared<const std::string>(all.dump()), std::move(builder)};
}

std::vector<CharacterSpell> subclassSpells(const ReferenceData& data, const Character& c) {
    std::vector<CharacterSpell> out;
    for (const auto& k : c.classes) {
        if (trim(k.subclass).empty()) continue;
        const RefEntry* e = classEntry(data, k.name, c.edition);
        if (!e) continue;
        const json* best = nullptr;
        json found;
        for (const auto& node : e->body) {
            if (node.meta.empty()) continue;
            json meta = json::parse(node.meta, nullptr, false);
            if (!meta.is_object() || !meta.contains("spells")) continue;
            const std::string name = meta.value("name", std::string()), shortName = meta.value("short", std::string());
            if (!equalsIgnoreCase(name, k.subclass) && !equalsIgnoreCase(shortName, k.subclass) &&
                toLower(k.subclass).find(toLower(shortName)) == std::string::npos)
                continue;
            if (!best || node.edition == c.edition) { // the character's edition's version when both exist
                found = std::move(meta);
                best = &found;
            }
        }
        if (!best) continue;
        for (const auto& group : found["spells"]) {
            if (!group.is_object() || !group.contains("prepared") || !group["prepared"].is_object()) continue;
            for (const auto& [lvl, list] : group["prepared"].items()) {
                if (leadingNumber(lvl, 99) > k.level || !list.is_array()) continue;
                for (const auto& item : list) {
                    if (!item.is_string()) continue;
                    std::string name = item.get<std::string>();
                    name = name.substr(0, name.find('|'));
                    name = name.substr(0, name.find('#'));
                    const RefEntry* sp = data.find(RefKind::Spell, name, "", c.edition == 2024);
                    CharacterSpell spell;
                    spell.name = sp ? sp->name : name;
                    if (sp) {
                        const auto lv = sp->filters.find("level");
                        spell.level = lv == sp->filters.end() ? 0 : leadingNumber(lv->second, 0);
                    }
                    spell.prepared = true;
                    spell.alwaysPrepared = true;
                    spell.source = k.name;
                    if (std::none_of(out.begin(), out.end(),
                                     [&](const CharacterSpell& x) { return equalsIgnoreCase(x.name, spell.name); }))
                        out.push_back(spell);
                }
            }
        }
    }
    return out;
}

std::vector<ClassSpell> classSpells(const ReferenceData& data, const std::string& className, int edition) {
    std::vector<ClassSpell> out;
    for (const auto& x : spellList(data, className, edition))
        out.push_back({x[0].get<std::string>(), x[1].get<int>(), x[2].get<int>() != 0 ? 2014 : 2024});
    return out;
}

int classSpellLimit(const ReferenceData& data, const Character& c, const CharacterClass& k) {
    const RefEntry* e = classEntry(data, k.name, c.edition);
    if (!e) return -1;
    const auto at = [&k](const json& table) {
        if (!table.is_array() || table.empty()) return -1;
        const auto i = static_cast<std::size_t>(std::clamp(k.level, 1, static_cast<int>(table.size())) - 1);
        return table[i].is_number() ? table[i].get<int>() : -1;
    };
    if (casterKind(k.name) == "known") {
        const auto known = e->filters.find("progression:known");
        if (known != e->filters.end()) return at(numberList(known->second));
    }
    const json rule = preparedRule(*e);
    if (rule.is_null()) return -1;
    if (rule.contains("table")) return at(rule["table"]);
    const auto key = std::find(kAbilityKeys.begin(), kAbilityKeys.end(), rule.value("ability", std::string()));
    if (key == kAbilityKeys.end()) return -1;
    const int mod = c.modifier(static_cast<Ability>(key - kAbilityKeys.begin()));
    return std::max(1, (rule.value("half", false) ? k.level / 2 : k.level) + mod);
}

std::pair<std::shared_ptr<const std::string>, std::shared_ptr<const std::string>>
splitSpellInfo(std::shared_ptr<const std::string> text) {
    if (!text || text->find("\"spellInfo\"") == std::string::npos) return {std::move(text), nullptr};
    json all = json::parse(*text, nullptr, false);
    if (!all.is_object() || !all.contains("spellInfo")) return {std::move(text), nullptr};
    auto info = std::make_shared<const std::string>(all["spellInfo"].dump());
    all.erase("spellInfo");
    return {std::make_shared<const std::string>(all.dump()), std::move(info)};
}

std::string levelUpSignature(const std::vector<Character>& party) {
    std::set<std::string> parts;
    for (const auto& c : party) {
        parts.insert("edition|" + std::to_string(c.edition));
        for (const auto& k : c.classes) parts.insert(std::to_string(c.edition) + "|" + toLower(k.name));
    }
    for (const auto& c : party)
        if (c.buildState == "building") {
            parts.insert("build|" + std::to_string(c.edition));
            if (const auto k = draftClass(c)) parts.insert(std::to_string(c.edition) + "|" + toLower(k->name));
        }
    std::string out;
    for (const auto& p : parts) out += p + ";";
    return out;
}

std::string levelUpDataJson(const ReferenceData& data, const std::vector<Character>& party,
                            const std::vector<std::string>& worldSources) {
    json classes = json::array();
    json spells = json::object();
    std::set<std::string> done; // "<edition>|<name>" with all features
    std::set<int> editions;
    json spellInfo = json::object();
    // A class's list in both editions: Manage spells shows 2014 ("Legacy") and 2024 spells, like D&D Beyond.
    const auto addSpells = [&](const RefEntry& e, int edition) {
        for (const int ed : {edition, edition == 2024 ? 2014 : 2024}) {
            const std::string key = std::to_string(ed) + "|" + e.name;
            if (!spells.contains(key)) spells[key] = spellList(data, e.name, ed, &spellInfo);
        }
    };
    // Classes in the party: everything, every subclass in full (one entry per class and edition).
    std::set<std::string> added;
    for (const auto& c : party) {
        editions.insert(c.edition);
        std::vector<CharacterClass> lines = c.classes;
        if (const auto k = draftClass(c)) lines.push_back(*k); // the class a builder slot picked
        for (const auto& k : lines) {
            const RefEntry* e = classEntry(data, k.name, c.edition);
            if (!e) continue;
            const std::string key = std::to_string(e->edition()) + "|" + e->name + "|";
            done.insert(std::to_string(c.edition) + "|" + toLower(e->name));
            addSpells(*e, c.edition);
            if (!added.insert(key).second) continue;
            classes.push_back(classJson(data, *e, 20));
        }
    }
    // Every other class, for multiclassing: level 1 only.
    for (const int edition : editions) {
        std::set<std::string> names;
        for (const auto& e : data.entries)
            if (e.kind == RefKind::Class && e.subtitle == "Class" && e.source.rfind("UA", 0) != 0 &&
                e.name.find("Sidekick") == std::string::npos)
                names.insert(e.name);
        for (const auto& name : names) {
            if (done.count(std::to_string(edition) + "|" + toLower(name))) continue;
            const RefEntry* e = classEntry(data, name, edition);
            if (!e || !added.insert(std::to_string(e->edition()) + "|" + e->name + "|").second) continue;
            classes.push_back(classJson(data, *e, 1));
            addSpells(*e, edition);
        }
    }
    // Every spell of each edition ("<edition>|*"): the fallback for a class without a list (a homebrew
    // caster, or a subclass that casts from a class that doesn't).
    for (const int edition : editions) spells[std::to_string(edition) + "|*"] = spellList(data, "*", edition);
    json feats = json::object();
    for (const int edition : editions) feats[std::to_string(edition)] = featList(data, edition);
    json out{{"classes", classes}, {"spells", spells}, {"feats", feats}};
    if (!spellInfo.empty()) out["spellInfo"] = spellInfo; // served apart as spells.json (splitSpellInfo)
    // The builder's part, for Manage character and the builder: optional features (invocations, metamagic...),
    // species and backgrounds of the party's editions, and which books are core and which homebrew is the
    // world's; gear for starting equipment only while a slot is being built.
    std::set<int> building;
    for (const auto& c : party)
        if (c.buildState == "building") building.insert(c.edition);
    if (!party.empty()) {
        json builder{{"core", json::array({"PHB", "XPHB", "DMG", "XDMG", "MM", "XMM"})},
                     {"worldSources", worldSources}};
        builder["optional"] =
            data.optionalFeaturesJson.empty() ? json::array() : json::parse(data.optionalFeaturesJson, nullptr, false);
        builder["species"] = json::object();
        builder["backgrounds"] = json::object();
        for (const int edition : editions) {
            builder["species"][std::to_string(edition)] = builderEntries(data, RefKind::Race, edition);
            builder["backgrounds"][std::to_string(edition)] = builderEntries(data, RefKind::Background, edition);
        }
        if (!building.empty()) {
            // Mundane gear for starting equipment: "name|source" (lower case) -> its fields.
            json items = json::object();
            for (const auto& e : data.entries)
                if (e.kind == RefKind::Item && !e.raw.empty()) {
                    json item = json::parse(e.raw, nullptr, false);
                    if (!item.is_object()) continue;
                    item["name"] = e.name;
                    item["source"] = e.source;
                    items[toLower(e.name + "|" + e.source)] = item;
                }
            builder["items"] = items;
        }
        out["builder"] = builder;
    }
    return out.dump();
}

} // namespace dnd
