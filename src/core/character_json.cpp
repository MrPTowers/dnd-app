// Characters as JSON: the character file, and the effects, Wild Shape forms and companions in it.

#include "core/character.h"

#include "core/campaign.h"
#include "core/note.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <regex>

namespace dnd {

namespace {
// The per-ability Other modifier and Override (#379): arrays of six, clamped.
template <class Json>
void readAbilityExtras(const Json& j, Character& c) {
    const auto read6 = [&](const char* key, std::array<int, 6>& out, int lo, int hi) {
        if (!j.contains(key) || !j[key].is_array() || j[key].size() != 6) return;
        for (std::size_t i = 0; i < 6; ++i)
            if (j[key][i].is_number()) out[i] = std::clamp(j[key][i].template get<int>(), lo, hi);
    };
    read6("abilityOther", c.abilityOther, -20, 20);
    read6("abilityOverride", c.abilityOverride, 0, 30);
}
} // namespace

static std::vector<Companion> companionsFromJson(const nlohmann::json& list);
using nlohmann::json;

json effectsJson(const std::vector<CharacterEffect>& effects) {
    json out = json::array();
    for (const auto& e : effects) {
        json j{{"name", e.name}, {"source", e.source}};
        const auto num = [&j](const char* k, int v, int def = 0) {
            if (v != def) j[k] = v;
        };
        const auto text = [&j](const char* k, const std::string& v) {
            if (!v.empty()) j[k] = v;
        };
        num("ac", e.ac);
        num("speed", e.speed);
        num("speedPercent", e.speedPercent, 100);
        text("attack", e.attack);
        text("damage", e.damage);
        text("save", e.save);
        text("check", e.check);
        text("advantage", e.advantage);
        text("disadvantage", e.disadvantage);
        text("resist", e.resist);
        text("notes", e.notes);
        num("rounds", e.rounds);
        text("until", e.until);
        if (e.concentration) j["concentration"] = true;
        if (e.abilitySet != std::array<int, 6>{}) j["abilitySet"] = e.abilitySet;
        if (e.abilityBonus != std::array<int, 6>{}) j["abilityBonus"] = e.abilityBonus;
        out.push_back(j);
    }
    return out;
}

json wildShapeJson(const WildShape& w) {
    json attacks = json::array();
    for (const auto& a : w.attacks)
        attacks.push_back(
            {{"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}});
    return {{"name", w.name},   {"monster", w.monster},   {"armorClass", w.armorClass},
            {"speed", w.speed}, {"physical", w.physical}, {"attacks", attacks},
            {"ownHp", w.ownHp}, {"maxHp", w.maxHp},       {"hp", w.hp}};
}

std::optional<WildShape> wildShapeFromJson(const json& j) {
    if (!j.is_object() || !j.contains("name") || !j["name"].is_string()) return std::nullopt;
    // The same checks as a companion (name, AC, HP, speed, attacks), then the physical scores.
    json asCompanion = j;
    asCompanion["abilities"] = json::array({10, 10, 10, 10, 10, 10});
    const auto list = companionsFromJson(json::array({asCompanion}));
    if (list.empty()) return std::nullopt;
    WildShape w;
    w.name = list[0].name;
    w.monster = list[0].monster;
    w.armorClass = list[0].armorClass;
    w.speed = list[0].speed;
    w.attacks = list[0].attacks;
    w.maxHp = list[0].maxHp;
    w.hp = list[0].hp;
    w.ownHp = j.value("ownHp", false);
    if (j.contains("physical") && j["physical"].is_array() && j["physical"].size() == 3)
        for (std::size_t i = 0; i < 3; ++i)
            if (j["physical"][i].is_number_integer()) w.physical[i] = std::clamp(j["physical"][i].get<int>(), 1, 30);
    return w;
}

json companionsJson(const std::vector<Companion>& companions) {
    json out = json::array();
    for (const auto& m : companions) {
        json attacks = json::array();
        for (const auto& a : m.attacks)
            attacks.push_back(
                {{"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}});
        out.push_back({{"name", m.name},
                       {"kind", m.kind},
                       {"monster", m.monster},
                       {"scaling", m.scaling},
                       {"armorClass", m.armorClass},
                       {"maxHp", m.maxHp},
                       {"hp", m.hp},
                       {"tempHp", m.tempHp},
                       {"speed", m.speed},
                       {"abilities", m.abilities},
                       {"attacks", attacks},
                       {"conditions", m.conditions},
                       {"notes", m.notes}});
    }
    return out;
}

std::vector<Companion> companionsFromJson(const json& list) {
    std::vector<Companion> out;
    if (!list.is_array()) return out;
    for (const auto& j : list) {
        if (!j.is_object() || out.size() >= 20) continue;
        const auto text = [&j](const char* k, std::size_t max) {
            return j.contains(k) && j[k].is_string() ? j[k].get<std::string>().substr(0, max) : std::string();
        };
        const auto num = [&j](const char* k, int def, int lo, int hi) {
            return j.contains(k) && j[k].is_number_integer() ? std::clamp(j[k].get<int>(), lo, hi) : def;
        };
        Companion m;
        m.name = text("name", 80);
        if (m.name.empty()) continue;
        m.kind = text("kind", 20);
        m.monster = text("monster", 120);
        m.scaling = text("scaling", 80);
        m.armorClass = num("armorClass", 10, 0, 50);
        m.maxHp = num("maxHp", 1, 1, 9999);
        m.hp = num("hp", m.maxHp, 0, m.maxHp);
        m.tempHp = num("tempHp", 0, 0, 999);
        m.speed = text("speed", 80);
        if (j.contains("abilities") && j["abilities"].is_array() && j["abilities"].size() == 6)
            for (std::size_t i = 0; i < 6; ++i)
                if (j["abilities"][i].is_number_integer())
                    m.abilities[i] = std::clamp(j["abilities"][i].get<int>(), 1, 30);
        if (j.contains("attacks") && j["attacks"].is_array())
            for (const auto& a : j["attacks"]) {
                if (!a.is_object() || m.attacks.size() >= 20) continue;
                const auto field = [&a](const char* k, std::size_t max) {
                    return a.contains(k) && a[k].is_string() ? a[k].get<std::string>().substr(0, max) : std::string();
                };
                m.attacks.push_back({field("name", 80), field("toHit", 30), field("damage", 80), field("range", 40),
                                     field("notes", 500), ""});
            }
        if (j.contains("conditions") && j["conditions"].is_array())
            for (const auto& x : j["conditions"])
                if (x.is_string() && m.conditions.size() < 20)
                    m.conditions.push_back(x.get<std::string>().substr(0, 40));
        m.notes = text("notes", 20000);
        out.push_back(std::move(m));
    }
    return out;
}

std::vector<CharacterEffect> effectsFromJson(const json& list) {
    std::vector<CharacterEffect> out;
    if (!list.is_array()) return out;
    for (const auto& j : list) {
        if (!j.is_object() || out.size() >= 50) continue;
        CharacterEffect e;
        const auto text = [&j](const char* k, std::size_t max) {
            return j.contains(k) && j[k].is_string() ? j[k].get<std::string>().substr(0, max) : std::string();
        };
        const auto num = [&j](const char* k, int def, int lo, int hi) {
            return j.contains(k) && j[k].is_number_integer() ? std::clamp(j[k].get<int>(), lo, hi) : def;
        };
        e.name = text("name", 80);
        e.source = text("source", 40);
        e.ac = num("ac", 0, -20, 20);
        e.speed = num("speed", 0, -200, 200);
        e.speedPercent = num("speedPercent", 100, 0, 400);
        e.attack = text("attack", 30);
        e.damage = text("damage", 30);
        e.save = text("save", 30);
        e.check = text("check", 30);
        e.advantage = text("advantage", 120);
        e.disadvantage = text("disadvantage", 120);
        e.resist = text("resist", 200);
        e.notes = text("notes", 1000);
        e.rounds = num("rounds", 0, 0, 14400);
        e.until = text("until", 8);
        if (e.until != "short" && e.until != "long") e.until.clear();
        e.concentration = j.value("concentration", false);
        const auto scores = [&j](const char* k, std::array<int, 6>& out, int lo, int hi) {
            if (!j.contains(k) || !j[k].is_array() || j[k].size() != 6) return;
            for (std::size_t i = 0; i < 6; ++i)
                if (j[k][i].is_number_integer()) out[i] = std::clamp(j[k][i].get<int>(), lo, hi);
        };
        scores("abilitySet", e.abilitySet, 0, 30);
        scores("abilityBonus", e.abilityBonus, -10, 10);
        if (!e.name.empty()) out.push_back(e);
    }
    return out;
}

// ---- JSON ------------------------------------------------------------------------------------

namespace {

template <typename T>
void read(const json& j, const char* key, T& out) {
    if (j.contains(key) && !j[key].is_null()) {
        try {
            out = j[key].get<T>();
        } catch (const json::exception&) {
            out = T(out); // wrong type: keep the default
        }
    }
}

} // namespace

std::string characterToJson(const Character& c) {
    nlohmann::ordered_json j;
    j["format"] = "dnd-toolbox-character";
    j["version"] = Character::kFormatVersion;
    j["name"] = c.name;
    j["player"] = c.player;
    j["species"] = c.species;
    j["background"] = c.background;
    j["alignment"] = c.alignment;
    j["edition"] = c.edition;
    nlohmann::ordered_json classes = nlohmann::ordered_json::array();
    for (const auto& k : c.classes)
        classes.push_back({{"name", k.name},
                           {"subclass", k.subclass},
                           {"level", k.level},
                           {"hitDie", k.hitDie},
                           {"hitDiceUsed", k.hitDiceUsed}});
    j["classes"] = classes;
    j["experience"] = c.experience;
    j["pcNote"] = c.pcNote;
    j["ddbId"] = c.ddbId;
    j["portrait"] = c.portrait;
    if (!c.playerToken.empty()) j["playerToken"] = c.playerToken;
    if (!c.buildState.empty()) {
        j["buildState"] = c.buildState;
        if (!c.buildNote.empty()) j["buildNote"] = c.buildNote;
        j["buildRules"] = nlohmann::ordered_json::parse(c.buildRules.empty() ? "{}" : c.buildRules, nullptr, false);
        if (!c.buildDraft.empty()) j["buildDraft"] = nlohmann::ordered_json::parse(c.buildDraft, nullptr, false);
    }

    nlohmann::ordered_json abilities, saves = nlohmann::ordered_json::array();
    for (std::size_t i = 0; i < 6; ++i) {
        abilities[kAbilityKeys[i]] = c.abilities[i];
        if (c.saveProficient[i]) saves.push_back(kAbilityKeys[i]);
    }
    j["abilities"] = abilities;
    if (c.abilityOther != std::array<int, 6>{}) j["abilityOther"] = c.abilityOther;
    if (c.abilityOverride != std::array<int, 6>{}) j["abilityOverride"] = c.abilityOverride;
    j["saveProficiencies"] = saves;
    nlohmann::ordered_json skills = nlohmann::ordered_json::object();
    for (const auto& [name, level] : c.skills) skills[name] = level;
    j["skills"] = skills;
    j["jackOfAllTrades"] = c.jackOfAllTrades;
    if (!c.halfSkills.empty()) {
        nlohmann::ordered_json half = nlohmann::ordered_json::object();
        for (const auto& [name, kind] : c.halfSkills) half[name] = kind;
        j["halfSkills"] = half;
    }
    j["armorProficiencies"] = c.armorProficiencies;
    j["weaponProficiencies"] = c.weaponProficiencies;
    j["toolProficiencies"] = c.toolProficiencies;
    j["languages"] = c.languages;
    j["senses"] = c.senses;
    if (!c.resistances.empty()) j["resistances"] = c.resistances;
    if (!c.immunities.empty()) j["immunities"] = c.immunities;
    if (!c.vulnerabilities.empty()) j["vulnerabilities"] = c.vulnerabilities;
    if (!c.saveNotes.empty()) j["saveNotes"] = c.saveNotes;
    if (!c.origin.empty()) j["origin"] = nlohmann::ordered_json::parse(c.origin, nullptr, false);

    j["armorClass"] = c.armorClass;
    j["maxHp"] = c.maxHp;
    if (c.maxHpChange != 0) j["maxHpChange"] = c.maxHpChange;
    if (!c.concentration.empty()) j["concentration"] = c.concentration;
    if (c.concentrationSaveDc > 0) j["concentrationSaveDc"] = c.concentrationSaveDc;
    if (c.exhaustion > 0) j["exhaustion"] = c.exhaustion;
    if (c.trackAmmo) j["trackAmmo"] = true;
    if (!c.diceColor.empty()) j["diceColor"] = c.diceColor;
    if (!c.lookTheme.empty() || !c.lookAccent.empty() || !c.lookBackground.empty() || !c.lookFrame.empty() ||
        !c.lookImage.empty())
        j["look"] = {{"theme", c.lookTheme},
                     {"accent", c.lookAccent},
                     {"background", c.lookBackground},
                     {"frame", c.lookFrame},
                     {"image", c.lookImage}};
    j["speed"] = c.speed;
    j["initiative"] =
        c.initiativeOverride ? nlohmann::ordered_json(*c.initiativeOverride) : nlohmann::ordered_json(nullptr);
    j["passivePerception"] = c.passivePerceptionOverride ? nlohmann::ordered_json(*c.passivePerceptionOverride)
                                                         : nlohmann::ordered_json(nullptr);

    j["hp"] = c.hp;
    j["tempHp"] = c.tempHp;
    j["deathSaves"] = {{"successes", c.deathSaveSuccesses}, {"failures", c.deathSaveFailures}};
    j["conditions"] = c.conditions;
    j["inspiration"] = c.inspiration;
    j["spellSlots"] = c.slotsMax;
    j["spellSlotsUsed"] = c.slotsUsed;
    j["pactMagic"] = {{"slots", c.pactSlots}, {"level", c.pactLevel}, {"used", c.pactUsed}};
    nlohmann::ordered_json resources = nlohmann::ordered_json::array();
    for (const auto& r : c.resources)
        resources.push_back({{"name", r.name}, {"max", r.max}, {"used", r.used}, {"shortRest", r.shortRest}});
    j["resources"] = resources;
    if (!c.effects.empty()) j["effects"] = effectsJson(c.effects);
    if (!c.companions.empty()) j["companions"] = companionsJson(c.companions);
    if (c.wildShape) j["wildShape"] = wildShapeJson(*c.wildShape);

    nlohmann::ordered_json attacks = nlohmann::ordered_json::array();
    for (const auto& a : c.attacks) {
        nlohmann::ordered_json aj{
            {"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}};
        if (!a.versatile.empty()) aj["versatile"] = a.versatile;
        attacks.push_back(aj);
    }
    j["attacks"] = attacks;
    if (!c.actions.empty()) {
        nlohmann::ordered_json actions = nlohmann::ordered_json::array();
        for (const auto& a : c.actions)
            actions.push_back({{"name", a.name}, {"source", a.source}, {"text", a.text}, {"activation", a.activation}});
        j["actions"] = actions;
    }
    nlohmann::ordered_json rolls = nlohmann::ordered_json::array();
    for (const auto& r : c.customRolls) rolls.push_back({{"name", r.name}, {"formula", r.formula}});
    j["customRolls"] = rolls;
    if (!c.playerChanges.empty()) {
        nlohmann::ordered_json changes = nlohmann::ordered_json::array();
        for (const auto& ch : c.playerChanges)
            changes.push_back({{"time", ch.time}, {"summary", ch.summary}, {"before", ch.before}});
        j["playerChanges"] = changes;
    }
    nlohmann::ordered_json spells = nlohmann::ordered_json::array();
    for (const auto& s : c.spells) {
        nlohmann::ordered_json sj{{"name", s.name},         {"level", s.level},
                                  {"prepared", s.prepared}, {"alwaysPrepared", s.alwaysPrepared},
                                  {"source", s.source},     {"notes", s.notes}};
        if (s.edition == 2014 || s.edition == 2024) sj["edition"] = s.edition;
        if (s.uses > 0) {
            sj["uses"] = s.uses;
            sj["used"] = s.used;
            sj["shortRest"] = s.shortRest;
        }
        if (!s.resource.empty()) sj["resource"] = s.resource;
        if (!s.text.empty()) sj["text"] = s.text;
        if (!s.ability.empty()) sj["ability"] = s.ability;
        spells.push_back(sj);
    }
    j["spells"] = spells;
    j["spellcastingAbility"] = c.spellcastingAbility;
    j["spellList"] = c.spellList;
    nlohmann::ordered_json items = nlohmann::ordered_json::array();
    for (const auto& i : c.items) {
        items.push_back({{"name", i.name},
                         {"quantity", i.quantity},
                         {"weight", i.weight},
                         {"equipped", i.equipped},
                         {"attuned", i.attuned},
                         {"notes", i.notes},
                         {"spent", i.spent}});
        if (i.needsAttunement) items.back()["needsAttunement"] = true;
        const auto put = [&items](const char* key, const std::string& v) {
            if (!v.empty()) items.back()[key] = v;
        };
        put("type", i.type);
        put("rarity", i.rarity);
        put("properties", i.properties);
        put("cost", i.cost);
        put("attunementNote", i.attunementNote);
        put("description", i.description);
        put("container", i.container);
        if (i.capacity > 0) items.back()["capacity"] = i.capacity;
        if (i.weightless) items.back()["weightless"] = true;
        put("tags", i.tags);
        if (i.homebrew) items.back()["homebrew"] = true;
        if (i.charges > 0) {
            items.back()["charges"] = i.charges;
            items.back()["chargesUsed"] = i.chargesUsed;
            put("chargesReset", i.chargesReset);
            put("chargesNote", i.chargesNote);
        }
        if (i.effect) items.back()["effect"] = effectsJson({*i.effect})[0];
    }
    j["items"] = items;
    if (!c.infusions.empty()) {
        nlohmann::ordered_json inf = nlohmann::ordered_json::array();
        for (const auto& x : c.infusions) inf.push_back({{"name", x.name}, {"item", x.item}});
        j["infusions"] = inf;
    }
    if (!c.masteries.empty()) j["masteries"] = c.masteries;
    if (!c.descriptions.empty()) {
        nlohmann::ordered_json d = nlohmann::ordered_json::array();
        for (const auto& [title, text] : c.descriptions) d.push_back({{"title", title}, {"text", text}});
        j["descriptions"] = d;
    }
    if (!c.details.empty()) {
        nlohmann::ordered_json d = nlohmann::ordered_json::object();
        for (const auto& [key, member] : CharacterDetails::fields())
            if (!(c.details.*member).empty()) d[key] = c.details.*member;
        j["details"] = d;
    }
    if (!(c.settings == CharacterSettings{}))
        j["settings"] = {{"hpType", c.settings.hpType},
                         {"coinWeight", c.settings.coinWeight},
                         {"encumbrance", c.settings.encumbrance},
                         {"multiclassRules", c.settings.multiclassRules},
                         {"abilityCap", c.settings.abilityCap}};
    if (!c.settings.scoreMethods.empty()) j["settings"]["scoreMethods"] = c.settings.scoreMethods;
    j["coins"] = {{"cp", c.coins[0]}, {"sp", c.coins[1]}, {"ep", c.coins[2]}, {"gp", c.coins[3]}, {"pp", c.coins[4]}};
    nlohmann::ordered_json features = nlohmann::ordered_json::array();
    for (const auto& f : c.features) features.push_back({{"name", f.name}, {"source", f.source}, {"text", f.text}});
    j["features"] = features;
    j["notes"] = c.notes;
    if (!c.dmNotes.empty()) j["dmNotes"] = c.dmNotes;
    if (!c.journal.empty()) {
        nlohmann::ordered_json journal = nlohmann::ordered_json::array();
        for (const auto& e : c.journal) journal.push_back({{"date", e.date}, {"title", e.title}, {"text", e.text}});
        j["journal"] = journal;
    }
    return j.dump(2) + "\n";
}

std::optional<Character> characterFromJson(const std::string& text) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || j.value("format", std::string()) != "dnd-toolbox-character") return std::nullopt;
    Character c;
    read(j, "name", c.name);
    read(j, "player", c.player);
    read(j, "species", c.species);
    read(j, "background", c.background);
    read(j, "alignment", c.alignment);
    read(j, "edition", c.edition);
    if (j.contains("classes") && j["classes"].is_array())
        for (const auto& k : j["classes"]) {
            if (!k.is_object()) continue;
            CharacterClass cc;
            read(k, "name", cc.name);
            read(k, "subclass", cc.subclass);
            read(k, "level", cc.level);
            read(k, "hitDie", cc.hitDie);
            read(k, "hitDiceUsed", cc.hitDiceUsed);
            cc.level = std::clamp(cc.level, 1, 20);
            cc.hitDiceUsed = std::clamp(cc.hitDiceUsed, 0, cc.level);
            c.classes.push_back(cc);
        }
    read(j, "experience", c.experience);
    read(j, "pcNote", c.pcNote);
    read(j, "ddbId", c.ddbId);
    read(j, "portrait", c.portrait);
    read(j, "playerToken", c.playerToken);
    read(j, "buildState", c.buildState);
    read(j, "buildNote", c.buildNote);
    if (j.contains("buildRules") && j["buildRules"].is_object()) c.buildRules = j["buildRules"].dump();
    if (j.contains("buildDraft") && j["buildDraft"].is_object()) c.buildDraft = j["buildDraft"].dump();

    if (j.contains("abilities") && j["abilities"].is_object())
        for (std::size_t i = 0; i < 6; ++i) read(j["abilities"], kAbilityKeys[i], c.abilities[i]);
    readAbilityExtras(j, c);
    std::vector<std::string> saves;
    read(j, "saveProficiencies", saves);
    for (std::size_t i = 0; i < 6; ++i)
        c.saveProficient[i] = std::find(saves.begin(), saves.end(), kAbilityKeys[i]) != saves.end();
    if (j.contains("skills") && j["skills"].is_object())
        for (const auto& [name, level] : j["skills"].items())
            if (level.is_number_integer() && level.get<int>() > 0)
                c.skills.emplace_back(name, std::min(2, level.get<int>()));
    read(j, "jackOfAllTrades", c.jackOfAllTrades);
    if (j.contains("halfSkills") && j["halfSkills"].is_object())
        for (const auto& [name, kind] : j["halfSkills"].items())
            if (kind.is_number_integer() && kind.get<int>() > 0)
                c.halfSkills.emplace_back(name, std::min(2, kind.get<int>()));
    read(j, "armorProficiencies", c.armorProficiencies);
    read(j, "weaponProficiencies", c.weaponProficiencies);
    read(j, "toolProficiencies", c.toolProficiencies);
    read(j, "languages", c.languages);
    read(j, "senses", c.senses);
    read(j, "resistances", c.resistances);
    read(j, "immunities", c.immunities);
    read(j, "vulnerabilities", c.vulnerabilities);
    read(j, "saveNotes", c.saveNotes);
    if (j.contains("origin") && j["origin"].is_object()) c.origin = j["origin"].dump();

    read(j, "armorClass", c.armorClass);
    read(j, "maxHp", c.maxHp);
    c.maxHp = std::max(1, c.maxHp);
    read(j, "speed", c.speed);
    if (j.contains("initiative") && j["initiative"].is_number_integer())
        c.initiativeOverride = j["initiative"].get<int>();
    if (j.contains("passivePerception") && j["passivePerception"].is_number_integer())
        c.passivePerceptionOverride = j["passivePerception"].get<int>();

    read(j, "maxHpChange", c.maxHpChange);
    read(j, "concentration", c.concentration);
    read(j, "concentrationSaveDc", c.concentrationSaveDc);
    read(j, "exhaustion", c.exhaustion);
    read(j, "trackAmmo", c.trackAmmo);
    read(j, "diceColor", c.diceColor);
    if (const auto look = j.find("look"); look != j.end() && look->is_object()) {
        read(*look, "theme", c.lookTheme);
        read(*look, "accent", c.lookAccent);
        read(*look, "background", c.lookBackground);
        read(*look, "frame", c.lookFrame);
        read(*look, "image", c.lookImage);
    }
    c.exhaustion = std::clamp(c.exhaustion, 0, 6);
    c.maxHpChange = std::clamp(c.maxHpChange, -9999, 9999);
    c.hp = c.currentMaxHp();
    read(j, "hp", c.hp);
    read(j, "tempHp", c.tempHp);
    if (j.contains("deathSaves") && j["deathSaves"].is_object()) {
        read(j["deathSaves"], "successes", c.deathSaveSuccesses);
        read(j["deathSaves"], "failures", c.deathSaveFailures);
    }
    read(j, "conditions", c.conditions);
    read(j, "inspiration", c.inspiration);
    read(j, "spellSlots", c.slotsMax);
    read(j, "spellSlotsUsed", c.slotsUsed);
    for (std::size_t i = 0; i < 9; ++i) c.slotsUsed[i] = std::clamp(c.slotsUsed[i], 0, c.slotsMax[i]);
    if (j.contains("pactMagic") && j["pactMagic"].is_object()) {
        read(j["pactMagic"], "slots", c.pactSlots);
        read(j["pactMagic"], "level", c.pactLevel);
        read(j["pactMagic"], "used", c.pactUsed);
    }
    if (j.contains("effects")) c.effects = effectsFromJson(j["effects"]);
    if (j.contains("companions")) c.companions = companionsFromJson(j["companions"]);
    if (j.contains("wildShape")) c.wildShape = wildShapeFromJson(j["wildShape"]);
    if (j.contains("resources") && j["resources"].is_array())
        for (const auto& r : j["resources"]) {
            if (!r.is_object()) continue;
            CharacterResource cr;
            read(r, "name", cr.name);
            read(r, "max", cr.max);
            read(r, "used", cr.used);
            read(r, "shortRest", cr.shortRest);
            c.resources.push_back(cr);
        }

    if (j.contains("attacks") && j["attacks"].is_array())
        for (const auto& a : j["attacks"]) {
            if (!a.is_object()) continue;
            CharacterAttack ca;
            read(a, "name", ca.name);
            read(a, "toHit", ca.toHit);
            read(a, "damage", ca.damage);
            read(a, "range", ca.range);
            read(a, "notes", ca.notes);
            read(a, "versatile", ca.versatile);
            c.attacks.push_back(ca);
        }
    if (j.contains("actions") && j["actions"].is_array())
        for (const auto& a : j["actions"]) {
            if (!a.is_object()) continue;
            CharacterAction ca;
            read(a, "name", ca.name);
            read(a, "source", ca.source);
            read(a, "text", ca.text);
            read(a, "activation", ca.activation);
            if (ca.activation < 0 || ca.activation > 3) ca.activation = 0;
            if (!ca.name.empty()) c.actions.push_back(ca);
        }
    if (j.contains("customRolls") && j["customRolls"].is_array())
        for (const auto& r : j["customRolls"]) {
            if (!r.is_object()) continue;
            CharacterRoll cr;
            read(r, "name", cr.name);
            read(r, "formula", cr.formula);
            if (!cr.formula.empty()) c.customRolls.push_back(cr);
        }
    if (j.contains("playerChanges") && j["playerChanges"].is_array())
        for (const auto& ch : j["playerChanges"]) {
            if (!ch.is_object()) continue;
            CharacterChange change;
            read(ch, "time", change.time);
            read(ch, "summary", change.summary);
            read(ch, "before", change.before);
            if (!change.before.empty()) c.playerChanges.push_back(change);
        }
    if (j.contains("spells") && j["spells"].is_array())
        for (const auto& s : j["spells"]) {
            if (!s.is_object()) continue;
            CharacterSpell cs;
            read(s, "name", cs.name);
            read(s, "level", cs.level);
            read(s, "prepared", cs.prepared);
            read(s, "alwaysPrepared", cs.alwaysPrepared);
            read(s, "source", cs.source);
            read(s, "notes", cs.notes);
            read(s, "uses", cs.uses);
            read(s, "used", cs.used);
            read(s, "shortRest", cs.shortRest);
            read(s, "resource", cs.resource);
            read(s, "edition", cs.edition);
            read(s, "text", cs.text);
            read(s, "ability", cs.ability);
            if (std::find(kAbilityKeys.begin(), kAbilityKeys.end(), cs.ability) == kAbilityKeys.end())
                cs.ability.clear();
            if (cs.edition != 2014 && cs.edition != 2024) cs.edition = 0;
            cs.uses = std::clamp(cs.uses, 0, 99);
            cs.used = std::clamp(cs.used, 0, cs.uses);
            // The same spell twice from one source (older D&D Beyond imports): keep one.
            const bool twice = std::any_of(c.spells.begin(), c.spells.end(), [&cs](const CharacterSpell& o) {
                return o.name == cs.name && o.level == cs.level && o.source == cs.source && o.notes == cs.notes &&
                       o.edition == cs.edition;
            });
            if (!twice) c.spells.push_back(cs);
        }
    read(j, "spellcastingAbility", c.spellcastingAbility);
    read(j, "spellList", c.spellList);
    if (j.contains("items") && j["items"].is_array())
        for (const auto& i : j["items"]) {
            if (!i.is_object()) continue;
            CharacterItem ci;
            read(i, "name", ci.name);
            read(i, "quantity", ci.quantity);
            read(i, "weight", ci.weight);
            read(i, "equipped", ci.equipped);
            read(i, "attuned", ci.attuned);
            read(i, "notes", ci.notes);
            read(i, "spent", ci.spent);
            ci.spent = std::max(0, ci.spent);
            read(i, "needsAttunement", ci.needsAttunement);
            read(i, "type", ci.type);
            read(i, "rarity", ci.rarity);
            read(i, "properties", ci.properties);
            read(i, "cost", ci.cost);
            read(i, "attunementNote", ci.attunementNote);
            read(i, "description", ci.description);
            read(i, "container", ci.container);
            if (i.contains("capacity") && i["capacity"].is_number())
                ci.capacity = std::clamp(i["capacity"].get<double>(), 0.0, 100000.0);
            ci.weightless = i.value("weightless", false);
            read(i, "tags", ci.tags);
            ci.homebrew = i.value("homebrew", false);
            read(i, "charges", ci.charges);
            read(i, "chargesUsed", ci.chargesUsed);
            ci.chargesUsed = std::clamp(ci.chargesUsed, 0, std::max(0, ci.charges));
            read(i, "chargesReset", ci.chargesReset);
            read(i, "chargesNote", ci.chargesNote);
            if (i.contains("effect"))
                if (auto e = effectsFromJson(json::array({i["effect"]})); !e.empty()) ci.effect = e[0];
            c.items.push_back(ci);
        }
    read(j, "masteries", c.masteries);
    if (j.contains("descriptions") && j["descriptions"].is_array())
        for (const auto& d : j["descriptions"])
            if (d.is_object() && d.contains("title") && d["title"].is_string())
                c.descriptions.emplace_back(d["title"].get<std::string>(), d.value("text", std::string()));
    if (j.contains("details") && j["details"].is_object())
        for (const auto& [key, member] : CharacterDetails::fields()) read(j["details"], key, c.details.*member);
    if (j.contains("settings") && j["settings"].is_object()) {
        const auto& s = j["settings"];
        read(s, "hpType", c.settings.hpType);
        read(s, "encumbrance", c.settings.encumbrance);
        c.settings.coinWeight = s.value("coinWeight", false);
        c.settings.multiclassRules = s.value("multiclassRules", false);
        if (s.contains("abilityCap") && s["abilityCap"].is_number_integer())
            c.settings.abilityCap = std::clamp(s["abilityCap"].get<int>(), 10, 30);
        read(s, "scoreMethods", c.settings.scoreMethods);
    }
    if (j.contains("infusions") && j["infusions"].is_array())
        for (const auto& x : j["infusions"]) {
            if (!x.is_object()) continue;
            CharacterInfusion inf;
            read(x, "name", inf.name);
            read(x, "item", inf.item);
            if (!inf.name.empty()) c.infusions.push_back(inf);
        }
    if (j.contains("coins") && j["coins"].is_object()) {
        const char* keys[] = {"cp", "sp", "ep", "gp", "pp"};
        for (std::size_t i = 0; i < 5; ++i) read(j["coins"], keys[i], c.coins[i]);
    }
    if (j.contains("features") && j["features"].is_array())
        for (const auto& f : j["features"]) {
            if (!f.is_object()) continue;
            CharacterFeature cf;
            read(f, "name", cf.name);
            read(f, "source", cf.source);
            read(f, "text", cf.text);
            c.features.push_back(cf);
        }
    // Characters from the builder before 0.39.1 kept their mastery picks as a feature's text.
    if (c.masteries.empty())
        for (auto f = c.features.begin(); f != c.features.end(); ++f)
            if (f->name == "Weapon Mastery choices") {
                for (std::size_t start = 0; start <= f->text.size();) {
                    std::size_t end = f->text.find(',', start);
                    if (end == std::string::npos) end = f->text.size();
                    if (const std::string w = attackWeapon(f->text.substr(start, end - start)); !w.empty())
                        c.masteries.push_back(w);
                    start = end + 1;
                }
                c.features.erase(f);
                break;
            }
    read(j, "notes", c.notes);
    read(j, "dmNotes", c.dmNotes);
    if (j.contains("journal") && j["journal"].is_array())
        for (const auto& e : j["journal"]) {
            if (!e.is_object()) continue;
            JournalEntry entry;
            read(e, "date", entry.date);
            read(e, "title", entry.title);
            read(e, "text", entry.text);
            c.journal.push_back(std::move(entry));
        }
    return c;
}

} // namespace dnd
