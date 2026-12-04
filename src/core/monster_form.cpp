#include "core/monster_form.h"

#include "core/text.h"

#include <cctype>
#include <regex>
#include <sstream>

namespace dnd {

using nlohmann::json;

namespace {

Statblock::Features features(const std::vector<MonsterFeature>& in) {
    Statblock::Features out;
    out.reserve(in.size());
    for (const auto& f : in) {
        std::string text;
        for (const auto& p : f.text) text += (text.empty() ? "" : " ") + p;
        out.emplace_back(f.name, text);
    }
    return out;
}

// "a, b; c" -> ["a", "b", "c"]; "" and dashes -> [].
json list(const std::string& text, bool lower) {
    json out = json::array();
    std::string part;
    const auto flush = [&] {
        std::string t = trim(part);
        part.clear();
        if (t.empty() || t == "-" || t == "—") return;
        out.push_back(lower ? toLower(t) : t);
    };
    for (const char ch : text) {
        if (ch == ',' || ch == ';')
            flush();
        else
            part += ch;
    }
    flush();
    return out;
}

json featuresJson(const Statblock::Features& in) {
    json out = json::array();
    for (const auto& [name, text] : in) out.push_back({{"name", name}, {"entries", json::array({text})}});
    return out;
}

int modifier(int score) { return score / 2 - 5; }

} // namespace

Statblock monsterForm(const Monster& m) {
    Statblock s;
    s.name = m.name;
    s.armorClass = m.armorClass;
    s.hitPoints = m.hitPoints;
    s.hitDice = m.hitDice;
    s.initiativeModifier = m.initiativeBonus;
    s.stats = m.stats;
    s.challenge = m.challenge;
    s.sizeType = m.sizeType;
    s.alignment = m.alignment;
    s.speed = m.speed;
    s.senses = m.senses;
    s.languages = m.languages;
    s.resistances = m.resistText;
    s.immunities = m.immuneText;
    s.vulnerabilities = m.vulnerableText;
    s.conditionImmunities = m.conditionImmune;
    s.traits = features(m.traits);
    s.actions = features(m.actions);
    s.bonusActions = features(m.bonusActions);
    s.reactions = features(m.reactions);
    s.legendary = features(m.legendary);
    return s;
}

std::optional<Statblock> monsterFormFromJson(const json& raw) {
    if (!raw.is_object() || !raw.contains("name")) return std::nullopt;
    json entry = raw;
    if (!entry.contains("source")) entry["source"] = "Draft";
    const auto monsters = parseBestiary({json{{"monster", json::array({entry})}}.dump()});
    if (monsters.empty()) return std::nullopt;
    return monsterForm(monsters.front());
}

void writeSizeType(json& out, const std::string& text) {
    static const std::pair<const char*, const char*> sizes[] = {{"tiny", "T"},  {"small", "S"}, {"medium", "M"},
                                                                {"large", "L"}, {"huge", "H"},  {"gargantuan", "G"}};
    std::string rest = trim(text);
    std::string size = "M";
    const std::string first = toLower(rest.substr(0, rest.find(' ')));
    for (const auto& [word, code] : sizes)
        if (first == word) {
            size = code;
            rest = trim(rest.substr(std::min(rest.size(), first.size())));
        }
    out["size"] = json::array({size});
    std::string tags;
    if (const auto open = rest.find('('); open != std::string::npos) {
        tags = rest.substr(open + 1, rest.find(')', open) - open - 1);
        rest = trim(rest.substr(0, open));
    }
    const std::string type = toLower(rest.empty() ? std::string("humanoid") : rest);
    if (tags.empty())
        out["type"] = type;
    else
        out["type"] = {{"type", type}, {"tags", list(tags, true)}};
}

json alignmentJson(const std::string& text) {
    const std::string t = toLower(trim(text));
    if (t.empty() || t == "unaligned") return json::array({"U"});
    if (t == "any alignment" || t == "any") return json::array({"A"});
    if (t == "neutral" || t == "true neutral") return json::array({"N"});
    static const std::pair<const char*, const char*> words[] = {
        {"lawful", "L"}, {"neutral", "N"}, {"chaotic", "C"}, {"good", "G"}, {"evil", "E"}};
    json out = json::array();
    std::string word;
    std::istringstream in(t);
    while (in >> word) {
        bool known = false;
        for (const auto& [w, code] : words)
            if (word == w) {
                out.push_back(code);
                known = true;
            }
        if (!known) return json::array({{{"special", trim(text)}}});
    }
    return out.size() == 2 ? out : json::array({{{"special", trim(text)}}});
}

json speedJson(const std::string& text) {
    static const std::regex part(R"((walk|fly|swim|climb|burrow)?\s*(\d+)\s*ft\.?\s*(\(hover\))?)", std::regex::icase);
    json out = json::object();
    for (auto it = std::sregex_iterator(text.begin(), text.end(), part); it != std::sregex_iterator(); ++it) {
        const std::string mode = (*it)[1].matched ? toLower((*it)[1].str()) : "walk";
        out[mode] = std::stoi((*it)[2].str());
        if ((*it)[3].matched) out["canHover"] = true;
    }
    if (out.empty()) out["walk"] = 30;
    return out;
}

json monsterJsonFromForm(const json& raw, const Statblock& before, const Statblock& after) {
    json out = raw.is_object() ? raw : json::object();
    const bool all = !out.contains("name");
    const auto changed = [all](const auto& a, const auto& b) { return all || a != b; };
    if (changed(before.name, after.name)) out["name"] = trim(after.name);
    if (changed(before.sizeType, after.sizeType)) writeSizeType(out, after.sizeType);
    if (changed(before.alignment, after.alignment)) out["alignment"] = alignmentJson(after.alignment);
    if (changed(before.armorClass, after.armorClass)) {
        if (out.contains("ac") && out["ac"].is_array() && !out["ac"].empty() && out["ac"][0].is_object())
            out["ac"][0]["ac"] = after.armorClass; // keeps "from": ["natural armor"]
        else
            out["ac"] = json::array({after.armorClass});
    }
    if (changed(before.hitPoints, after.hitPoints) || changed(before.hitDice, after.hitDice)) {
        out["hp"] = {{"average", after.hitPoints}};
        if (!trim(after.hitDice).empty()) out["hp"]["formula"] = trim(after.hitDice);
    }
    if (changed(before.speed, after.speed)) out["speed"] = speedJson(after.speed);
    static const char* const keys[] = {"str", "dex", "con", "int", "wis", "cha"};
    for (std::size_t i = 0; i < 6; ++i)
        if (changed(before.stats[i], after.stats[i])) out[keys[i]] = after.stats[i];
    if (changed(before.senses, after.senses) || changed(before.stats[4], after.stats[4])) {
        json senses = json::array();
        int passive = 10 + modifier(after.stats[4]);
        static const std::regex passiveRe(R"(passive perception\s*(\d+))", std::regex::icase);
        for (const auto& s : list(after.senses, false)) {
            std::smatch m;
            const std::string text = s.get<std::string>();
            if (std::regex_search(text, m, passiveRe))
                passive = std::stoi(m[1].str());
            else
                senses.push_back(text);
        }
        if (changed(before.senses, after.senses)) {
            if (senses.empty())
                out.erase("senses");
            else
                out["senses"] = senses;
        }
        out["passive"] = passive;
    }
    if (changed(before.languages, after.languages)) {
        const json langs = list(after.languages, false);
        if (langs.empty())
            out.erase("languages");
        else
            out["languages"] = langs;
    }
    const auto damage = [&](const std::string& a, const std::string& b, const char* key) {
        if (!changed(a, b)) return;
        const json l = list(b, true);
        if (l.empty())
            out.erase(key);
        else
            out[key] = l;
    };
    damage(before.resistances, after.resistances, "resist");
    damage(before.immunities, after.immunities, "immune");
    damage(before.vulnerabilities, after.vulnerabilities, "vulnerable");
    damage(before.conditionImmunities, after.conditionImmunities, "conditionImmune");
    if (changed(before.challenge, after.challenge)) {
        if (out.contains("cr") && out["cr"].is_object())
            out["cr"]["cr"] = trim(after.challenge);
        else
            out["cr"] = trim(after.challenge);
    }
    // Spellcasting blocks show up among the features: once any feature list changes, every list is
    // written from the form and the spellcasting blocks go (their text is in the lists now).
    const bool featuresChanged = changed(before.traits, after.traits) || changed(before.actions, after.actions) ||
                                 changed(before.bonusActions, after.bonusActions) ||
                                 changed(before.reactions, after.reactions) ||
                                 changed(before.legendary, after.legendary);
    const bool rewriteAll = featuresChanged && out.contains("spellcasting");
    if (rewriteAll) out.erase("spellcasting");
    const auto section = [&](const Statblock::Features& a, const Statblock::Features& b, const char* key) {
        if (!rewriteAll && !changed(a, b)) return;
        if (b.empty())
            out.erase(key);
        else
            out[key] = featuresJson(b);
    };
    section(before.traits, after.traits, "trait");
    section(before.actions, after.actions, "action");
    section(before.bonusActions, after.bonusActions, "bonus");
    section(before.reactions, after.reactions, "reaction");
    section(before.legendary, after.legendary, "legendary");
    return out;
}

} // namespace dnd
