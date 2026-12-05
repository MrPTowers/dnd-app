#include "core/effect_table.h"

#include "core/bestiary.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

namespace dnd {

namespace {

constexpr int kMinute = 10, kTenMinutes = 100, kHour = 600, kEightHours = 4800;

CharacterEffect effect(const char* name, const char* source, int rounds, bool concentration) {
    CharacterEffect e;
    e.name = name;
    e.source = source;
    e.rounds = rounds;
    e.concentration = concentration;
    return e;
}

int classLevel(const Character& c, const std::string& name) {
    int level = 0;
    for (const auto& k : c.classes)
        if (toLower(k.name) == toLower(name)) level += k.level;
    return level;
}

std::string withSign(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

} // namespace

// What an effect does, for its chip's tooltip: "AC +2, attacks +1d4, until a long rest".
std::string effectSummary(const dnd::CharacterEffect& e) {
    std::vector<std::string> parts;
    if (e.ac != 0) parts.push_back("AC " + withSign(e.ac));
    if (e.speed != 0) parts.push_back("speed " + withSign(e.speed) + " ft.");
    if (e.speedPercent != 100) parts.push_back("speed x" + std::to_string(e.speedPercent) + "%");
    const std::pair<const char*, const std::string*> terms[] = {
        {"attacks ", &e.attack},      {"damage ", &e.damage},          {"saves ", &e.save},
        {"checks ", &e.check},        {"advantage on ", &e.advantage}, {"disadvantage on ", &e.disadvantage},
        {"resistance to ", &e.resist}};
    for (const auto& [label, text] : terms)
        if (!text->empty()) parts.push_back(label + *text);
    if (e.rounds > 0) parts.push_back(std::to_string(e.rounds) + " rounds left");
    if (e.concentration) parts.emplace_back("ends with concentration");
    static const char* kNames[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    for (std::size_t i = 0; i < 6; ++i) {
        if (e.abilitySet[i] > 0) parts.push_back(std::string(kNames[i]) + " " + std::to_string(e.abilitySet[i]));
        if (e.abilityBonus[i] != 0) parts.push_back(std::string(kNames[i]) + " " + withSign(e.abilityBonus[i]));
    }
    if (!e.until.empty()) parts.emplace_back(e.until == "short" ? "until a short rest" : "until a long rest");
    std::string text = e.name + (e.source.empty() ? "" : " (" + e.source + ")");
    for (std::size_t i = 0; i < parts.size(); ++i) text += (i == 0 ? "\n" : ", ") + parts[i];
    if (!e.notes.empty()) text += "\n" + e.notes;
    return text;
}

std::vector<CharacterEffect> effectTable(const Character& c) {
    std::vector<CharacterEffect> t;
    const bool rules2024 = c.edition == 2024;
    const auto add = [&t](CharacterEffect e) -> CharacterEffect& { return t.emplace_back(std::move(e)); };

    // Spells
    add(effect("Aid", "Spell", kEightHours, false)).notes =
        "Hit point maximum and current HP +5 (+5 per slot level above 2nd).";
    {
        auto& e = add(effect("Bane", "Spell", kMinute, true));
        e.attack = "-1d4";
        e.save = "-1d4";
    }
    add(effect("Barkskin", "Spell", kHour, !rules2024)).notes =
        rules2024 ? "AC can't be less than 17." : "AC can't be less than 16.";
    {
        auto& e = add(effect("Bless", "Spell", kMinute, true));
        e.attack = "+1d4";
        e.save = "+1d4";
    }
    add(effect("Blur", "Spell", kMinute, true)).notes =
        "Attack rolls against you have disadvantage (unless the attacker doesn't rely on sight).";
    {
        auto& e = add(effect("Divine Favor", "Spell", kMinute, !rules2024));
        e.damage = "+1d4";
        e.notes = "Weapon attacks deal an extra 1d4 radiant damage.";
    }
    {
        auto& e = add(effect("Enlarge", "Spell", kMinute, true));
        e.damage = "+1d4";
        e.advantage = "str checks, str saves";
        e.notes = "Size one larger; weapon attacks deal an extra 1d4 damage.";
    }
    {
        auto& e = add(effect("Reduce", "Spell", kMinute, true));
        e.damage = "-1d4";
        e.disadvantage = "str checks, str saves";
        e.notes = "Size one smaller; weapon attacks deal 1d4 less damage (minimum 1).";
    }
    add(effect("Expeditious Retreat", "Spell", kTenMinutes, true)).notes =
        "Dash as a bonus action on each of your turns.";
    add(effect("Fly", "Spell", kTenMinutes, true)).notes = "Flying speed 60 ft.";
    {
        auto& e = add(effect("Foresight", "Spell", kEightHours, false));
        e.advantage = "attacks, saves, checks";
        e.notes = "Attack rolls against you have disadvantage.";
    }
    {
        auto& e = add(effect("Guidance", "Spell", kMinute, true));
        e.check = "+1d4";
        e.notes = "One ability check (then it ends).";
    }
    {
        auto& e = add(effect("Haste", "Spell", kMinute, true));
        e.ac = 2;
        e.speedPercent = 200;
        e.advantage = "dex saves";
        e.notes =
            "One extra action each turn (one weapon attack, Dash, Disengage, Hide or Use an Object). When it ends, "
            "you can't move or take actions until after your next turn.";
    }
    add(effect("Heroism", "Spell", kMinute, true)).notes = "Immune to the Frightened condition; temporary HP equal to "
                                                           "your spellcasting modifier at the start of each turn.";
    {
        auto& e = add(effect("Hex", "Spell", kHour, true));
        e.damage = "+1d6";
        e.notes =
            "Extra 1d6 necrotic damage against the cursed target only; disadvantage on its checks with one ability.";
    }
    {
        auto& e = add(effect("Hunter's Mark", "Spell", kHour, true));
        e.damage = "+1d6";
        e.notes = "Extra 1d6 damage against the marked target only; advantage on checks to find it.";
    }
    add(effect("Invisibility", "Spell", kHour, true)).notes =
        "Invisible until you attack, cast a spell or deal damage.";
    {
        auto& e = add(effect("Longstrider", "Spell", kHour, false));
        e.speed = 10;
    }
    {
        auto& e = add(effect("Mage Armor", "Spell", kEightHours, false));
        e.ac = 3;
        e.until = "long";
        e.notes = "Base AC 13 + Dexterity modifier while wearing no armor (+3 over unarmored).";
    }
    add(effect("Mirror Image", "Spell", kMinute, false)).notes =
        "Three illusory duplicates may take hits meant for you.";
    add(effect("Protection from Evil and Good", "Spell", kTenMinutes, true)).notes =
        "Aberrations, celestials, elementals, fey, fiends and undead have disadvantage to attack you; you can't be "
        "charmed, frightened or possessed by them.";
    {
        auto& e = add(effect("Resistance", "Spell", kMinute, true));
        e.save = "+1d4";
        e.notes = "One saving throw (then it ends).";
    }
    {
        auto& e = add(effect("Shield", "Spell", 1, false));
        e.ac = 5;
        e.notes = "Until the start of your next turn; no damage from Magic Missile.";
    }
    {
        auto& e = add(effect("Shield of Faith", "Spell", kTenMinutes, true));
        e.ac = 2;
    }
    {
        auto& e = add(effect("Slow", "Spell", kMinute, true));
        e.ac = -2;
        e.speedPercent = 50;
        e.notes = "-2 to Dexterity saves; no reactions; one action or bonus action per turn; one attack.";
    }
    {
        auto& e = add(effect("Stoneskin", "Spell", kHour, true));
        e.resist = rules2024 ? "bludgeoning, piercing, slashing" : "nonmagical bludgeoning, piercing, slashing";
    }
    {
        auto& e = add(effect("Warding Bond", "Spell", kHour, false));
        e.ac = 1;
        e.save = "+1";
        e.resist = "all damage";
        e.notes = "The caster takes the same damage you take.";
    }

    // Class features and actions
    {
        const int level = classLevel(c, "Barbarian");
        auto& e = add(effect("Rage", "Feature", rules2024 ? kTenMinutes : kMinute, false));
        e.damage = level >= 16 ? "+4" : level >= 9 ? "+3" : "+2";
        e.advantage = "str checks, str saves";
        e.resist = "bludgeoning, piercing, slashing";
        e.notes = "Strength melee attacks only for the damage bonus; no spellcasting or concentration.";
    }
    {
        auto& e = add(effect("Reckless Attack", "Feature", 1, false));
        e.advantage = "attacks";
        e.notes = "Strength attacks this turn; attack rolls against you have advantage until your next turn.";
    }
    {
        auto& e = add(effect("Bladesong", "Feature", kMinute, false));
        e.ac = std::max(1, c.modifier(Int));
        e.speed = 10;
        e.notes =
            "Advantage on Acrobatics checks; + Intelligence modifier to Constitution saves to keep concentration.";
    }
    {
        auto& e = add(effect("Dodge", "Action", 1, false));
        e.advantage = "dex saves";
        e.notes = "Attack rolls against you have disadvantage until your next turn.";
    }
    add(effect("Bardic Inspiration", "Feature", kTenMinutes, false)).notes =
        "Add the Bardic Inspiration die to one attack, save or check.";
    return t;
}

std::vector<CharacterEffect> builtInEffects(const Character& c, const std::string& name) {
    std::string key = toLower(trim(name));
    if (key == "rages") key = "rage";
    std::vector<CharacterEffect> out;
    for (auto& e : effectTable(c)) {
        const std::string n = toLower(e.name);
        if (n == key || (key == "enlarge/reduce" && (n == "enlarge" || n == "reduce"))) out.push_back(std::move(e));
    }
    return out;
}

std::optional<CharacterEffect> itemEffect(const std::string& name, const std::string& raw, bool* needsAttunement) {
    using nlohmann::json;
    const json j = raw.empty() ? json::object() : json::parse(raw, nullptr, false);
    if (!j.is_object()) return std::nullopt;
    CharacterEffect e;
    e.name = name;
    e.source = "Item";
    const auto bonus = [&j](const char* k) {
        if (!j.contains(k)) return std::string();
        const std::string v = j[k].is_string() ? j[k].get<std::string>() : j[k].is_number() ? j[k].dump() : "";
        return v.empty() || v[0] == '+' || v[0] == '-' ? v : "+" + v;
    };
    e.ac = std::atoi(bonus("bonusAc").c_str());
    e.save = bonus("bonusSavingThrow");
    e.check = bonus("bonusAbilityCheck");
    if (j.contains("ability") && j["ability"].is_object()) {
        const json& a = j["ability"];
        for (std::size_t i = 0; i < kAbilityKeys.size(); ++i) {
            if (a.contains("static") && a["static"].is_object() && a["static"].contains(kAbilityKeys[i]) &&
                a["static"][kAbilityKeys[i]].is_number_integer())
                e.abilitySet[i] = std::clamp(a["static"][kAbilityKeys[i]].get<int>(), 0, 30);
            if (a.contains(kAbilityKeys[i]) && a[kAbilityKeys[i]].is_number_integer())
                e.abilityBonus[i] = std::clamp(a[kAbilityKeys[i]].get<int>(), -10, 10);
        }
    }
    if (j.contains("resist") && j["resist"].is_array())
        for (const auto& r : j["resist"])
            if (r.is_string()) e.resist += (e.resist.empty() ? "" : ", ") + r.get<std::string>();
    // Magic armor and shields by name ("+1 Chain Mail", "Shield, +2") when the data has no bonus.
    if (e.ac == 0) {
        const std::string type = j.value("type", std::string());
        const std::string lower = toLower(name);
        static const char* kArmor[] = {"armor", "shield", "plate", "mail", "leather", "breastplate", "hide", "padded"};
        const bool armor = type.rfind("LA", 0) == 0 || type.rfind("MA", 0) == 0 || type.rfind("HA", 0) == 0 ||
                           type.rfind("S|", 0) == 0 || type == "S" ||
                           std::any_of(std::begin(kArmor), std::end(kArmor),
                                       [&lower](const char* w) { return lower.find(w) != std::string::npos; });
        if (const auto plus = name.find('+'); armor && plus != std::string::npos && plus + 1 < name.size() &&
                                              std::isdigit(static_cast<unsigned char>(name[plus + 1])))
            e.ac = name[plus + 1] - '0';
    }
    if (needsAttunement)
        *needsAttunement = j.contains("reqAttune") && (j["reqAttune"].is_string() || j["reqAttune"] == true);
    const bool any = e.ac != 0 || !e.save.empty() || !e.check.empty() || !e.resist.empty() ||
                     e.abilitySet != std::array<int, 6>{} || e.abilityBonus != std::array<int, 6>{};
    if (!any) return std::nullopt;
    return e;
}

CharacterItem characterItemFromReference(const RefEntry& entry, int quantity) {
    CharacterItem item;
    item.name = entry.name;
    item.quantity = std::clamp(quantity, 1, 99999);
    const auto fact = [&entry](const char* key) -> std::string {
        for (const auto& [k, v] : entry.facts)
            if (k == key) return monsterPlainText(v);
        return "";
    };
    if (const std::string w = fact("Weight"); !w.empty()) item.weight = std::max(0.0, std::atof(w.c_str()));
    item.cost = fact("Value");
    const auto filter = [&entry](const char* key) {
        const auto it = entry.filters.find(key);
        return it == entry.filters.end() ? std::string() : it->second;
    };
    item.type = filter("type");
    if (const std::string rarity = filter("rarity"); !rarity.empty() && rarity != "none" && rarity != "unknown") {
        item.rarity = rarity; // "very rare" -> "Very Rare", as D&D Beyond writes it
        for (std::size_t i = 0; i < item.rarity.size(); ++i)
            if (i == 0 || item.rarity[i - 1] == ' ')
                item.rarity[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(item.rarity[i])));
    }
    // "Wondrous item, rare (requires attunement by a wizard)" -> "by a wizard".
    const std::string needs = "requires attunement";
    if (const auto at = entry.subtitle.find(needs); at != std::string::npos) {
        item.needsAttunement = true;
        item.attunementNote = trim(entry.subtitle.substr(at + needs.size()));
        if (!item.attunementNote.empty() && item.attunementNote.back() == ')') item.attunementNote.pop_back();
    }
    const nlohmann::json raw = nlohmann::json::parse(entry.raw.empty() ? "{}" : entry.raw, nullptr, false);
    if (raw.is_object() && raw.contains("property") && raw["property"].is_array()) {
        static const std::map<std::string, std::string> names = {
            {"F", "Finesse"},   {"L", "Light"},   {"H", "Heavy"},    {"2H", "Two-Handed"},
            {"V", "Versatile"}, {"T", "Thrown"},  {"R", "Reach"},    {"A", "Ammunition"},
            {"LD", "Loading"},  {"S", "Special"}, {"RLD", "Reload"}, {"BF", "Burst Fire"}};
        for (const auto& p : raw["property"]) {
            std::string code = p.is_string() ? p.get<std::string>() : p.is_object() ? p.value("uid", "") : "";
            code = code.substr(0, code.find('|'));
            if (code.empty()) continue;
            const auto it = names.find(code);
            if (!item.properties.empty()) item.properties += ", ";
            item.properties += it == names.end() ? code : it->second;
        }
    }
    item.description = nodesMarkdown(entry.body);
    bool attune = false;
    item.effect = itemEffect(entry.name, entry.raw, &attune);
    item.needsAttunement = item.needsAttunement || attune;
    return item;
}

} // namespace dnd
