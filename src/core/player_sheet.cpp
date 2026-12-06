#include "core/player_sheet.h"
#include "core/clock.h"

#include "core/campaign.h"
#include "core/character.h"
#include "core/dice_roller.h"
#include "core/effect_table.h"
#include "core/encounter.h"
#include "core/invite.h"
#include "core/storage.h"
#include "core/talespire.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <regex>
#include <set>
#include <sstream>

namespace dnd {

// Snapshots (CharacterSnapshot): the folder for a character's snapshots ("" before it has a file), saving
// one (the file name is the time and label; an empty time is now), listing them newest first with what changed since
// each, and reading one back. compareCharacters says what differs: "Wizard 4 -> 5; added the spell Fireball".
static std::string snapshotFolder(const Character& c);
static std::string compareCharacters(const Character& before, const Character& after);
// A player's change to their sheet: records what differs from `before` in c.playerChanges (with the
// old values, for Undo). False when nothing changed. `summary` gets "max HP 24 -> 31; ...".
static bool recordPlayerChange(Character& c, const Character& before, std::string* summary = nullptr);

// The page (HTML, CSS and JS) lives in assets/player_page/ and is embedded at build time
// (cmake/embed_player_page.cmake writes player_page_text.cpp).
extern const char* const kPlayerPageChunks[];

namespace {

using json = nlohmann::json;

// The page's service worker (https only): the page and its files come from the network when it can be
// reached, else from the copy kept last time, so a player's sheet opens offline. live.json isn't cached here;
// the page keeps its own last copy.
const char* kServiceWorker = R"sw(self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', e => {
  const u = new URL(e.request.url);
  if (e.request.method !== 'GET' || u.origin !== location.origin || /live\.json$|\/action$/.test(u.pathname)) return;
  e.respondWith(fetch(e.request).then(r => {
    if (r.ok) { const copy = r.clone(); caches.open('dnd-page').then(c => c.put(e.request, copy)); }
    return r;
  }).catch(() => caches.match(e.request)));
});
)sw";

template <typename T>
bool readNumber(const json& j, const char* key, T& out) {
    if (!j.contains(key) || !j[key].is_number()) return false;
    out = j[key].get<T>();
    return true;
}

std::string joinNames(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& n : names) out += (out.empty() ? "" : ", ") + n;
    return out;
}

std::string text(const json& j, const char* key, std::size_t maxLength) {
    if (!j.contains(key) || !j[key].is_string()) return "";
    std::string s = j[key].get<std::string>();
    if (s.size() > maxLength) s.resize(maxLength);
    return s;
}

PlayerActionResult unchanged() {
    PlayerActionResult r;
    r.valid = true;
    return r;
}

bool validIndex(const json& j, std::size_t size, std::size_t& out) {
    int i = -1;
    if (!readNumber(j, "index", i) || i < 0 || static_cast<std::size_t>(i) >= size) return false;
    out = static_cast<std::size_t>(i);
    return true;
}

} // namespace

const char* playerPageHtml() {
    static const std::string page = [] {
        std::string out;
        for (const char* const* chunk = kPlayerPageChunks; *chunk; ++chunk) out += *chunk;
        return out;
    }();
    return page.c_str();
}

const std::vector<std::string>& builderMethods() {
    static const std::vector<std::string> methods = {"pointbuy", "array", "roll", "manual"};
    return methods;
}

json builderRules(const Character& c) {
    json r = json::parse(c.buildRules.empty() ? "{}" : c.buildRules, nullptr, false);
    if (!r.is_object()) r = json::object();
    json out{{"level", std::clamp(r.value("level", 1), 1, 20)},
             {"methods", json::array()},
             {"books", r.value("books", std::string("all")) == "core" ? "core" : "all"},
             {"worldHomebrew", r.value("worldHomebrew", true)},
             {"otherHomebrew", r.value("otherHomebrew", true)}};
    for (const auto& m : r.value("methods", json(builderMethods())))
        if (m.is_string() &&
            std::find(builderMethods().begin(), builderMethods().end(), m.get<std::string>()) != builderMethods().end())
            out["methods"].push_back(m);
    if (out["methods"].empty()) out["methods"] = builderMethods();
    return out;
}

std::string builderRulesText(const Character& c) {
    const json r = builderRules(c);
    static const std::map<std::string, std::string> names = {
        {"pointbuy", "point buy"}, {"array", "standard array"}, {"roll", "rolled"}, {"manual", "manual scores"}};
    std::string methods;
    for (std::size_t i = 0; i < r["methods"].size(); ++i) {
        if (i) methods += i + 1 == r["methods"].size() ? " or " : ", ";
        methods += names.at(r["methods"][i].get<std::string>());
    }
    std::string sources = r["books"] == "core" ? "core books" : "all books";
    if (r["worldHomebrew"].get<bool>()) sources += ", world homebrew";
    if (r["otherHomebrew"].get<bool>()) sources += ", other homebrew";
    return "Level " + std::to_string(r["level"].get<int>()) + ", " + std::to_string(c.edition) + " rules, " + methods +
           ", " + sources;
}

std::string newPlayerToken() {
    static const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";
    std::random_device rd;
    std::uniform_int_distribution<int> pick(0, 30);
    std::string token;
    for (int i = 0; i < 16; ++i) token.push_back(alphabet[pick(rd)]);
    return token;
}

namespace {

// "**Casting Time:** 1 action" -> "1 action" from a spell's reference text, "" if missing.
std::string factFrom(const std::string& text, const std::string& name) {
    const std::string key = "**" + name + ":** ";
    const auto at = text.find(key);
    if (at == std::string::npos) return "";
    const auto start = at + key.size();
    std::string value = text.substr(start, text.find('\n', start) - start);
    while (!value.empty() && value.back() == ' ') value.pop_back();
    return value;
}

// What the page's spells table and Actions tab show for a spell, from its reference text.
void addSpellInfo(json& spell, const std::string& text) {
    spell["time"] = factFrom(text, "Casting Time");
    spell["range"] = factFrom(text, "Range");
    spell["duration"] = factFrom(text, "Duration");
    spell["concentration"] = spell["duration"].get<std::string>().find("Concentration") != std::string::npos;
    spell["components"] = factFrom(text, "Components");
    spell["activation"] = static_cast<int>(activationOf(spell["time"].get<std::string>()));
    const auto subtitle = text.find("\n*");
    if (subtitle != std::string::npos) { // "*1st-level evocation*" or "*Level 1 Evocation (Wizard)*"
        const auto end = text.find('*', subtitle + 2);
        spell["school"] = end == std::string::npos ? "" : text.substr(subtitle + 2, end - subtitle - 2);
    }
    std::string school = spell.value("school", "");
    spell["ritual"] = school.find("(ritual)") != std::string::npos;
    if (spell["ritual"].get<bool>()) spell["school"] = trim(school.substr(0, school.find("(ritual)")));
    static const std::pair<const char*, const char*> saves[] = {
        {"Strength saving throw", "STR"},     {"Dexterity saving throw", "DEX"}, {"Constitution saving throw", "CON"},
        {"Intelligence saving throw", "INT"}, {"Wisdom saving throw", "WIS"},    {"Charisma saving throw", "CHA"}};
    spell["save"] = "";
    for (const auto& [phrase, ability] : saves)
        if (text.find(phrase) != std::string::npos) {
            spell["save"] = ability;
            break;
        }
    spell["attack"] = text.find("spell attack") != std::string::npos;
    // The first dice in the description (after the facts block).
    const auto facts = text.rfind(":** ");
    const auto body = facts == std::string::npos ? 0 : text.find('\n', facts);
    static const std::regex dice(R"(\b(\d+d\d+(?:\s*\+\s*\d+)?)\b)");
    std::smatch m;
    const std::string rest = body == std::string::npos ? "" : text.substr(body);
    spell["dice"] = std::regex_search(rest, m, dice) ? std::regex_replace(m[1].str(), std::regex("\\s+"), "") : "";
    const SpellScaling scaling = spellScaling(text); // worked out in the page's Cast rolls
    spell["perSlot"] = scaling.perSlot;
    spell["cantripScale"] = scaling.cantrip;
}

} // namespace

std::string portraitsJson(const std::vector<Character>& party) {
    static const char* digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    json out = json::object();
    for (const auto& c : party) {
        const std::string path = portraitPath(c);
        if (path.empty()) continue;
        const auto data = readFile(path);
        if (!data || data->empty() || data->size() > 1024 * 1024) continue;
        const auto dot = path.rfind('.');
        std::string ext = dot == std::string::npos ? "" : path.substr(dot + 1);
        for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const std::string type = ext == "png"   ? "image/png"
                                 : ext == "gif" ? "image/gif"
                                 : ext == "bmp" ? "image/bmp"
                                                : "image/jpeg";
        std::string b64;
        b64.reserve((data->size() + 2) / 3 * 4);
        for (std::size_t i = 0; i < data->size(); i += 3) {
            const auto byte = [&data](std::size_t k) {
                return k < data->size() ? static_cast<unsigned char>((*data)[k]) : 0u;
            };
            const unsigned v = (byte(i) << 16) | (byte(i + 1) << 8) | byte(i + 2);
            b64 += digits[(v >> 18) & 63];
            b64 += digits[(v >> 12) & 63];
            b64 += i + 1 < data->size() ? digits[(v >> 6) & 63] : '=';
            b64 += i + 2 < data->size() ? digits[v & 63] : '=';
        }
        out[c.name] = "data:" + type + ";base64," + std::move(b64);
    }
    return out.dump();
}

