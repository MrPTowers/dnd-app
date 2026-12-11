#include "core/bestiary.h"
#include "core/json_util.h"

#include "core/ability_scores.h"
#include "core/fivetools.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace dnd {

using nlohmann::json;

namespace {

// Type-tolerant field access (5etools data mixes numbers and strings in places).
const char* const kAbilities[] = {"str", "dex", "con", "int", "wis", "cha"};

std::string capitalize(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

std::string joinList(const std::vector<std::string>& items, const std::string& separator = ", ") {
    std::string out;
    for (const auto& item : items) {
        if (!out.empty()) out += separator;
        out += item;
    }
    return out;
}

// Case-insensitive replace of every `from` with `to`.
void replaceIgnoreCase(std::string& text, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    const std::string lowerFrom = toLower(from);
    std::string lower = toLower(text);
    for (std::size_t pos = 0; (pos = lower.find(lowerFrom, pos)) != std::string::npos;) {
        text.replace(pos, from.size(), to);
        lower.replace(pos, from.size(), toLower(to));
        pos += to.size();
    }
}

// Every string inside `j` (recursively), for _copy "replaceTxt".
void replaceInStrings(json& j, const std::string& from, const std::string& to) {
    if (j.is_string()) {
        auto s = j.get<std::string>();
        replaceIgnoreCase(s, from, to);
        j = s;
    } else if (j.is_array() || j.is_object()) {
        for (auto& child : j) replaceInStrings(child, from, to);
    }
}

std::string featureName(const json& f) { return f.is_object() ? jsonText(f, "name", "") : ""; }

// The subset of 5etools' _copy "_mod" modes that matter for stat blocks.
void applyMod(json& target, const std::string& prop, const json& mod) {
    const std::string mode = jsonText(mod, "mode", "");
    if (prop == "*") {
        if (mode == "replaceTxt") {
            for (const char* key : {"trait", "action", "bonus", "reaction", "legendary", "spellcasting"})
                if (target.contains(key))
                    replaceInStrings(target[key], jsonText(mod, "replace", ""), jsonText(mod, "with", ""));
        }
        return;
    }
    json& arr = target[prop];
    if (!arr.is_array()) arr = json::array();
    const auto items =
        mod.contains("items") ? (mod["items"].is_array() ? mod["items"] : json::array({mod["items"]})) : json::array();
    auto findIndex = [&arr](const std::string& name) {
        for (std::size_t i = 0; i < arr.size(); ++i)
            if (equalsIgnoreCase(featureName(arr[i]), name)) return static_cast<int>(i);
        return -1;
    };
    if (mode == "appendArr") {
        for (const auto& item : items) arr.push_back(item);
    } else if (mode == "prependArr") {
        json result = items;
        for (const auto& item : arr) result.push_back(item);
        arr = result;
    } else if (mode == "insertArr") {
        const int index = std::clamp(jsonInt(mod, "index", 0, true), 0, static_cast<int>(arr.size()));
        arr.insert(arr.begin() + index, items.begin(), items.end());
    } else if (mode == "replaceArr" || mode == "replaceOrAppendArr") {
        const std::string name =
            mod.contains("replace") && mod["replace"].is_string() ? mod["replace"].get<std::string>() : "";
        const int index = findIndex(name);
        if (index >= 0) {
            arr.erase(arr.begin() + index);
            arr.insert(arr.begin() + index, items.begin(), items.end());
        } else if (mode == "replaceOrAppendArr") {
            for (const auto& item : items) arr.push_back(item);
        }
    } else if (mode == "removeArr") {
        std::vector<std::string> names;
        if (mod.contains("names")) {
            if (mod["names"].is_array())
                for (const auto& n : mod["names"]) names.push_back(n.is_string() ? n.get<std::string>() : "");
            else if (mod["names"].is_string())
                names.push_back(mod["names"].get<std::string>());
        }
        for (const auto& n : names)
            if (const int index = findIndex(n); index >= 0) arr.erase(arr.begin() + index);
    }
}

using RawIndex = std::map<std::string, json>; // lower-case "name|source" -> monster

std::string rawKey(const std::string& name, const std::string& source) { return toLower(name + "|" + source); }

// Resolves "_copy" (recursively, guarding against loops).
json resolveCopy(const json& m, const RawIndex& index, int depth = 0) {
    if (!m.contains("_copy") || depth > 8) return m;
    const json& copy = m["_copy"];
    const auto base = index.find(rawKey(jsonText(copy, "name", ""), jsonText(copy, "source", "")));
    if (base == index.end()) return m;
    json result = resolveCopy(base->second, index, depth + 1);
    for (const char* drop : {"reprintedAs", "srd", "srd52", "basicRules", "basicRules2024", "legendaryGroup"})
        result.erase(drop);
    for (auto it = m.begin(); it != m.end(); ++it)
        if (it.key() != "_copy") result[it.key()] = it.value();
    if (copy.contains("_mod") && copy["_mod"].is_object()) {
        for (auto it = copy["_mod"].begin(); it != copy["_mod"].end(); ++it) {
            if (it.value().is_array())
                for (const auto& mod : it.value()) applyMod(result, it.key(), mod);
            else if (it.value().is_object())
                applyMod(result, it.key(), it.value());
            else if (it.value().is_string() && it.value().get<std::string>() == "remove")
                result.erase(it.key());
        }
    }
    return result;
}

// ---- Field formatting ----------------------------------------------------------------------

std::string sizeName(const std::string& code) {
    static const std::map<std::string, std::string> names = {{"T", "Tiny"},  {"S", "Small"}, {"M", "Medium"},
                                                             {"L", "Large"}, {"H", "Huge"},  {"G", "Gargantuan"}};
    const auto it = names.find(code);
    return it == names.end() ? code : it->second;
}

std::string typeText(const json& t) {
    if (t.is_string()) return t.get<std::string>();
    if (!t.is_object()) return "";
    std::string type;
    if (t.contains("type")) {
        if (t["type"].is_string())
            type = t["type"].get<std::string>();
        else if (t["type"].is_object() && t["type"].contains("choose")) {
            std::vector<std::string> options;
            for (const auto& c : t["type"]["choose"])
                if (c.is_string()) options.push_back(c.get<std::string>());
            type = joinList(options, " or ");
        }
    }
    if (t.contains("swarmSize") && t["swarmSize"].is_string())
        type = "swarm of " + sizeName(t["swarmSize"].get<std::string>()) + " " + type + "s";
    std::vector<std::string> tags;
    if (t.contains("tags"))
        for (const auto& tag : t["tags"]) {
            if (tag.is_string())
                tags.push_back(tag.get<std::string>());
            else if (tag.is_object())
                tags.push_back(trim(jsonText(tag, "prefix", "") + " " + jsonText(tag, "tag", "")));
        }
    if (!tags.empty()) type += " (" + joinList(tags) + ")";
    return type;
}

std::string alignmentWords(const std::vector<std::string>& codes) {
    static const std::map<std::string, std::string> words = {
        {"L", "lawful"}, {"N", "neutral"}, {"NX", "neutral"},  {"NY", "neutral"},     {"C", "chaotic"},
        {"G", "good"},   {"E", "evil"},    {"U", "unaligned"}, {"A", "any alignment"}};
    std::set<std::string> set(codes.begin(), codes.end());
    if (set.size() == 5 && set.count("NX") && set.count("NY")) return "any alignment";
    if (set == std::set<std::string>{"L", "NX", "C", "E"}) return "any evil alignment";
    if (set == std::set<std::string>{"L", "NX", "C", "G"}) return "any good alignment";
    if (set == std::set<std::string>{"NX", "C", "G", "NY", "E"}) return "any chaotic alignment";
    if (set == std::set<std::string>{"L", "NX", "G", "NY", "E"}) return "any lawful alignment";
    if (set == std::set<std::string>{"L", "G", "NY", "E"}) return "any non-chaotic alignment";
    if (set == std::set<std::string>{"C", "G", "NY", "E"}) return "any non-lawful alignment";
    if (codes.size() == 2 && codes[0] == "N" && codes[1] == "N") return "neutral";
    std::vector<std::string> parts;
    for (const auto& c : codes) {
        const auto it = words.find(c);
        parts.push_back(it == words.end() ? c : it->second);
    }
    return joinList(parts, " ");
}

std::string alignmentText(const json& a) {
    if (!a.is_array()) return "";
    std::vector<std::string> codes, options;
    for (const auto& item : a) {
        if (item.is_string())
            codes.push_back(item.get<std::string>());
        else if (item.is_object()) {
            if (item.contains("special"))
                options.push_back(jsonText(item, "special", ""));
            else if (item.contains("alignment")) {
                std::vector<std::string> sub;
                for (const auto& c : item["alignment"])
                    if (c.is_string()) sub.push_back(c.get<std::string>());
                std::string text = alignmentWords(sub);
                if (item.contains("chance")) text += " (" + std::to_string(jsonInt(item, "chance", 0, true)) + "%)";
                options.push_back(text);
            }
        }
    }
    if (!codes.empty()) options.insert(options.begin(), alignmentWords(codes));
    return joinList(options, " or ");
}

std::string speedText(const json& s) {
    if (!s.is_object()) return "";
    std::vector<std::string> parts;
    auto one = [](const json& v) -> std::string {
        if (v.is_number()) return std::to_string(v.get<int>()) + " ft.";
        if (v.is_object())
            return std::to_string(jsonInt(v, "number", 0, true)) + " ft." +
                   (v.contains("condition") ? " " + stripTags(jsonText(v, "condition", "")) : "");
        if (v.is_boolean()) return "equal to walking speed";
        return "";
    };
    if (s.contains("walk")) parts.push_back(one(s["walk"]));
    for (const char* mode : {"burrow", "climb", "fly", "swim"})
        if (s.contains(mode)) {
            std::string text = std::string(mode) + " " + one(s[mode]);
            if (std::string(mode) == "fly" && jsonFlag(s, "canHover") && text.find("hover") == std::string::npos)
                text += " (hover)";
            parts.push_back(text);
        }
    return joinList(parts);
}

std::string bonusMapText(const json& m) {
    if (!m.is_object()) return "";
    std::vector<std::string> parts;
    for (auto it = m.begin(); it != m.end(); ++it)
        if (it.value().is_string()) parts.push_back(capitalize(it.key()) + " " + it.value().get<std::string>());
    return joinList(parts);
}

std::string stringList(const json& a) {
    if (!a.is_array()) return a.is_string() ? stripTags(a.get<std::string>()) : "";
    std::vector<std::string> parts;
    for (const auto& item : a)
        if (item.is_string()) parts.push_back(stripTags(item.get<std::string>()));
    return joinList(parts);
}

// "resist"/"immune"/"vulnerable": plain types go into `types`; the printed text includes
// conditional entries ("bludgeoning, piercing, and slashing from nonmagical attacks").
void damageList(const json& a, const char* key, std::vector<std::string>& types, std::string& text) {
    if (!a.is_array()) return;
    std::vector<std::string> plain, conditional;
    for (const auto& item : a) {
        if (item.is_string()) {
            plain.push_back(item.get<std::string>());
            types.push_back(toLower(item.get<std::string>()));
        } else if (item.is_object()) {
            if (item.contains("special")) {
                conditional.push_back(stripTags(jsonText(item, "special", "")));
                continue;
            }
            std::vector<std::string> sub;
            if (item.contains(key))
                for (const auto& t : item[key])
                    if (t.is_string()) sub.push_back(t.get<std::string>());
            std::string part = joinList(sub);
            if (item.contains("note")) part += " " + stripTags(jsonText(item, "note", ""));
            if (item.contains("preNote")) {
                std::string pre = stripTags(jsonText(item, "preNote", ""));
                pre += ' ';
                part.insert(0, pre);
            }
            conditional.push_back(trim(part));
            if (!jsonFlag(item, "cond"))
                for (const auto& t : sub) types.push_back(toLower(t));
        }
    }
    text = joinList(plain);
    for (const auto& c : conditional) text += (text.empty() ? "" : "; ") + c;
}

std::string conditionImmuneText(const json& a) {
    if (!a.is_array()) return "";
    std::vector<std::string> parts;
    for (const auto& item : a) {
        if (item.is_string())
            parts.push_back(item.get<std::string>());
        else if (item.is_object() && item.contains("conditionImmune")) {
            std::string part = stringList(item["conditionImmune"]);
            if (item.contains("note")) part += " " + stripTags(jsonText(item, "note", ""));
            parts.push_back(part);
        } else if (item.is_object() && item.contains("special")) {
            parts.push_back(stripTags(jsonText(item, "special", "")));
        }
    }
    return joinList(parts);
}

// Flattens 5etools "entries" into paragraphs (tags kept).
void flattenEntries(const json& e, std::vector<std::string>& out, const std::string& prefix = "") {
    if (e.is_string()) {
        out.push_back(prefix + e.get<std::string>());
        return;
    }
    if (e.is_array()) {
        for (const auto& item : e) flattenEntries(item, out, prefix);
        return;
    }
    if (!e.is_object()) return;
    const std::string type = jsonText(e, "type", "");
    if (type == "list") {
        if (e.contains("items"))
            for (const auto& item : e["items"]) flattenEntries(item, out, prefix + "• ");
        return;
    }
    if (type == "table") {
        if (e.contains("rows"))
            for (const auto& row : e["rows"]) {
                std::vector<std::string> cells;
                if (row.is_array())
                    for (const auto& cell : row)
                        cells.push_back(cell.is_string()   ? cell.get<std::string>()
                                        : cell.is_number() ? std::to_string(cell.get<int>())
                                                           : "");
                out.push_back(prefix + joinList(cells, " | "));
            }
        return;
    }
    const std::string name = jsonText(e, "name", "");
    std::vector<std::string> inner;
    if (e.contains("entries")) flattenEntries(e["entries"], inner);
    if (e.contains("entry")) flattenEntries(e["entry"], inner);
    for (std::size_t i = 0; i < inner.size(); ++i) {
        std::string line = prefix;
        if (i == 0 && !name.empty()) {
            line += name;
            line += name.back() == '.' ? " " : ". ";
        }
        line += inner[i];
        out.push_back(std::move(line));
    }
    if (inner.empty() && !name.empty()) out.push_back(prefix + name);
}

std::vector<MonsterFeature> features(const json& j, const char* key) {
    std::vector<MonsterFeature> out;
    if (!j.contains(key) || !j[key].is_array()) return out;
    for (const auto& f : j[key]) {
        if (!f.is_object()) continue;
        MonsterFeature feature;
        feature.name = monsterPlainText(jsonText(f, "name", ""));
        if (f.contains("entries")) flattenEntries(f["entries"], feature.text);
        out.push_back(std::move(feature));
    }
    return out;
}

std::string spellNames(const json& list) {
    std::vector<std::string> names;
    if (list.is_array())
        for (const auto& s : list) {
            if (s.is_string())
                names.push_back(s.get<std::string>());
            else if (s.is_object() && s.contains("entry"))
                names.push_back(jsonText(s, "entry", ""));
        }
    return joinList(names);
}

// Monster "spellcasting" blocks as features.
MonsterFeature spellcastingFeature(const json& sc) {
    MonsterFeature f;
    f.name = stripTags(jsonText(sc, "name", "Spellcasting"));
    if (sc.contains("headerEntries")) flattenEntries(sc["headerEntries"], f.text);
    if (sc.contains("will")) f.text.push_back("At will: " + spellNames(sc["will"]));
    if (sc.contains("daily") && sc["daily"].is_object())
        for (auto it = sc["daily"].begin(); it != sc["daily"].end(); ++it) {
            std::string k = it.key();
            const bool each = !k.empty() && k.back() == 'e';
            if (each) k.pop_back();
            f.text.push_back(k + "/day" + (each ? " each" : "") + ": " + spellNames(it.value()));
        }
    if (sc.contains("spells") && sc["spells"].is_object())
        for (auto it = sc["spells"].begin(); it != sc["spells"].end(); ++it) {
            const json& level = it.value();
            std::string label = it.key() == "0" ? "Cantrips" : "Level " + it.key();
            if (level.contains("slots")) label += " (" + std::to_string(jsonInt(level, "slots", 0, true)) + " slots)";
            if (level.contains("spells")) f.text.push_back(label + ": " + spellNames(level["spells"]));
        }
    if (sc.contains("footerEntries")) flattenEntries(sc["footerEntries"], f.text);
    return f;
}

int proficiencyForChallenge(double cr) {
    if (cr < 5) return 2;
    return 2 + static_cast<int>((cr - 1) / 4); // 5-8: 3, 9-12: 4, ...
}

Monster toMonster(const json& j) {
    Monster m;
    m.name = jsonText(j, "name", "");
    m.source = jsonText(j, "source", "");
    m.edition = jsonText(j, "edition", "");
    std::vector<std::string> sizes;
    if (j.contains("size") && j["size"].is_array())
        for (const auto& s : j["size"])
            if (s.is_string()) sizes.push_back(sizeName(s.get<std::string>()));
    m.sizeType = trim(joinList(sizes, " or ") + " " + (j.contains("type") ? typeText(j["type"]) : ""));
    if (j.contains("alignment")) m.alignment = alignmentText(j["alignment"]);
    if (j.contains("ac") && j["ac"].is_array() && !j["ac"].empty()) {
        const json& ac = j["ac"][0];
        if (ac.is_number()) {
            m.armorClass = ac.get<int>();
        } else if (ac.is_object()) {
            m.armorClass = jsonInt(ac, "ac", 10, true);
            if (ac.contains("from")) m.armorNote = stringList(ac["from"]);
            if (ac.contains("special")) m.armorNote = stripTags(jsonText(ac, "special", ""));
        }
    }
    if (j.contains("hp") && j["hp"].is_object()) {
        m.hitPoints = std::max(1, jsonInt(j["hp"], "average", 1, true));
        m.hitDice = jsonText(j["hp"], "formula", "");
    }
    if (j.contains("speed")) m.speed = speedText(j["speed"]);
    for (std::size_t i = 0; i < 6; ++i)
        if (j.contains(kAbilities[i]) && j[kAbilities[i]].is_number()) m.stats[i] = j[kAbilities[i]].get<int>();
    if (j.contains("save")) m.saves = bonusMapText(j["save"]);
    if (j.contains("skill")) m.skills = bonusMapText(j["skill"]);
    if (j.contains("senses")) m.senses = stringList(j["senses"]);
    m.passivePerception = jsonInt(j, "passive", 10 + abilityModifier(m.stats[4]), true);
    if (j.contains("languages")) m.languages = stringList(j["languages"]);
    if (j.contains("resist")) damageList(j["resist"], "resist", m.resist, m.resistText);
    if (j.contains("immune")) damageList(j["immune"], "immune", m.immune, m.immuneText);
    if (j.contains("vulnerable")) damageList(j["vulnerable"], "vulnerable", m.vulnerable, m.vulnerableText);
    if (j.contains("conditionImmune")) m.conditionImmune = conditionImmuneText(j["conditionImmune"]);
    int xp = -1;
    if (j.contains("cr")) {
        if (j["cr"].is_string())
            m.challenge = j["cr"].get<std::string>();
        else if (j["cr"].is_object()) {
            m.challenge = jsonText(j["cr"], "cr", "0");
            xp = jsonInt(j["cr"], "xp", -1, true);
        }
    } else {
        m.challenge = "";
    }
    m.xp = xp >= 0 ? xp : xpForChallenge(m.challenge);

    m.initiativeBonus = abilityModifier(m.stats[1]);
    if (j.contains("initiative")) {
        const json& init = j["initiative"];
        if (init.is_number())
            m.initiativeBonus = init.get<int>();
        else if (init.is_object()) {
            if (init.contains("initiative"))
                m.initiativeBonus = jsonInt(init, "initiative", m.initiativeBonus, true);
            else if (init.contains("proficiency"))
                m.initiativeBonus += jsonInt(init, "proficiency", 0, true) *
                                     proficiencyForChallenge(std::max(0.0, challengeValue(m.challenge)));
        }
    }

    m.traits = features(j, "trait");
    m.actions = features(j, "action");
    m.bonusActions = features(j, "bonus");
    m.reactions = features(j, "reaction");
    m.legendary = features(j, "legendary");
    if (j.contains("spellcasting") && j["spellcasting"].is_array())
        for (const auto& sc : j["spellcasting"]) {
            if (!sc.is_object()) continue;
            const std::string as = jsonText(sc, "displayAs", "trait");
            auto& target = as == "action"     ? m.actions
                           : as == "bonus"    ? m.bonusActions
                           : as == "reaction" ? m.reactions
                                              : m.traits;
            target.push_back(spellcastingFeature(sc));
        }
    if (!m.legendary.empty())
        m.legendaryActions = j.contains("legendaryActions") ? jsonInt(j, "legendaryActions", 3, true) : 3;
    for (const auto& t : m.traits) {
        if (!containsIgnoreCase(t.name, "Legendary Resistance")) continue;
        const auto paren = t.name.find('(');
        if (paren != std::string::npos) m.legendaryResistances = std::max(1, std::atoi(t.name.c_str() + paren + 1));
    }
    m.hasLair = j.contains("legendaryGroup") || j.contains("legendaryActionsLair");
    if (j.contains("environment") && j["environment"].is_array())
        for (const auto& e : j["environment"])
            if (e.is_string()) {
                const std::string env = toLower(trim(e.get<std::string>()));
                m.environments.push_back(env.substr(0, env.find(','))); // "planar, acheron" -> "planar"
            }
    if (j.contains("reprintedAs") && j["reprintedAs"].is_array() && !j["reprintedAs"].empty()) {
        const json& r = j["reprintedAs"][0];
        m.reprintedAs = r.is_string() ? r.get<std::string>() : r.is_object() ? jsonText(r, "uid", "") : "";
    }
    return m;
}

} // namespace

std::string monsterPlainText(const std::string& text) {
    std::string out;
    for (const auto& segment : monsterTextSegments(text)) out += segment.text;
    return out;
}

std::vector<Monster> parseBestiary(const std::vector<std::string>& jsonTexts, std::vector<std::string>* warnings) {
    std::vector<json> raw;
    RawIndex index;
    for (std::size_t f = 0; f < jsonTexts.size(); ++f) {
        json doc = json::parse(jsonTexts[f], nullptr, false);
        if (doc.is_discarded() || !doc.is_object()) {
            if (warnings) warnings->push_back("bestiary file " + std::to_string(f + 1) + " is not valid JSON");
            continue;
        }
        if (!doc.contains("monster") || !doc["monster"].is_array()) continue;
        for (auto& m : doc["monster"]) {
            if (!m.is_object() || !m.contains("name")) continue;
            index[rawKey(jsonText(m, "name", ""), jsonText(m, "source", ""))] = m;
            raw.push_back(std::move(m));
        }
    }
    std::vector<Monster> monsters;
    monsters.reserve(raw.size());
    for (const auto& m : raw) {
        const json resolved = resolveCopy(m, index);
        if (resolved.contains("_copy")) continue; // base monster missing
        monsters.push_back(toMonster(resolved));
    }
    std::sort(monsters.begin(), monsters.end(), [](const Monster& a, const Monster& b) {
        const int c = toLower(a.name).compare(toLower(b.name));
        return c != 0 ? c < 0 : a.source < b.source;
    });
    return monsters;
}

bool is2024Source(const std::string& source) {
    static const std::set<std::string> sources = {"XMM", "XPHB", "XDMG"};
    return sources.count(source) > 0;
}

int editionOf(const std::string& editionField, const std::string& source) {
    if (editionField == "one") return 2024;
    if (editionField == "classic") return 2014;
    return is2024Source(source) ? 2024 : 2014;
}

bool monsterInEdition(const Monster& m, int edition) {
    if (edition == 2024) {
        const auto bar = m.reprintedAs.find('|');
        return m.reprintedAs.empty() || !is2024Source(bar == std::string::npos ? "" : m.reprintedAs.substr(bar + 1));
    }
    return editionOf(m.edition, m.source) != 2024;
}

double challengeValue(const std::string& cr) {
    const std::string t = trim(cr);
    if (t.empty()) return -1;
    const auto slash = t.find('/');
    try {
        if (slash != std::string::npos) return std::stod(t.substr(0, slash)) / std::stod(t.substr(slash + 1));
        return std::stod(t);
    } catch (...) {
        return -1;
    }
}

int xpForChallenge(const std::string& cr) {
    static const std::map<std::string, int> fractions = {{"0", 10}, {"1/8", 25}, {"1/4", 50}, {"1/2", 100}};
    static const int whole[] = {10,    200,   450,   700,   1100,  1800,   2300,   2900,   3900,  5000,  5900,
                                7200,  8400,  10000, 11500, 13000, 15000,  18000,  20000,  22000, 25000, 33000,
                                41000, 50000, 62000, 75000, 90000, 105000, 120000, 135000, 155000};
    const std::string t = trim(cr);
    if (const auto it = fractions.find(t); it != fractions.end()) return it->second;
    const double v = challengeValue(t);
    if (v < 1 || v > 30 || v != std::floor(v)) return 0;
    return whole[static_cast<int>(v)];
}

int challengeForXp(int xp) {
    int cr = 0;
    for (int c = 1; c <= 30; ++c)
        if (xpForChallenge(std::to_string(c)) <= xp) cr = c;
    return cr;
}

std::vector<TextSegment> monsterTextSegments(const std::string& text) {
    std::vector<TextSegment> out;
    auto plain = [&out](const std::string& s, bool bold = false) {
        if (s.empty()) return;
        if (!out.empty() && out.back().roll.empty() && out.back().link.empty() && !out.back().italic &&
            out.back().bold == bold)
            out.back().text += s;
        else
            out.emplace_back(s, "", bold);
    };
    static const std::map<std::string, std::string> attacks = {
        {"mw", "Melee Weapon Attack:"}, {"rw", "Ranged Weapon Attack:"}, {"mw,rw", "Melee or Ranged Weapon Attack:"},
        {"ms", "Melee Spell Attack:"},  {"rs", "Ranged Spell Attack:"},  {"ms,rs", "Melee or Ranged Spell Attack:"},
        {"m", "Melee Attack Roll:"},    {"r", "Ranged Attack Roll:"},    {"m,r", "Melee or Ranged Attack Roll:"}};
    std::size_t i = 0;
    while (i < text.size()) {
        const std::size_t open = text.find("{@", i);
        if (open == std::string::npos) {
            plain(text.substr(i));
            break;
        }
        plain(text.substr(i, open - i));
        int depth = 0;
        std::size_t end = open;
        for (; end < text.size(); ++end) {
            if (text[end] == '{')
                ++depth;
            else if (text[end] == '}' && --depth == 0)
                break;
        }
        if (end >= text.size()) {
            plain(text.substr(open));
            break;
        }
        const std::string inner = text.substr(open + 2, end - open - 2);
        const auto space = inner.find(' ');
        const std::string tag = inner.substr(0, space);
        const std::string arg = space == std::string::npos ? "" : trim(inner.substr(space + 1));
        const std::string shown = stripTags("{@" + inner + "}");
        if (tag == "hit") {
            const int bonus = std::atoi(arg.c_str());
            out.emplace_back((bonus >= 0 ? "+" : "") + std::to_string(bonus),
                             "1d20" + std::string(bonus >= 0 ? "+" : "") + std::to_string(bonus));
        } else if (tag == "damage" || tag == "dice" || tag == "d20") {
            const std::string formula = arg.substr(0, arg.find('|'));
            std::string label = shown.empty() ? formula : shown;
            std::string roll = formula;
            if (tag == "d20") {
                const int bonus = std::atoi(formula.c_str());
                label = (bonus >= 0 ? "+" : "") + std::to_string(bonus);
                roll = "1d20" + std::string(bonus >= 0 ? "+" : "") + std::to_string(bonus);
            }
            roll.erase(std::remove(roll.begin(), roll.end(), ' '), roll.end());
            // "1d6 + 2" -> "1d6+2"; the formula also accepts "×" (5etools uses plain x).
            out.emplace_back(label, roll);
        } else if (tag == "dc") {
            plain("DC " + arg.substr(0, arg.find('|')));
        } else if (tag == "atk" || tag == "atkr") {
            const auto it = attacks.find(arg);
            plain(it == attacks.end() ? "Attack:" : it->second, true);
        } else if (tag == "h") {
            plain("Hit:", true);
            plain(" ");
        } else if (tag == "m") {
            plain("Miss:", true);
            plain(" ");
        } else if (tag == "hom") {
            plain("Hit or Miss:", true);
            plain(" ");
        } else if (tag == "recharge") {
            const std::string from = arg.empty() ? "6" : arg;
            plain(from == "6" ? "(Recharge 6)" : "(Recharge " + from + "–6)");
        } else if (tag == "actSave") {
            plain(capitalize(arg == "str"   ? "strength"
                             : arg == "dex" ? "dexterity"
                             : arg == "con" ? "constitution"
                             : arg == "int" ? "intelligence"
                             : arg == "wis" ? "wisdom"
                             : arg == "cha" ? "charisma"
                                            : arg) +
                      " Saving Throw:",
                  true);
        } else if (tag == "actSaveFail") {
            plain(arg.empty() ? "Failure:" : "Failure by " + arg + " or More:", true);
        } else if (tag == "actSaveSuccess") {
            plain("Success:", true);
        } else if (tag == "actSaveSuccessOrFail") {
            plain("Failure or Success:", true);
        } else if (tag == "actTrigger") {
            plain("Trigger:", true);
        } else if (tag == "actResponse") {
            plain("Response:", true);
        } else if ((tag == "book" || tag == "adventure") && arg.find('|') != std::string::npos) {
            // {@book text|PHB|8|Section}: a link to that place in the book reader ("book:PHB|8|Section").
            TextSegment seg{stripTags(arg.substr(0, arg.find('|'))), "", false};
            seg.link = tag + ":" + arg.substr(arg.find('|') + 1);
            out.push_back(seg);
        } else if (tag == "book" || tag == "adventure" || tag == "filter") {
            // {@filter label|page|key=value}: the text, not the target.
            plain(stripTags(arg.substr(0, arg.find('|'))));
        } else if (tag == "b" || tag == "bold") {
            out.emplace_back(stripTags(arg), "", true);
        } else if (tag == "i" || tag == "italic") {
            TextSegment seg{stripTags(arg), "", false};
            seg.italic = true;
            out.push_back(seg);
        } else if (static const std::set<std::string> linkable = {"spell", "item", "creature", "condition", "disease",
                                                                  "status", "action", "variantrule", "race", "class",
                                                                  "feat", "background"};
                   linkable.count(tag) && !shown.empty()) {
            // {@spell Fireball|XPHB|display}: link to "spell:Fireball|XPHB".
            const auto parts = [&arg] {
                std::vector<std::string> v;
                std::size_t start = 0;
                while (true) {
                    const auto bar = arg.find('|', start);
                    v.push_back(arg.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
                    if (bar == std::string::npos) break;
                    start = bar + 1;
                }
                return v;
            }();
            TextSegment seg{shown, "", false};
            seg.link = tag + ":" + trim(parts[0]) + "|" + (parts.size() > 1 ? trim(parts[1]) : "");
            out.push_back(seg);
        } else {
            plain(shown);
        }
        i = end + 1;
    }
    return out;
}

std::string monsterStatBlockMarkdown(const Monster& m) {
    const auto mod = [](int score) {
        const int v = static_cast<int>(std::floor((score - 10) / 2.0));
        return (v >= 0 ? "+" : "") + std::to_string(v);
    };
    std::string out = "*" + m.sizeType + (m.alignment.empty() ? "" : ", " + m.alignment) + "*\n\n";
    std::vector<std::string> lines;
    lines.push_back("**Armor Class** " + std::to_string(m.armorClass) +
                    (m.armorNote.empty() ? "" : " (" + monsterPlainText(m.armorNote) + ")"));
    lines.push_back("**Hit Points** " + std::to_string(m.hitPoints) +
                    (m.hitDice.empty() ? "" : " (" + m.hitDice + ")"));
    lines.push_back("**Speed** " + m.speed);
    for (const auto& l : lines) out += l + "\n";
    out += "\n| STR | DEX | CON | INT | WIS | CHA |\n|---|---|---|---|---|---|\n|";
    for (int score : m.stats) out += " " + std::to_string(score) + " (" + mod(score) + ") |";
    out += "\n\n";
    lines.clear();
    const auto add = [&lines](const std::string& name, const std::string& text) {
        if (!text.empty()) lines.push_back("**" + name + "** " + monsterPlainText(text));
    };
    add("Saving Throws", m.saves);
    add("Skills", m.skills);
    add("Damage Vulnerabilities", m.vulnerableText);
    add("Damage Resistances", m.resistText);
    add("Damage Immunities", m.immuneText);
    add("Condition Immunities", m.conditionImmune);
    add("Senses",
        (m.senses.empty() ? "" : m.senses + ", ") + "passive Perception " + std::to_string(m.passivePerception));
    add("Languages", m.languages.empty() ? "-" : m.languages);
    add("Challenge", m.challenge + (m.xp > 0 ? " (" + std::to_string(m.xp) + " XP)" : ""));
    for (const auto& l : lines) out += l + "\n";
    const auto section = [&out](const char* title, const std::vector<MonsterFeature>& features) {
        if (features.empty()) return;
        if (title) out += std::string("\n### ") + title + "\n";
        for (const auto& f : features) {
            out += "\n";
            for (std::size_t i = 0; i < f.text.size(); ++i)
                out += (i == 0 ? "**" + monsterPlainText(f.name) + ".** " : std::string()) +
                       monsterPlainText(f.text[i]) + "\n\n";
            if (f.text.empty()) out += "**" + monsterPlainText(f.name) + ".**\n\n";
        }
    };
    section(nullptr, m.traits);
    section("Actions", m.actions);
    section("Bonus Actions", m.bonusActions);
    section("Reactions", m.reactions);
    section("Legendary Actions", m.legendary);
    return out;
}

} // namespace dnd