std::string playerSheetJson(const Character& c, const std::map<std::string, std::string>& spellText,
                            const std::vector<std::string>& rolls, bool owner, bool xpLeveling,
                            const std::map<std::string, std::string>& conditionText, bool encumbrance, bool critDouble,
                            const std::map<std::string, std::pair<CharacterEffect, bool>>& itemData,
                            const std::vector<WildShape>& wildShapes) {
    // Conditions' roll effects for the page's AC, speed and roll math (2014 exhaustion as "Exhaustion 1"-"3").
    json conditionEffects = json::object();
    for (const char* name : kConditionNames)
        if (auto e = conditionEffect(name, c.edition)) conditionEffects[name] = effectsJson({*e})[0];
    for (int level = 1; level <= 3; ++level)
        if (auto e = conditionEffect("Exhaustion " + std::to_string(level), c.edition))
            conditionEffects[e->name] = effectsJson({*e})[0];
    // The page's own shape (arrays by ability / level / coin), independent of the file format.
    json character{
        {"name", c.name},
        {"player", c.player},
        {"species", c.species},
        {"background", c.background},
        {"portrait", !portraitPath(c).empty()},
        {"abilities", c.abilities},
        {"saveProficient", c.saveProficient},
        {"armorClass", c.armorClass},
        {"maxHp", c.maxHp},
        {"maxHpChange", c.maxHpChange},
        {"concentration", c.concentration},
        {"exhaustion", c.exhaustion},
        {"trackAmmo", c.trackAmmo},
        {"hp", c.hp},
        {"tempHp", c.tempHp},
        {"speed", c.speed},
        {"deathSaveSuccesses", c.deathSaveSuccesses},
        {"deathSaveFailures", c.deathSaveFailures},
        {"conditions", c.conditions},
        {"inspiration", c.inspiration},
        {"slotsMax", c.slotsMax},
        {"slotsUsed", c.slotsUsed},
        {"pactSlots", c.pactSlots},
        {"pactLevel", c.pactLevel},
        {"pactUsed", c.pactUsed},
        {"spellcastingAbility", c.spellcastingAbility},
        {"coins", c.coins},
        {"infusions",
         [&c] {
             json list = json::array();
             for (const auto& x : c.infusions) list.push_back({{"name", x.name}, {"item", x.item}});
             return list;
         }()},
        {"infusionLimits", {infusionLimits(c).first, infusionLimits(c).second}},
        {"masteries", c.masteries},
        {"diceColor", c.diceColor},
        {"details",
         [&c, owner] {
             json d = json::object();
             // Others see the characteristics and appearance; the personality and backstory stay the player's.
             static const std::set<std::string> shared = {"gender", "eyes", "size", "height", "faith",
                                                          "hair",   "skin", "age",  "weight", "appearance"};
             for (const auto& [key, member] : CharacterDetails::fields())
                 if (owner || shared.count(key)) d[key] = c.details.*member;
             return d;
         }()},
        {"snapshots",
         [&c] {
             json list = json::array();
             for (const auto& s : c.snapshots)
                 list.push_back({{"time", s.time}, {"label", s.label}, {"changes", s.changes}});
             return list;
         }()},
        {"settings",
         {{"hpType", c.settings.hpType},
          {"coinWeight", c.settings.coinWeight},
          {"encumbrance", c.settings.encumbrance},
          {"multiclassRules", c.settings.multiclassRules},
          {"abilityCap", c.settings.abilityCap}}},
        {"masteryLimit", masteryLimit(c)},
        {"notes", c.notes},
        {"armorProficiencies", c.armorProficiencies},
        {"weaponProficiencies", c.weaponProficiencies},
        {"toolProficiencies", c.toolProficiencies},
        {"languages", c.languages},
        {"senses", c.senses},
        {"resistances", c.resistances},
        {"immunities", c.immunities},
        {"vulnerabilities", c.vulnerabilities},
        {"saveNotes", c.saveNotes},
        {"alignment", c.alignment},
        {"experience", c.experience},
        {"edition", c.edition},
        {"jackOfAllTrades", c.jackOfAllTrades},
        {"initiativeOverride", c.initiativeOverride ? json(*c.initiativeOverride) : json()},
        {"passivePerceptionOverride", c.passivePerceptionOverride ? json(*c.passivePerceptionOverride) : json()}};
    if (!c.buildState.empty()) { // the character builder
        character["buildState"] = c.buildState;
        character["buildNote"] = c.buildNote;
        character["buildRules"] = builderRules(c);
        if (owner) character["buildDraft"] = json::parse(c.buildDraft.empty() ? "{}" : c.buildDraft, nullptr, false);
    }
    character["skills"] = json::object();
    for (const auto& [name, level] : c.skills) character["skills"][name] = level;
    character["classes"] = json::array();
    for (const auto& k : c.classes)
        character["classes"].push_back({{"name", k.name},
                                        {"subclass", k.subclass},
                                        {"level", k.level},
                                        {"hitDie", k.hitDie},
                                        {"hitDiceUsed", k.hitDiceUsed}});
    character["effects"] = effectsJson(c.effects);
    character["companions"] = companionsJson(c.companions);
    character["wildShape"] = c.wildShape ? wildShapeJson(*c.wildShape) : json();
    character["armorClassWithEffects"] = effectiveArmorClass(c);
    character["resources"] = json::array();
    for (const auto& r : c.resources)
        character["resources"].push_back(
            {{"name", r.name}, {"max", r.max}, {"used", r.used}, {"shortRest", r.shortRest}});
    character["attacks"] = json::array();
    for (const auto& a : c.attacks)
        character["attacks"].push_back(
            {{"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}});
    character["customRolls"] = json::array();
    for (const auto& r : c.customRolls) character["customRolls"].push_back({{"name", r.name}, {"formula", r.formula}});
    character["spells"] = json::array();
    for (const auto& sp : c.spells) {
        json spell{{"name", sp.name},           {"level", sp.level},
                   {"prepared", sp.prepared},   {"alwaysPrepared", sp.alwaysPrepared},
                   {"source", sp.source},       {"notes", sp.notes},
                   {"uses", sp.uses},           {"used", sp.used},
                   {"shortRest", sp.shortRest}, {"resource", sp.resource},
                   {"edition", sp.edition}};
        if (const auto it = spellText.find(sp.name); it != spellText.end()) addSpellInfo(spell, it->second);
        character["spells"].push_back(spell);
    }
    character["items"] = json::array();
    for (const auto& it : c.items) {
        character["items"].push_back({{"name", it.name},
                                      {"quantity", it.quantity},
                                      {"weight", it.weight},
                                      {"equipped", it.equipped},
                                      {"attuned", it.attuned},
                                      {"spent", it.spent},
                                      {"needsAttunement", it.needsAttunement},
                                      {"type", it.type},
                                      {"rarity", it.rarity},
                                      {"properties", it.properties},
                                      {"cost", it.cost},
                                      {"attunementNote", it.attunementNote},
                                      {"description", it.description},
                                      {"container", it.container}});
        if (const auto rule = containerRule(it)) // a container: capacity (0 = no limit), weightless contents
            character["items"].back()["box"] = {{"capacity", rule->capacity}, {"weightless", rule->weightless}};
        if (it.effect)
            character["items"].back()["effect"] = effectsJson({*it.effect})[0];
        else if (const auto d = itemData.find(it.name); d != itemData.end()) {
            character["items"].back()["dataEffect"] = effectsJson({d->second.first})[0];
            character["items"].back()["dataNeedsAttunement"] = d->second.second;
        }
    }
    character["features"] = json::array();
    for (const auto& f : c.features)
        character["features"].push_back({{"name", f.name},
                                         {"source", f.source},
                                         {"text", f.text},
                                         {"activation", static_cast<int>(activationOf(f.text))},
                                         {"group", static_cast<int>(featureGroup(c, f))}});
    json spells = json::object();
    for (const auto& s : c.spells)
        if (const auto it = spellText.find(s.name); it != spellText.end()) spells[s.name] = it->second;
    const SlotRecovery rule = slotRecovery(c);
    const json recovery = rule.available()
                              ? json{{"feature", rule.feature}, {"budget", rule.budget}, {"maxLevel", rule.maxLevel}}
                              : json();
    json conditions = json::object();
    for (const auto& name : c.conditions)
        if (const auto it = conditionText.find(name); it != conditionText.end()) conditions[name] = it->second;
    json journal = json::array();
    for (const auto& e : c.journal) journal.push_back({{"date", e.date}, {"title", e.title}, {"text", e.text}});
    character["journal"] = journal;
    if (!owner) {
        character["notes"] = "";
        character["journal"] = json::array();
        character["items"] = json::array();
        character["coins"] = json::array({0, 0, 0, 0, 0});
        character["customRolls"] = json::array();
    }
    return json{{"character", character},
                {"spellText", spells},
                {"conditionText", conditions},
                {"rules", sheetRules(c)},
                {"rolls", owner ? rolls : std::vector<std::string>()},
                {"xpLeveling", xpLeveling},
                {"encumbrance", encumbrance},
                {"critDouble", critDouble},
                {"slotRecovery", recovery},
                {"effectTable", owner ? effectsJson(effectTable(c)) : json::array()},
                {"conditionEffects", conditionEffects},
                {"wildShapes",
                 [&] {
                     json list = json::array();
                     if (owner)
                         for (const auto& w : wildShapes) list.push_back(wildShapeJson(w));
                     return list;
                 }()}}
        .dump();
}

std::string rollFeedJson(const std::vector<FeedRoll>& rolls) {
    json out = json::array();
    for (const auto& r : rolls) out.push_back({{"time", r.time}, {"who", r.who}, {"text", r.text}});
    return out.dump();
}

namespace {

std::vector<std::string> textList(const json& j, const char* key, std::size_t maxItems) {
    std::vector<std::string> out;
    if (!j.contains(key) || !j[key].is_array()) return out;
    for (const auto& v : j[key])
        if (v.is_string() && out.size() < maxItems && !v.get<std::string>().empty())
            out.push_back(v.get<std::string>().substr(0, 200));
    return out;
}

int number(const json& j, const char* key, int fallback, int lo, int hi) {
    if (!j.contains(key) || !j[key].is_number()) return fallback;
    const double v = j[key].get<double>();
    return std::clamp(static_cast<int>(v), lo, hi);
}

// The player's edit mode: the page-shaped character (see playerSheetJson) onto `c`. Live play state,
// inventory, coins, notes and the player link are left alone (they have their own actions).
void applySheetEdit(Character& c, const json& e) {
    // Only the fields the edit has change.
    const auto setText = [&e](const char* key, std::string& out, std::size_t max) {
        if (e.contains(key) && e[key].is_string()) out = text(e, key, max);
    };
    const auto setList = [&e](const char* key, std::vector<std::string>& out, std::size_t max) {
        if (e.contains(key) && e[key].is_array()) out = textList(e, key, max);
    };
    setText("player", c.player, 120);
    setText("species", c.species, 120);
    setText("background", c.background, 120);
    setText("alignment", c.alignment, 60);
    c.experience = number(e, "experience", c.experience, 0, 10000000);
    if (e.contains("classes") && e["classes"].is_array()) {
        std::vector<CharacterClass> classes;
        for (const auto& k : e["classes"]) {
            if (!k.is_object() || classes.size() >= 12) continue;
            CharacterClass cl;
            cl.name = text(k, "name", 60);
            cl.subclass = text(k, "subclass", 80);
            cl.level = number(k, "level", 1, 1, 20);
            cl.hitDie = number(k, "hitDie", 8, 4, 12);
            cl.hitDiceUsed = number(k, "hitDiceUsed", 0, 0, cl.level);
            if (!cl.name.empty()) classes.push_back(cl);
        }
        c.classes = classes;
    }
    if (e.contains("abilities") && e["abilities"].is_array() && e["abilities"].size() == 6)
        for (std::size_t i = 0; i < 6; ++i)
            if (e["abilities"][i].is_number()) c.abilities[i] = std::clamp(e["abilities"][i].get<int>(), 1, 30);
    if (e.contains("saveProficient") && e["saveProficient"].is_array() && e["saveProficient"].size() == 6)
        for (std::size_t i = 0; i < 6; ++i)
            if (e["saveProficient"][i].is_boolean()) c.saveProficient[i] = e["saveProficient"][i].get<bool>();
    if (e.contains("skills") && e["skills"].is_object()) {
        c.skills.clear();
        for (const auto& info : characterSkills())
            if (e["skills"].contains(info.name) && e["skills"][info.name].is_number()) {
                const int level = std::clamp(e["skills"][info.name].get<int>(), 0, 2);
                if (level > 0) c.skills.emplace_back(info.name, level);
            }
    }
    if (e.contains("jackOfAllTrades") && e["jackOfAllTrades"].is_boolean())
        c.jackOfAllTrades = e["jackOfAllTrades"].get<bool>();
    setList("armorProficiencies", c.armorProficiencies, 50);
    setList("weaponProficiencies", c.weaponProficiencies, 50);
    setList("toolProficiencies", c.toolProficiencies, 50);
    setList("languages", c.languages, 50);
    setList("senses", c.senses, 20);
    setList("resistances", c.resistances, 30);
    setList("immunities", c.immunities, 30);
    setList("vulnerabilities", c.vulnerabilities, 30);
    setList("saveNotes", c.saveNotes, 20);
    setList("masteries", c.masteries, 12);
    c.armorClass = number(e, "armorClass", c.armorClass, 0, 50);
    c.maxHp = number(e, "maxHp", c.maxHp, 1, 9999);
    c.hp = std::min(c.hp, c.currentMaxHp());
    c.speed = number(e, "speed", c.speed, 0, 500);
    const auto optionalNumber = [&e](const char* key, std::optional<int>& out, int lo, int hi) {
        if (!e.contains(key)) return;
        if (e[key].is_number())
            out = std::clamp(e[key].get<int>(), lo, hi);
        else if (e[key].is_null())
            out.reset();
    };
    optionalNumber("initiativeOverride", c.initiativeOverride, -20, 30);
    optionalNumber("passivePerceptionOverride", c.passivePerceptionOverride, 0, 50);
    setText("spellcastingAbility", c.spellcastingAbility, 3);
    if (e.contains("slotsMax") && e["slotsMax"].is_array() && e["slotsMax"].size() == 9)
        for (std::size_t i = 0; i < 9; ++i) {
            c.slotsMax[i] = e["slotsMax"][i].is_number() ? std::clamp(e["slotsMax"][i].get<int>(), 0, 9) : 0;
            c.slotsUsed[i] = std::min(c.slotsUsed[i], c.slotsMax[i]);
        }
    c.pactSlots = number(e, "pactSlots", c.pactSlots, 0, 9);
    c.pactLevel = number(e, "pactLevel", c.pactLevel, 0, 9);
    c.pactUsed = std::min(c.pactUsed, c.pactSlots);
    if (e.contains("resources") && e["resources"].is_array()) {
        std::vector<CharacterResource> list;
        for (const auto& r : e["resources"]) {
            if (!r.is_object() || list.size() >= 50) continue;
            CharacterResource res;
            res.name = text(r, "name", 80);
            res.max = number(r, "max", 1, 1, 99);
            res.used = number(r, "used", 0, 0, res.max);
            res.shortRest = r.value("shortRest", false);
            if (!res.name.empty()) list.push_back(res);
        }
        c.resources = list;
    }
    if (e.contains("attacks") && e["attacks"].is_array()) {
        std::vector<CharacterAttack> list;
        for (const auto& a : e["attacks"]) {
            if (!a.is_object() || list.size() >= 100) continue;
            CharacterAttack at{text(a, "name", 80), text(a, "toHit", 30), text(a, "damage", 120), text(a, "range", 40),
                               text(a, "notes", 300)};
            if (!at.name.empty()) list.push_back(at);
        }
        c.attacks = list;
    }
    if (e.contains("spells") && e["spells"].is_array()) {
        std::vector<CharacterSpell> list;
        for (const auto& s : e["spells"]) {
            if (!s.is_object() || list.size() >= 300) continue;
            CharacterSpell sp;
            sp.name = text(s, "name", 80);
            sp.level = number(s, "level", 0, 0, 9);
            sp.prepared = s.value("prepared", false);
            sp.alwaysPrepared = s.value("alwaysPrepared", false);
            sp.source = text(s, "source", 80);
            sp.notes = text(s, "notes", 1000);
            sp.uses = number(s, "uses", 0, 0, 99);
            sp.used = number(s, "used", 0, 0, sp.uses);
            sp.shortRest = s.value("shortRest", false);
            sp.resource = text(s, "resource", 80);
            sp.edition = number(s, "edition", 0, 0, 2024);
            if (sp.edition != 2014 && sp.edition != 2024) sp.edition = 0;
            if (!sp.name.empty()) list.push_back(sp);
        }
        c.spells = list;
    }
    if (e.contains("features") && e["features"].is_array()) {
        std::vector<CharacterFeature> list;
        for (const auto& f : e["features"]) {
            if (!f.is_object() || list.size() >= 300) continue;
            CharacterFeature ft{text(f, "name", 120), text(f, "source", 80), text(f, "text", 20000)};
            if (!ft.name.empty()) list.push_back(ft);
        }
        c.features = list;
    }
}

// "Max HP 24 -> 31; added the spell Fireball": what changed between two character files.
std::string describeChanges(const json& before, const json& after, std::vector<std::string>& keys) {
    static const std::map<std::string, std::string> labels = {{"player", "player"},
                                                              {"species", "species"},
                                                              {"background", "background"},
                                                              {"alignment", "alignment"},
                                                              {"experience", "XP"},
                                                              {"armorClass", "AC"},
                                                              {"maxHp", "max HP"},
                                                              {"hp", "HP"},
                                                              {"speed", "speed"},
                                                              {"initiative", "initiative"},
                                                              {"passivePerception", "passive Perception"},
                                                              {"spellcastingAbility", "spellcasting ability"},
                                                              {"jackOfAllTrades", "Jack of All Trades"}};
    static const std::map<std::string, std::string> lists = {{"spells", "spell"},   {"features", "feature"},
                                                             {"attacks", "attack"}, {"resources", "feature with uses"},
                                                             {"items", "item"},     {"classes", "class"}};
    std::vector<std::string> parts;
    for (const auto& [key, value] : after.items()) {
        if (key == "playerChanges" || (before.contains(key) && before[key] == value)) continue;
        keys.push_back(key);
        const json old = before.contains(key) ? before[key] : json();
        if (const auto l = labels.find(key); l != labels.end() && !value.is_structured()) {
            const auto show = [](const json& v) { return v.is_string() ? v.get<std::string>() : v.dump(); };
            parts.push_back(l->second + " " + (old.is_null() ? "-" : show(old)) + " -> " + show(value));
        } else if (const auto n = lists.find(key); n != lists.end() && value.is_array() && old.is_array()) {
            const std::size_t partsBefore = parts.size();
            if (key == "classes") // "Wizard 4 -> 5"
                for (const auto& k : value)
                    for (const auto& o : old)
                        if (o.value("name", std::string()) == k.value("name", std::string()) &&
                            o.value("level", 0) != k.value("level", 0))
                            parts.push_back(k.value("name", std::string()) + " " + std::to_string(o.value("level", 0)) +
                                            " -> " + std::to_string(k.value("level", 0)));
            std::set<std::string> was, now;
            for (const auto& x : old) was.insert(x.value("name", std::string()));
            for (const auto& x : value) now.insert(x.value("name", std::string()));
            bool named = false;
            for (const auto& x : now)
                if (!was.count(x)) {
                    parts.push_back("added the " + n->second + " " + x);
                    named = true;
                }
            for (const auto& x : was)
                if (!now.count(x)) {
                    parts.push_back("removed the " + n->second + " " + x);
                    named = true;
                }
            if (!named && parts.size() == partsBefore) parts.push_back("changed " + key);
        } else if (key == "abilities" && value.is_object() && old.is_object()) { // {"str": 10, ...}
            static const char* keys6[] = {"str", "dex", "con", "int", "wis", "cha"};
            static const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
            for (std::size_t i = 0; i < 6; ++i)
                if (old.value(keys6[i], json()) != value.value(keys6[i], json()))
                    parts.push_back(std::string(names[i]) + " " + old.value(keys6[i], json()).dump() + " -> " +
                                    value.value(keys6[i], json()).dump());
        } else if (key == "skills" && value.is_object() && old.is_object()) { // {"Arcana": 2, ...}
            static const char* levels[] = {"not proficient", "proficient", "expertise"};
            const auto level = [](const json& j, const std::string& name) {
                return std::clamp(j.contains(name) && j[name].is_number_integer() ? j[name].get<int>() : 0, 0, 2);
            };
            for (const auto& s : characterSkills())
                if (level(old, s.name) != level(value, s.name))
                    parts.push_back(std::string(s.name) + " " + levels[level(old, s.name)] + " -> " +
                                    levels[level(value, s.name)]);
        } else {
            static const std::map<std::string, std::string> words = {{"saveProficiencies", "saving throws"},
                                                                     {"skills", "skills"},
                                                                     {"spellSlots", "spell slots"},
                                                                     {"pactMagic", "pact magic"},
                                                                     {"armorProficiencies", "armor proficiencies"},
                                                                     {"weaponProficiencies", "weapon proficiencies"},
                                                                     {"toolProficiencies", "tool proficiencies"},
                                                                     {"languages", "languages"},
                                                                     {"senses", "senses"},
                                                                     {"resistances", "resistances"},
                                                                     {"immunities", "immunities"},
                                                                     {"vulnerabilities", "vulnerabilities"},
                                                                     {"saveNotes", "saving throw notes"},
                                                                     {"masteries", "weapon masteries"},
                                                                     {"spellSlotsUsed", "used spell slots"}};
            const auto w = words.find(key);
            parts.push_back("changed " + (w != words.end() ? w->second : key));
        }
    }
    std::string out;
    for (const auto& p : parts) out += (out.empty() ? "" : "; ") + p;
    return out;
}

} // namespace

bool recordPlayerChange(Character& c, const Character& before, std::string* summary) {
    const json was = json::parse(characterToJson(before));
    const json now = json::parse(characterToJson(c));
    std::vector<std::string> keys;
    const std::string text = describeChanges(was, now, keys);
    if (keys.empty()) return false;
    json old = json::object();
    for (const auto& k : keys) old[k] = was.contains(k) ? was[k] : json();
    c.playerChanges.push_back({localTimeText("%Y-%m-%d %H:%M"), text, old.dump()});
    if (c.playerChanges.size() > Character::kMaxPlayerChanges) c.playerChanges.erase(c.playerChanges.begin());
    if (summary) *summary = text;
    return true;
}

bool undoPlayerChange(Character& c, std::size_t index) {
    if (index >= c.playerChanges.size()) return false;
    const json old = json::parse(c.playerChanges[index].before, nullptr, false);
    if (!old.is_object()) return false;
    json now = json::parse(characterToJson(c));
    for (const auto& [key, value] : old.items()) {
        if (value.is_null())
            now.erase(key);
        else
            now[key] = value;
    }
    auto back = characterFromJson(now.dump());
    if (!back) return false;
    back->file = c.file;
    back->playerToken = c.playerToken;
    back->playerChanges = c.playerChanges;
    back->playerChanges.erase(back->playerChanges.begin() + static_cast<std::ptrdiff_t>(index));
    back->hp = std::min(back->hp, back->currentMaxHp()); // e.g. undoing a level up
    for (auto& k : back->classes) k.hitDiceUsed = std::min(k.hitDiceUsed, k.level);
    c = std::move(*back);
    return true;
}

PlayerActionResult applyPlayerAction(Character& c, const std::string& body) {
    PlayerActionResult r;
    json j;
    try {
        j = json::parse(body);
    } catch (const json::exception&) {
        return r;
    }
    if (!j.is_object()) return r;
    const std::string op = text(j, "op", 32);
    r.valid = true;
    r.changed = true;
    int n = 0;
    std::size_t i = 0;
    if (op == "damage" && readNumber(j, "amount", n) && n >= 0) {
        n = std::min(n, 9999);
        // A damage type applies resistances, immunities and vulnerabilities.
        const std::string type = text(j, "type", 20);
        std::string defense;
        const int rolled = n;
        n = damageAfterDefenses(c, n, type, &defense);
        const bool shaped = c.wildShape.has_value();
        damageCharacter(c, n); // temp HP, then a 2014 Wild Shape form's own HP
        r.summary =
            "took " + std::to_string(n) + (type.empty() ? "" : " " + toLower(type)) + " damage" +
            (defense.empty() ? "" : " (" + std::to_string(rolled) + ", " + defense + ")") + " (" +
            (c.wildShape && c.wildShape->ownHp
                 ? c.wildShape->name + " " + std::to_string(c.wildShape->hp) + "/" + std::to_string(c.wildShape->maxHp)
                 : std::to_string(c.hp) + "/" + std::to_string(c.currentMaxHp())) +
            " HP)" + (shaped && !c.wildShape ? ", dropping out of Wild Shape" : "");
        const std::string spell = c.concentration;
        if (!spell.empty() && checkConcentration(c))
            r.summary += "; lost concentration on " + spell;
        else if (!spell.empty() && n > 0)
            r.summary += "; CON save DC " + std::to_string(concentrationDc(n)) + " to keep concentrating on " + spell;
    } else if (op == "heal" && readNumber(j, "amount", n) && n >= 0) {
        healCharacter(c, std::min(n, 9999)); // a 2014 Wild Shape form heals instead
        r.summary =
            "healed " + std::to_string(n) + " (" +
            (c.wildShape && c.wildShape->ownHp
                 ? c.wildShape->name + " " + std::to_string(c.wildShape->hp) + "/" + std::to_string(c.wildShape->maxHp)
                 : std::to_string(c.hp) + "/" + std::to_string(c.currentMaxHp())) +
            " HP)";
    } else if (op == "maxHpChange" && readNumber(j, "value", n)) {
        setMaxHpChange(c, n);
        const int after = c.currentMaxHp();
        r.summary = c.maxHpChange == 0 ? "max HP back to " + std::to_string(after)
                                       : "max HP " + std::string(c.maxHpChange > 0 ? "+" : "") +
                                             std::to_string(c.maxHpChange) + " (" + std::to_string(after) + ")";
    } else if (op == "temp" && readNumber(j, "value", n) && n >= 0) {
        c.tempHp = std::min(n, 9999);
        r.summary = "has " + std::to_string(c.tempHp) + " temporary HP";
    } else if (op == "inspiration" && j.contains("value") && j["value"].is_boolean()) {
        c.inspiration = j["value"].get<bool>();
        r.summary = c.inspiration ? "has inspiration" : "used inspiration";
    } else if (op == "deathSaves" && readNumber(j, "value", n)) {
        const std::string kind = text(j, "kind", 16);
        n = std::clamp(n, 0, 3);
        if (kind == "successes")
            c.deathSaveSuccesses = n;
        else if (kind == "failures")
            c.deathSaveFailures = n;
        else
            return PlayerActionResult{};
        r.summary = "death saves: " + std::to_string(c.deathSaveSuccesses) + " successes, " +
                    std::to_string(c.deathSaveFailures) + " failures";
    } else if (op == "condition" && j.contains("add") && j["add"].is_boolean()) {
        const std::string name = text(j, "name", 40);
        if (name.empty()) return PlayerActionResult{};
        const auto it = std::find(c.conditions.begin(), c.conditions.end(), name);
        if (j["add"].get<bool>()) {
            if (it != c.conditions.end()) return unchanged();
            c.conditions.push_back(name);
            r.summary = "is " + name;
            const std::string spell = c.concentration;
            if (checkConcentration(c)) r.summary += " and lost concentration on " + spell;
        } else {
            if (it == c.conditions.end()) return unchanged();
            c.conditions.erase(it);
            r.summary = "is no longer " + name;
        }
    } else if (op == "slot" && readNumber(j, "level", n) && n >= 1 && n <= 9) {
        const auto lv = static_cast<std::size_t>(n - 1);
        int used = 0;
        if (!readNumber(j, "used", used)) return PlayerActionResult{};
        c.slotsUsed[lv] = std::clamp(used, 0, c.slotsMax[lv]);
    } else if (op == "pact" && readNumber(j, "used", n)) {
        c.pactUsed = std::clamp(n, 0, c.pactSlots);
    } else if (op == "resource" && validIndex(j, c.resources.size(), i) && readNumber(j, "used", n)) {
        c.resources[i].used = std::clamp(n, 0, c.resources[i].max);
    } else if (op == "hitDice" && validIndex(j, c.classes.size(), i) && readNumber(j, "used", n)) {
        c.classes[i].hitDiceUsed = std::clamp(n, 0, c.classes[i].level);
    } else if (op == "coins" && validIndex(j, c.coins.size(), i) && readNumber(j, "value", n)) {
        c.coins[i] = std::clamp(n, 0, 99999999);
    } else if (op == "infusion") {
        // Artificer infusions: learn one (up to the known limit), forget one, or put one in an item (up to the
        // infused-items limit; one infusion per item).
        const auto [known, active] = infusionLimits(c);
        if (j.contains("learn") && j["learn"].is_string()) {
            const std::string name = text(j, "learn", 100);
            if (name.empty() || static_cast<int>(c.infusions.size()) >= known ||
                std::any_of(c.infusions.begin(), c.infusions.end(), [&](const auto& x) { return x.name == name; }))
                return PlayerActionResult{};
            c.infusions.push_back({name, ""});
            r.summary = "learned the " + name + " infusion";
        } else if (j.contains("forget") && readNumber(j, "forget", n) && n >= 0 &&
                   static_cast<std::size_t>(n) < c.infusions.size()) {
            r.summary = "forgot the " + c.infusions[static_cast<std::size_t>(n)].name + " infusion";
            c.infusions.erase(c.infusions.begin() + n);
        } else if (validIndex(j, c.infusions.size(), i) && j.contains("item") && j["item"].is_string()) {
            const std::string item = text(j, "item", 200);
            auto& inf = c.infusions[i];
            if (!item.empty()) {
                const bool has =
                    std::any_of(c.items.begin(), c.items.end(), [&](const auto& it) { return it.name == item; });
                const bool taken = std::any_of(c.infusions.begin(), c.infusions.end(),
                                               [&](const auto& x) { return &x != &inf && x.item == item; });
                const auto infused = std::count_if(c.infusions.begin(), c.infusions.end(),
                                                   [](const auto& x) { return !x.item.empty(); });
                if (!has || taken || (inf.item.empty() && infused >= active)) return PlayerActionResult{};
            }
            inf.item = item;
            r.summary = item.empty() ? "ended the " + inf.name + " infusion" : "infused " + item + " with " + inf.name;
        } else {
            return PlayerActionResult{};
        }
    } else if (op == "masteries" && j.contains("list") && j["list"].is_array()) {
        // 2024 Weapon Mastery: the weapons picked, up to the classes' limit (D&D Beyond lets them change on a
        // long rest; the page doesn't enforce when).
        std::vector<std::string> list;
        for (const auto& v : j["list"]) {
            if (!v.is_string()) return PlayerActionResult{};
            std::string w = v.get<std::string>();
            const std::string property = weaponMasteryProperty(w);
            if (property.empty()) return PlayerActionResult{};
            w = attackWeapon(w); // the table's spelling
            if (std::find(list.begin(), list.end(), w) != list.end()) return PlayerActionResult{};
            list.push_back(w);
        }
        if (static_cast<int>(list.size()) > masteryLimit(c)) return PlayerActionResult{};
        c.masteries = list;
        std::string names;
        for (const auto& w : list) names += (names.empty() ? "" : ", ") + w;
        r.summary = list.empty() ? "cleared their weapon masteries" : "picked weapon masteries: " + names;
    } else if (op == "money" && validIndex(j, c.coins.size(), i) && readNumber(j, "amount", n)) {
        // Add or spend coins; spending breaks larger coins when needed.
        std::string note;
        if (n == 0 || !changeCoins(c.coins, i, std::clamp(n, -99999999, 99999999), &note)) return PlayerActionResult{};
        static const char* const names[5] = {"cp", "sp", "ep", "gp", "pp"};
        r.summary = (n > 0 ? "got " : "spent ") + std::to_string(std::abs(n)) + " " + names[i] +
                    (note.empty() ? "" : " (" + note + ")");
    } else if (op == "snapshot") {
        // The app saves it (the page can't write files); nothing on the sheet changes.
        r.snapshotLabel = trim(text(j, "label", 80));
        if (r.snapshotLabel.empty()) r.snapshotLabel = "Saved by the player";
        r.changed = false;
        r.summary = "saved a snapshot of their character (" + r.snapshotLabel + ")";
    } else if (op == "notes" && j.contains("text") && j["text"].is_string()) {
        c.notes = text(j, "text", 200000);
    } else if (op == "questNote") {
        r.questTitle = text(j, "quest", 200);
        r.questNote = text(j, "text", 2000);
        if (r.questTitle.empty() || r.questNote.find_first_not_of(" \n\t") == std::string::npos)
            return PlayerActionResult{};
        r.changed = false; // the quest log changes, not the character
        r.summary = "added a note to the quest " + r.questTitle;
    } else if (op == "journalAdd") {
        JournalEntry e{text(j, "date", 20), text(j, "title", 200), text(j, "text", 100000)};
        if ((e.title.empty() && e.text.empty()) || c.journal.size() >= 2000) return PlayerActionResult{};
        c.journal.push_back(std::move(e));
        r.summary = "wrote in their journal";
    } else if (op == "journalEdit" && validIndex(j, c.journal.size(), i)) {
        c.journal[i].title = text(j, "title", 200);
        c.journal[i].text = text(j, "text", 100000);
    } else if (op == "journalRemove" && validIndex(j, c.journal.size(), i)) {
        c.journal.erase(c.journal.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "item" && validIndex(j, c.items.size(), i)) {
        auto& item = c.items[i];
        if (readNumber(j, "quantity", n)) item.quantity = std::clamp(n, 0, 99999);
        if (j.contains("equipped") && j["equipped"].is_boolean()) item.equipped = j["equipped"].get<bool>();
        if (j.contains("attuned") && j["attuned"].is_boolean()) item.attuned = j["attuned"].get<bool>();
        if (j.contains("container") && j["container"].is_string()) { // move it into a container, or out
            const std::string box = text(j, "container", 120);
            if (!canPutInContainer(c, i, box)) return PlayerActionResult{};
            item.container = box;
            r.summary = box.empty() ? "took " + item.name + " out" : "put " + item.name + " in " + box;
        }
    } else if (op == "addCustom") {
        // Manage custom, like D&D Beyond: an action, attack, item or spell for this sheet only.
        const std::string kind = text(j, "kind", 10), name = trim(text(j, "name", 120));
        if (name.empty()) return PlayerActionResult{};
        if (kind == "action") {
            if (c.features.size() >= 500) return PlayerActionResult{};
            // The activation leads the text, D&D Beyond style ("1 bonus action. ..."), so the Actions tab sorts it.
            static const char* const prefix[] = {"", "1 action. ", "1 bonus action. ", "1 reaction. "};
            const int act = number(j, "activation", 0, 0, 3);
            c.features.push_back({name, "Custom", prefix[act] + text(j, "text", 5000)});
            if (const int uses = number(j, "uses", 0, 0, 99); uses > 0 && c.resources.size() < 100)
                c.resources.push_back({name, uses, 0, j.value("shortRest", false)});
            r.summary = "added a custom action: " + name;
        } else if (kind == "attack") {
            if (c.attacks.size() >= 200) return PlayerActionResult{};
            c.attacks.push_back(
                {name, text(j, "toHit", 20), text(j, "damage", 80), text(j, "range", 40), text(j, "notes", 500)});
            r.summary = "added a custom attack: " + name;
        } else if (kind == "item") {
            if (c.items.size() >= 1000) return PlayerActionResult{};
            CharacterItem item;
            item.name = name;
            item.quantity = number(j, "quantity", 1, 0, 99999);
            item.weight = j.contains("weight") && j["weight"].is_number()
                              ? std::clamp(j["weight"].get<double>(), 0.0, 10000.0)
                              : 0;
            item.description = text(j, "text", 5000);
            c.items.push_back(item);
            r.summary = "added a custom item: " + name;
        } else if (kind == "spell") {
            if (c.spells.size() >= 1000) return PlayerActionResult{};
            CharacterSpell spell;
            spell.name = name;
            spell.level = number(j, "level", 0, 0, 9);
            spell.prepared = spell.level > 0;
            spell.source = "Custom";
            spell.notes = text(j, "text", 5000);
            c.spells.push_back(spell);
            r.summary = "added a custom spell: " + name;
        } else {
            return PlayerActionResult{};
        }
    } else if (op == "removeCustom") {
        // A custom action (and its uses) or any attack.
        const std::string kind = text(j, "kind", 10);
        if (kind == "action" && validIndex(j, c.features.size(), i) && c.features[i].source == "Custom") {
            const std::string name = c.features[i].name;
            r.summary = "removed the custom action " + name;
            c.features.erase(c.features.begin() + static_cast<std::ptrdiff_t>(i));
            c.resources.erase(std::remove_if(c.resources.begin(), c.resources.end(),
                                             [&](const CharacterResource& x) { return x.name == name; }),
                              c.resources.end());
        } else if (kind == "attack" && validIndex(j, c.attacks.size(), i)) {
            r.summary = "removed the attack " + c.attacks[i].name;
            c.attacks.erase(c.attacks.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            return PlayerActionResult{};
        }
    } else if (op == "addItem") {
        CharacterItem item;
        item.name = text(j, "name", 120);
        if (item.name.empty() || c.items.size() >= 1000) return PlayerActionResult{};
        c.items.push_back(item);
        r.summary = "added " + item.name + " to their inventory";
    } else if (op == "removeItem" && validIndex(j, c.items.size(), i)) {
        r.summary = "removed " + c.items[i].name + " from their inventory";
        for (auto& inf : c.infusions) // its infusion ends
            if (inf.item == c.items[i].name) inf.item.clear();
        const std::string removed = c.items[i].name;
        c.items.erase(c.items.begin() + static_cast<std::ptrdiff_t>(i));
        renameContainer(c, removed, ""); // what was in it is carried
    } else if (op == "prepare" && j.contains("prepared") && j["prepared"].is_boolean()) {
        // Manage spells: prepare or unprepare a spell by name; preparing one that isn't on the sheet
        // adds it (from the class's list).
        const std::string name = text(j, "name", 120);
        const bool prepared = j["prepared"].get<bool>();
        if (name.empty()) return PlayerActionResult{};
        int edition = 0; // a spell of the other rules (a 2014 "Legacy" spell on a 2024 sheet, or back)
        readNumber(j, "edition", edition);
        if (edition != 2014 && edition != 2024) edition = 0;
        auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const CharacterSpell& s) {
            return equalsIgnoreCase(s.name, name) && (edition == 0 || spellEdition(c, s) == edition);
        });
        if (it == c.spells.end()) {
            // "spellbook": a Wizard copies a spell into the book without preparing it.
            const bool spellbook = j.contains("spellbook") && j["spellbook"].is_boolean() && j["spellbook"].get<bool>();
            if ((!prepared && !spellbook) || c.spells.size() >= 1000) return PlayerActionResult{};
            CharacterSpell spell;
            spell.name = name;
            readNumber(j, "level", spell.level);
            spell.level = std::clamp(spell.level, 0, 9);
            spell.source = text(j, "source", 60);
            spell.edition = edition == c.edition ? 0 : edition;
            spell.prepared = prepared && spell.level > 0;
            c.spells.push_back(spell);
            r.summary = (spellbook && !prepared ? "copied into their spellbook " : "added the spell ") + name;
        } else {
            it->prepared = prepared;
            r.summary = (prepared ? "prepared " : "unprepared ") + it->name;
        }
    } else if (op == "removeSpell") {
        const std::string name = text(j, "name", 120);
        int edition = 0;
        readNumber(j, "edition", edition);
        const auto it = std::find_if(c.spells.begin(), c.spells.end(), [&](const CharacterSpell& s) {
            return equalsIgnoreCase(s.name, name) && (edition == 0 || spellEdition(c, s) == edition);
        });
        if (it == c.spells.end()) return PlayerActionResult{};
        r.summary = "removed the spell " + it->name;
        c.spells.erase(it);
    } else if (op == "addRoll") {
        CharacterRoll roll{text(j, "name", 60), text(j, "formula", 100)};
        if (roll.name.empty()) roll.name = roll.formula;
        if (roll.formula.empty() || !DiceExpression::parse(roll.formula) || c.customRolls.size() >= 100)
            return PlayerActionResult{};
        c.customRolls.push_back(roll);
        r.summary = "saved the roll " + roll.name + " (" + roll.formula + ")";
    } else if (op == "removeRoll" && validIndex(j, c.customRolls.size(), i)) {
        c.customRolls.erase(c.customRolls.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "rest") {
        const std::string kind = text(j, "kind", 16);
        if (kind == "short")
            shortRest(c);
        else if (kind == "long")
            longRest(c, text(j, "hitDice", 8) == "all");
        else
            return PlayerActionResult{};
        r.summary = "took a " + kind + " rest";
    } else if (op == "edit" && j.contains("character") && j["character"].is_object()) {
        const Character before = c;
        applySheetEdit(c, j["character"]);
        std::string summary;
        if (!recordPlayerChange(c, before, &summary)) return unchanged();
        r.summary = "changed their sheet: " + summary;
    } else if (op == "buildDraft" && c.buildState == "building" && j.contains("draft") && j["draft"].is_object()) {
        std::string draft = j["draft"].dump();
        if (draft.size() > 200000) return PlayerActionResult{};
        c.buildDraft = std::move(draft); // no toast: it's saved as they go
    } else if (op == "buildSubmit" && c.buildState == "building" && j.contains("character") &&
               j["character"].is_object()) {
        applySheetEdit(c, j["character"]);
        const std::string name = trim(text(j["character"], "name", 80)); // the builder names it
        if (!name.empty()) c.name = name;
        // Its starting equipment and coins (the sheet edit leaves the inventory alone).
        const json& b = j["character"];
        if (b.contains("items") && b["items"].is_array()) {
            c.items.clear();
            for (const auto& it : b["items"]) {
                if (!it.is_object() || c.items.size() >= 300) continue;
                CharacterItem item;
                item.name = text(it, "name", 120);
                item.quantity = number(it, "quantity", 1, 0, 9999);
                item.weight = it.contains("weight") && it["weight"].is_number()
                                  ? std::clamp(it["weight"].get<double>(), 0.0, 10000.0)
                                  : 0;
                item.equipped = it.value("equipped", false);
                item.notes = text(it, "notes", 1000);
                if (!item.name.empty()) c.items.push_back(item);
            }
        }
        if (b.contains("coins") && b["coins"].is_array() && b["coins"].size() == 5)
            for (std::size_t k = 0; k < 5; ++k)
                c.coins[k] = b["coins"][k].is_number_integer() ? std::clamp(b["coins"][k].get<int>(), 0, 99999999) : 0;
        // The builder's optional details: personality, appearance and backstory as the player's
        // notes, and a portrait link (downloaded once like a D&D Beyond portrait).
        if (const std::string notes = text(b, "notes", 20000); !notes.empty()) c.notes = notes;
        if (const std::string link = text(b, "portrait", 500);
            link.rfind("https://", 0) == 0 || link.rfind("http://", 0) == 0)
            c.portrait = link;
        c.hp = c.maxHp; // a new character starts at full health
        c.buildState = "pending";
        c.buildNote.clear();
        r.summary = "finished building their character: it waits for your approval on the Characters page";
    } else if (op == "roll") {
        r.changed = false;
        r.rollFormula = text(j, "formula", 100);
        r.rollLabel = text(j, "label", 80);
        r.rollInTaleSpire = j.value("taleSpire", false);
        r.rollWithoutEffects = j.value("companion", false);
        r.rollHeals = j.value("heal", false);
        if (r.rollHeals) r.rollWithoutEffects = true; // hit dice: no roll bonuses
        if (r.rollFormula.empty()) return PlayerActionResult{};
        if (readNumber(j, "target", n) && n > 0) {
            r.rollTarget = n;
            r.rollDamage = j.value("damage", false);
            r.rollDamageType = text(j, "damageType", 20);
        }
    } else if (op == "cast" && validIndex(j, c.spells.size(), i) && readNumber(j, "level", n)) {
        const auto& spell = c.spells[i];
        r.castSpell = spell.name;
        r.castLevel = spell.level == 0 ? 0 : n;
        // "free": cast without a slot (from a feat or species, like Fey Touched's Misty Step), spending
        // one of its own uses or one from its linked resource when it has them.
        const bool free = j.value("free", false) && n == spell.level;
        const bool limited = spellUsesLeft(c, spell) >= 0;
        if (spell.level > 0 && free && !castWithoutSlot(c, i)) return PlayerActionResult{};
        if (spell.level > 0 && !free && (n < spell.level || n > 9 || !spendSpellSlot(c, n)))
            return PlayerActionResult{};
        r.changed = spell.level > 0 && (!free || limited);
        if (j.contains("concentration") && j["concentration"] == true) { // casting another one ends the first
            endConcentration(c);
            c.concentration = spell.name;
            r.changed = true;
        }
    } else if (op == "spellUses" && validIndex(j, c.spells.size(), i) && readNumber(j, "used", n)) {
        auto& spell = c.spells[i]; // a pip clicked: set how many of its own uses are spent
        if (spell.uses <= 0) return PlayerActionResult{};
        spell.used = std::clamp(n, 0, spell.uses);
    } else if (op == "ammo" && validIndex(j, c.items.size(), i) && readNumber(j, "delta", n)) {
        auto& item = c.items[i]; // -1: one used by an attack roll; +1: undo that
        if (n < 0 && item.quantity > 0) {
            --item.quantity;
            ++item.spent;
        } else if (n > 0 && item.spent > 0) {
            ++item.quantity;
            --item.spent;
        } else {
            return unchanged();
        }
    } else if (op == "recoverAmmo" && validIndex(j, c.items.size(), i)) {
        auto& item = c.items[i];
        const int back = item.spent / 2;
        item.spent = 0;
        item.quantity += back;
        r.summary = "recovered " + std::to_string(back) + " " + item.name;
    } else if (op == "recoverSlots" && j.contains("levels") && j["levels"].is_array()) {
        std::vector<int> levels;
        for (const auto& v : j["levels"])
            if (v.is_number_integer() && levels.size() < 20) levels.push_back(v.get<int>());
        const std::string feature = slotRecovery(c).feature;
        if (!recoverSlots(c, levels)) return PlayerActionResult{};
        r.summary =
            "used " + feature + " (" + std::to_string(levels.size()) + (levels.size() == 1 ? " slot)" : " slots)");
    } else if (op == "details" && j.contains("field") && j["field"].is_string() && j.contains("value") &&
               j["value"].is_string()) {
        // The Background tab: one field ("eyes", "traits"...).
        const std::string key = j["field"].get<std::string>();
        const auto& list = CharacterDetails::fields();
        const auto it = std::find_if(list.begin(), list.end(), [&](const auto& f) { return key == f.first; });
        if (it == list.end()) return PlayerActionResult{};
        const std::string value = text(j, "value", 20000);
        if (c.details.*(it->second) == value) return unchanged();
        c.details.*(it->second) = value;
    } else if (op == "diceColor" && j.contains("color") && j["color"].is_string()) {
        // The player's 3D dice color: "#rrggbb", or "" for the default.
        const std::string color = j["color"].get<std::string>();
        if (!color.empty() && !std::regex_match(color, std::regex("#[0-9a-fA-F]{6}"))) return PlayerActionResult{};
        if (c.diceColor == color) return unchanged();
        c.diceColor = color;
    } else if (op == "trackAmmo" && j.contains("on") && j["on"].is_boolean()) {
        if (c.trackAmmo == j["on"].get<bool>()) return unchanged();
        c.trackAmmo = j["on"].get<bool>();
    } else if (op == "exhaustion" && readNumber(j, "level", n)) {
        n = std::clamp(n, 0, 6);
        if (n == c.exhaustion) return unchanged();
        c.exhaustion = n;
        r.summary = n == 0 ? "is no longer exhausted" : "has exhaustion " + std::to_string(n);
    } else if (op == "concentrate") { // "" ends it
        const std::string name = text(j, "name", 120);
        if (name == c.concentration) return unchanged();
        r.summary = name.empty() ? "stopped concentrating on " + c.concentration : "is concentrating on " + name;
        endConcentration(c);
        c.concentration = name;
    } else if (op == "addEffect" && j.contains("effect") && j["effect"].is_object()) {
        const auto list = effectsFromJson(json::array({j["effect"]}));
        if (list.empty() || c.effects.size() >= 50) return PlayerActionResult{};
        c.effects.push_back(list[0]);
        r.summary = "is under the effect " + list[0].name;
    } else if (op == "removeEffect" && validIndex(j, c.effects.size(), i)) {
        r.summary = "ended the effect " + c.effects[i].name;
        c.effects.erase(c.effects.begin() + static_cast<std::ptrdiff_t>(i));
    } else if (op == "initiative" && readNumber(j, "value", n) && n >= -10 && n <= 50) {
        r.changed = false;
        r.initiative = n;
        r.summary = "rolled " + std::to_string(n) + " for initiative";
    } else if (op == "moveToken" && readNumber(j, "col", n) && n >= -1000 && n <= 100000) {
        const int col = n;
        if (!readNumber(j, "row", n) || n < -1000 || n > 100000) return PlayerActionResult{};
        r.changed = false;
        r.moveToken = std::make_pair(col, n);
    } else if (op == "companionHp" && validIndex(j, c.companions.size(), i) && readNumber(j, "hp", n)) {
        auto& m = c.companions[i];
        m.hp = std::clamp(n, 0, m.maxHp);
        if (readNumber(j, "tempHp", n)) m.tempHp = std::clamp(n, 0, 999);
        r.summary = "set " + m.name + "'s HP to " + std::to_string(m.hp) + "/" + std::to_string(m.maxHp);
    } else if (op == "companionCondition" && validIndex(j, c.companions.size(), i) && j.contains("name") &&
               j["name"].is_string()) {
        auto& m = c.companions[i];
        const std::string name = text(j, "name", 40);
        const auto at = std::find(m.conditions.begin(), m.conditions.end(), name);
        if (j.value("add", true)) {
            if (at == m.conditions.end() && m.conditions.size() < 20) m.conditions.push_back(name);
        } else if (at != m.conditions.end()) {
            m.conditions.erase(at);
        }
    } else if (op == "wildShape") {
        if (j.value("end", false)) {
            if (!c.wildShape) return PlayerActionResult{};
            r.summary = "left the " + c.wildShape->name + " form";
            endWildShape(c);
        } else {
            auto form = wildShapeFromJson(j.value("form", json()));
            if (!form || !startWildShape(c, *form)) return PlayerActionResult{};
            r.summary = "turned into a " + c.wildShape->name;
        }
    } else if (op == "passTime" && readNumber(j, "rounds", n) && n >= 1 && n <= 14400) {
        const auto ended = passTime(c, n);
        r.summary = "let " + std::to_string(n / 10) + " minutes pass" +
                    (ended.empty() ? "" : " (" + joinNames(ended) + " ended)");
    } else if (op == "itemEffect" && validIndex(j, c.items.size(), i)) {
        // An item's always-on effect (from its data or written by hand); null removes it.
        auto& item = c.items[i];
        if (j.contains("effect") && j["effect"].is_null()) {
            item.effect.reset();
        } else {
            auto e = effectsFromJson(json::array({j.value("effect", json())}));
            if (e.empty()) return PlayerActionResult{};
            item.effect = e[0];
        }
        if (j.contains("needsAttunement") && j["needsAttunement"].is_boolean())
            item.needsAttunement = j["needsAttunement"].get<bool>();
        r.summary = (item.effect ? "set the effect of " : "removed the effect of ") + item.name;
    } else {
        return PlayerActionResult{};
    }
    return r;
}

namespace {

HttpResponse jsonResponse(const std::string& body) {
    HttpResponse r;
    r.status = 200;
    r.contentType = "application/json";
    r.body = body;
    return r;
}

// POST action from a player's own link.
HttpResponse playerAction(const std::string& request, const std::string& token, std::vector<PlayerAction>& actions) {
    std::string body = httpRequestBody(request);
    json reply{{"ok", true}};
    try {
        json j = json::parse(body);
        const std::string op = j.is_object() ? j.value("op", std::string()) : "";
        if (op == "roll" || op == "addRoll") {
            std::string error;
            if (!DiceExpression::parse(j.value("formula", std::string()), &error))
                return jsonResponse(json{{"ok", false}, {"error", "Can't roll that: " + error}}.dump());
        }
        if (op == "roll" && j.value("taleSpire", false)) {
            const std::string formula = j.value("formula", std::string());
            const std::string label = j.value("label", std::string());
            if (const auto roll = taleSpireRoll(label, formula)) {
                reply["talespire"] = roll->url; // a dice link for the browser...
                reply["dice"] = roll->dice;     // ...or what the player Symbiote puts in the tray
                reply["name"] = label;
                reply["note"] = roll->note;
            } else { // TaleSpire can't roll it: the app rolls it instead
                j["taleSpire"] = false;
                body = j.dump();
            }
        }
    } catch (const json::exception&) {
        HttpResponse r;
        r.status = 400;
        r.body = "Bad request";
        return r;
    }
    actions.push_back({token, body});
    return jsonResponse(reply.dump());
}

// {"v":"<version>","wait":1500,"party":[{"own":true,"sheet":{...}}, ...],"feed":[...],"view":{...}}, your
// own character first.
std::string liveJson(const PlayerSheetSite& site, const std::string& token) {
    std::string list = "[";
    const auto add = [&list](bool own, const std::string& sheet) {
        if (list.size() > 1) list += ',';
        list += std::string("{\"own\":") + (own ? "true" : "false") + ",\"sheet\":" + sheet + "}";
    };
    for (const auto& m : site.party)
        if (!token.empty() && m.token == token) add(true, m.ownerJson);
    for (const auto& m : site.party)
        if (token.empty() || m.token != token) add(false, m.publicJson);
    list += ']';
    const std::string rest = ",\"party\":" + list + ",\"feed\":" + site.feedJson + ",\"view\":" + site.viewJson + "}";
    const std::string version = std::to_string(std::hash<std::string>{}(rest));
    return "{\"v\":\"" + version + "\",\"wait\":1500,\"appOnline\":true" + rest;
}

} // namespace

HttpResponse handlePlayerSiteRequest(const std::string& request, const std::string& code, const PlayerSheetSite& site,
                                     std::vector<PlayerAction>& actions) {
    HttpResponse r;
    r.body = "Not found";
    std::istringstream in(request);
    std::string method, target;
    in >> method >> target;
    if (const auto q = target.find('?'); q != std::string::npos) target.resize(q);
    if (target == "/j" || target.rfind("/j/", 0) == 0)
        return handleJoinRequest(request, site.inviteJson, static_cast<long long>(std::time(nullptr)), actions);
    // Which page: a player's own link or the shared read-only one.
    std::string token, prefix;
    if (target.rfind("/c/", 0) == 0) {
        token =
            target.substr(3, target.find('/', 3) == std::string::npos ? std::string::npos : target.find('/', 3) - 3);
        const bool known = std::any_of(site.party.begin(), site.party.end(),
                                       [&token](const PartySheet& m) { return !m.token.empty() && m.token == token; });
        if (token.empty() || !known) return r;
        prefix = "/c/" + token;
    } else {
        if (code.empty()) return r;
        prefix = "/" + code;
        if (target != prefix && target.rfind(prefix + "/", 0) != 0) return r;
    }
    const std::string file = target.size() > prefix.size() ? target.substr(prefix.size() + 1) : "";
    if (method == "OPTIONS" && token.empty() && file == "state.json") {
        r.status = 204;
        r.body.clear();
        r.allowAnyOrigin = true;
        return r;
    }
    if (method == "POST" && !token.empty() && file == "action") return playerAction(request, token, actions);
    if (method != "GET") {
        r.status = 405;
        return r;
    }
    if (target == prefix) { // add the slash so relative URLs work
        r.status = 301;
        r.body = prefix + "/";
        return r;
    }
    if (file.empty() || file == "index.html") {
        r.status = 200;
        r.contentType = "text/html; charset=utf-8";
        r.body = playerPageHtml();
    } else if (file == "sw.js") {
        r.status = 200;
        r.contentType = "text/javascript; charset=utf-8";
        r.body = kServiceWorker;
    } else if (file == "live.json") {
        r = jsonResponse(liveJson(site, token));
    } else if (file == "portraits.json") {
        r = jsonResponse(site.portraitsJson ? *site.portraitsJson : std::string("{}"));
    } else if (file == "spells.json" && !token.empty()) {
        r = jsonResponse(site.spellsJson ? *site.spellsJson : std::string("{}"));
    } else if (file == "builder.json" && !token.empty()) {
        r = jsonResponse(site.builderJson ? *site.builderJson : std::string("{}"));
    } else if (file == "levelup.json" && !token.empty()) {
        r = jsonResponse(site.levelUpJson ? *site.levelUpJson : std::string("{\"classes\":[],\"spells\":{}}"));
    } else if (file == "state.json" && token.empty()) {
        r = jsonResponse(site.viewJson);
        r.allowAnyOrigin = true;
    } else if (file == "handout" && !site.handoutPath.empty()) {
        if (auto data = readFile(site.handoutPath)) {
            r.status = 200;
            r.contentType = imageContentType(site.handoutPath);
            r.body = std::move(*data);
        }
    } else if (file.rfind("handout-", 0) == 0) {
        const auto image = site.handoutImages.find(file.substr(8));
        if (image != site.handoutImages.end())
            if (auto data = readFile(image->second)) {
                r.status = 200;
                r.contentType = imageContentType(image->second);
                r.body = std::move(*data);
            }
    }
    return r;
}

// ---- Snapshots --------------------------------------------------------------------------------

namespace fs = std::filesystem;

std::string snapshotFolder(const Character& c) {
    if (c.file.empty()) return "";
    const fs::path characters = fs::u8path(c.file).parent_path();
    return (characters.parent_path() / "Snapshots" / fs::u8path(safeNoteName(c.name))).u8string();
}

bool saveSnapshot(const Character& c, const std::string& label, const std::string& time, std::string* error) {
    const std::string folder = snapshotFolder(c);
    if (folder.empty()) {
        if (error) *error = "save the character first";
        return false;
    }
    const std::string when = time.empty() ? localTimeText("%Y-%m-%d %H:%M") : time;
    std::string stamp = when; // "2026-12-05 21:40" -> "2026-12-05 2140" (no ':' in file names)
    stamp.erase(std::remove(stamp.begin(), stamp.end(), ':'), stamp.end());
    std::string name = safeNoteName(stamp + " " + (label.empty() ? std::string("Snapshot") : label));
    std::error_code ec;
    fs::create_directories(fs::u8path(folder), ec);
    fs::path target = fs::u8path(folder) / fs::u8path(name + ".json");
    for (int n = 2; fs::exists(target, ec) && n < 100; ++n)
        target = fs::u8path(folder) / fs::u8path(name + " (" + std::to_string(n) + ").json");
    json j = json::parse(characterToJson(c));
    j["snapshot"] = {{"time", when}, {"label", label}};
    j.erase("playerChanges");
    return writeFileAtomic(target.u8string(), j.dump(1), error);
}

std::optional<Character> loadSnapshot(const std::string& file) {
    const auto text = readFile(file);
    if (!text) return std::nullopt;
    return characterFromJson(*text);
}

std::vector<CharacterSnapshot> listSnapshots(const Character& c) {
    std::vector<CharacterSnapshot> out;
    const std::string folder = snapshotFolder(c);
    if (folder.empty()) return out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(folder), ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != ".json") continue;
        const auto text = readFile(entry.path().u8string());
        if (!text) continue;
        const json j = json::parse(*text, nullptr, false);
        const auto snap = characterFromJson(*text);
        if (!j.is_object() || !snap) continue;
        CharacterSnapshot s;
        s.file = entry.path().u8string();
        if (j.contains("snapshot") && j["snapshot"].is_object()) {
            s.time = j["snapshot"].value("time", "");
            s.label = j["snapshot"].value("label", "");
        }
        if (s.time.empty()) s.time = entry.path().stem().u8string();
        s.changes = compareCharacters(*snap, c);
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.time > b.time; });
    return out;
}

std::string compareCharacters(const Character& before, const Character& after) {
    json a = json::parse(characterToJson(before)), b = json::parse(characterToJson(after));
    for (const char* key : {"playerChanges", "snapshot", "portrait", "playerToken", "buildDraft"}) {
        a.erase(key);
        b.erase(key);
    }
    std::vector<std::string> keys;
    return describeChanges(a, b, keys);
}

Character restoredFromSnapshot(const Character& current, const Character& snapshot) {
    Character c = snapshot;
    c.name = current.name;
    c.file = current.file;
    c.playerToken = current.playerToken;
    c.pcNote = current.pcNote;
    c.dmNotes = current.dmNotes;
    c.playerChanges = current.playerChanges;
    c.snapshots = current.snapshots;
    return c;
}

} // namespace dnd
