#include "core/player_sheet.h"
#include "core/clock.h"
#include "core/own_background.h"
#include "core/themes.h"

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

using json = nlohmann::json;

namespace {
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
} // namespace

// The page (HTML, CSS and JS) lives in assets/player_page/ and is embedded at build time
// (cmake/embed_player_page.cmake writes player_page_text.cpp).
extern const char* const kPlayerPageChunks[];
extern const unsigned char kPlayerPageIcon[];
extern const unsigned long kPlayerPageIconSize;

namespace {
std::string base64(const std::string& data) {
    static const char* digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string b64;
    b64.reserve((data.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const auto byte = [&data](std::size_t k) { return k < data.size() ? static_cast<unsigned char>(data[k]) : 0u; };
        const unsigned v = (byte(i) << 16) | (byte(i + 1) << 8) | byte(i + 2);
        b64 += digits[(v >> 18) & 63];
        b64 += digits[(v >> 12) & 63];
        b64 += i + 1 < data.size() ? digits[(v >> 6) & 63] : '=';
        b64 += i + 2 < data.size() ? digits[v & 63] : '=';
    }
    return b64;
}
} // namespace

std::string playerPageIconBase64() { return base64(playerPageIcon()); }

std::string playerPageBackgroundsJson() {
    json out = json::object();
    for (const auto& b : backgrounds()) {
        unsigned long size = 0;
        if (const unsigned char* data = backgroundImage(b.id, size))
            out[b.id] = base64(std::string(reinterpret_cast<const char*>(data), size));
    }
    return out.dump();
}

std::string playerPageIcon() {
    return std::string(reinterpret_cast<const char*>(kPlayerPageIcon), kPlayerPageIconSize);
}

std::string playerPageManifest(const std::string& viewJson) {
    const json view = json::parse(viewJson, nullptr, false);
    std::string name = view.is_object() && view.contains("appName") && view["appName"].is_string()
                           ? trim(view["appName"].get<std::string>())
                           : "";
    if (name.empty()) name = "DnD Toolbox";
    // Relative URLs resolve against the manifest's own address, so each link installs as itself.
    return json{
        {"name", name},
        {"short_name", name},
        {"start_url", "./"},
        {"scope", "./"},
        {"display", "standalone"},
        {"background_color", "#101215"},
        {"theme_color", "#101215"},
        {"icons",
         json::array(
             {{{"src", "icon.png"}, {"sizes", "512x512"}, {"type", "image/png"}, {"purpose", "any maskable"}}})}}
        .dump();
}

const char* playerPageHtml() {
    static const std::string page = [] {
        std::string out;
        for (const char* const* chunk = kPlayerPageChunks; *chunk; ++chunk) out += *chunk;
        // The theme library (#424), from the same table the app uses: the CSS rules and the picker's list.
        const auto fill = [&out](const std::string& marker, const std::string& with) {
            const auto at = out.find(marker);
            if (at != std::string::npos) out.replace(at, marker.size(), with);
        };
        fill("/*@themes-css*/", themesCss());
        fill("[/*@themes-json*/]", themesJson());
        fill("[/*@frames-json*/]", framesJson());           // the frame styles (#426)
        fill("[/*@backgrounds-json*/]", backgroundsJson()); // the bundled backgrounds (#427)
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

std::vector<std::string> scoreMethods(const Character& c) {
    std::vector<std::string> out;
    for (const auto& m : c.settings.scoreMethods)
        if (std::find(builderMethods().begin(), builderMethods().end(), m) != builderMethods().end()) out.push_back(m);
    if (!out.empty()) return out;
    if (c.buildRules.empty()) return builderMethods();
    for (const auto& m : builderRules(c)["methods"]) out.push_back(m.get<std::string>());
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
    spell["upcast"] = scaling.upcast; // listed again under each higher slot level (#495)
    spell["higher"] = scaling.higher;
}

} // namespace

std::string portraitsJson(const std::vector<Character>& party) {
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
        out[c.name] = "data:" + type + ";base64," + base64(*data);
    }
    // Players' own background pictures (#428) ride along under "#bg:<id>" (no character name starts with "#"): the
    // LAN server serves them as bg-<id>.jpg and leaves them out of portraits.json; the Worker stores them apart.
    for (const auto& c : party) {
        if (!isOwnBackgroundId(c.lookImage) || c.file.empty()) continue;
        const auto file =
            std::filesystem::u8path(c.file).parent_path() / std::filesystem::u8path(ownBackgroundFile(c.lookImage));
        const auto data = readFile(file.u8string());
        if (data && !data->empty() && data->size() <= kMaxOwnBackgroundBytes) out["#bg:" + c.lookImage] = base64(*data);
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
        {"abilityOther", c.abilityOther},
        {"abilityOverride", c.abilityOverride},
        {"armorClass", c.armorClass},
        {"maxHp", c.maxHp},
        {"maxHpChange", c.maxHpChange},
        {"concentration", c.concentration},
        {"concentrationSaveDc", c.concentrationSaveDc},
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
         [&c, owner] {
             json list = json::array();
             for (const auto& s : c.snapshots) {
                 json e{{"time", s.time}, {"label", s.label}, {"changes", s.changes}};
                 // A level-up snapshot's class parts, for level down on the owner's page.
                 if (owner && !s.before.empty()) e["before"] = json::parse(s.before, nullptr, false);
                 list.push_back(e);
             }
             return list;
         }()},
        {"settings",
         {{"hpType", c.settings.hpType},
          {"coinWeight", c.settings.coinWeight},
          {"encumbrance", c.settings.encumbrance},
          {"multiclassRules", c.settings.multiclassRules},
          {"abilityCap", c.settings.abilityCap},
          {"scoreMethods", scoreMethods(c)}}},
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
    if (!c.origin.empty()) character["origin"] = json::parse(c.origin, nullptr, false);
    character["skills"] = json::object();
    for (const auto& [name, level] : c.skills) character["skills"][name] = level;
    character["halfSkills"] = json::object();
    for (const auto& [name, kind] : c.halfSkills) character["halfSkills"][name] = kind;
    character["classes"] = json::array();
    for (const auto& k : c.classes)
        character["classes"].push_back({{"name", k.name},
                                        {"subclass", k.subclass},
                                        {"level", k.level},
                                        {"hitDie", k.hitDie},
                                        {"hitDiceUsed", k.hitDiceUsed}});
    if (!c.lookTheme.empty() || !c.lookAccent.empty() || !c.lookBackground.empty() || !c.lookFrame.empty() ||
        !c.lookImage.empty()) // as the file has it (#425)
        character["look"] = {{"theme", c.lookTheme},
                             {"accent", c.lookAccent},
                             {"background", c.lookBackground},
                             {"frame", c.lookFrame},
                             {"image", c.lookImage}};
    character["effects"] = effectsJson(c.effects);
    character["companions"] = companionsJson(c.companions);
    character["wildShape"] = c.wildShape ? wildShapeJson(*c.wildShape) : json();
    character["armorClassWithEffects"] = effectiveArmorClass(c);
    character["resources"] = json::array();
    for (const auto& r : c.resources)
        character["resources"].push_back(
            {{"name", r.name}, {"max", r.max}, {"used", r.used}, {"shortRest", r.shortRest}});
    character["attacks"] = json::array();
    for (const auto& a : c.attacks) {
        json attack{{"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}};
        if (reducesDamage(c, a)) attack["reduction"] = true;         // Deflect Missiles: rolled as a reduction (#489)
        if (!a.versatile.empty()) attack["versatile"] = a.versatile; // two-handed damage (#492)
        character["attacks"].push_back(attack);
    }
    // D&D Beyond's other actions by activation, and its "Attacks per Action" (#492).
    if (!c.actions.empty()) {
        character["actions"] = json::array();
        for (const auto& a : c.actions)
            character["actions"].push_back(
                {{"name", a.name}, {"source", a.source}, {"text", a.text}, {"activation", a.activation}});
    }
    if (attacksPerAction(c) > 1) character["attacksPerAction"] = attacksPerAction(c);
    // Worked out from the character (Unarmed Strike...), shown after the attacks, never edited (#490).
    character["derivedAttacks"] = json::array();
    for (const auto& a : derivedAttacks(c))
        character["derivedAttacks"].push_back(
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
        if (const auto it = spellText.find(sp.name); it != spellText.end()) {
            addSpellInfo(spell, it->second);
            spell["range"] = spellRangeWithFeats(c, spell["range"].get<std::string>(), spell["attack"].get<bool>());
        }
        if (!sp.text.empty()) spell["text"] = sp.text; // a homebrew spell's details from D&D Beyond
        if (!sp.ability.empty()) {                     // cast with its own ability (#492)
            spell["ability"] = sp.ability;
            spell["spellAttack"] = spellAttackBonusFor(c, sp);
            spell["spellDc"] = 8 + spellAttackBonusFor(c, sp);
        }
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
                                      {"container", it.container},
                                      {"tags", it.tags},
                                      {"homebrew", it.homebrew},
                                      {"charges", it.charges},
                                      {"chargesUsed", it.chargesUsed},
                                      {"chargesReset", it.chargesReset},
                                      {"chargesNote", it.chargesNote}});
        if (const auto rule = containerRule(it)) // a container: capacity (0 = no limit), weightless contents
            character["items"].back()["box"] = {{"capacity", rule->capacity}, {"weightless", rule->weightless}};
        if (it.effect)
            character["items"].back()["effect"] = effectsJson({*it.effect})[0];
        else if (const auto d = itemData.find(it.name); d != itemData.end()) {
            character["items"].back()["dataEffect"] = effectsJson({d->second.first})[0];
            character["items"].back()["dataNeedsAttunement"] = d->second.second;
        }
    }
    if (!c.descriptions.empty()) { // the species', class' and subclass' write-ups
        character["descriptions"] = json::array();
        for (const auto& [title, text] : c.descriptions)
            character["descriptions"].push_back({{"title", title}, {"text", text}});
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

void notePlayerRefusal(std::vector<PlayerRefusal>& list, const std::string& op, const std::string& reason,
                       long long nowMs) {
    const long long id = list.empty() ? nowMs : std::max(nowMs, list.back().id + 1);
    list.push_back({id, op.substr(0, 32), reason.substr(0, 200)});
    if (list.size() > 5) list.erase(list.begin(), list.end() - 5);
}

std::string playerRefusalsJson(const std::vector<PlayerRefusal>& list, long long nowMs) {
    json out = json::array();
    for (const auto& r : list)
        if (nowMs - r.id < 60000) out.push_back({{"id", r.id}, {"op", r.op}, {"reason", r.reason}});
    return out.dump();
}

std::string rollFeedJson(const std::vector<FeedRoll>& rolls) {
    json out = json::array();
    for (const auto& r : rolls) out.push_back({{"time", r.time}, {"who", r.who}, {"text", r.text}});
    return out.dump();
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
        // Only a picture (a background or a problem report's screenshot) is big (#462).
        if (body.size() > kMaxPlayerActionBytes && op != "lookUpload" && op != "report")
            return jsonResponse(json{{"ok", false}, {"error", "That change is too big."}}.dump());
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
// The campaign a player link belongs to ("" = the open one, also for the shared read-only page).
std::string groupOf(const PlayerSheetSite& site, const std::string& token) {
    for (const auto& m : site.party)
        if (!token.empty() && m.token == token) return m.group;
    return "";
}

std::string liveJson(const PlayerSheetSite& site, const std::string& token) {
    // Only the player's own campaign (#469): a campaign that isn't open has its own party and feed, and no table.
    const std::string group = groupOf(site, token);
    std::string list = "[";
    const auto add = [&list](bool own, const std::string& sheet) {
        if (list.size() > 1) list += ',';
        list += std::string("{\"own\":") + (own ? "true" : "false") + ",\"sheet\":" + sheet + "}";
    };
    for (const auto& m : site.party)
        if (!token.empty() && m.token == token) add(true, m.ownerJson);
    for (const auto& m : site.party)
        if ((token.empty() || m.token != token) && m.group == group) add(false, m.publicJson);
    list += ']';
    const auto feed = site.groupFeeds.find(group);
    const std::string rest = ",\"party\":" + list + ",\"feed\":" +
                             (group.empty()                   ? site.feedJson
                              : feed != site.groupFeeds.end() ? feed->second
                                                              : "[]") +
                             ",\"view\":" + (group.empty() ? site.viewJson : "{}") + "}";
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
    } else if (file == "manifest.json") {
        r.status = 200;
        r.contentType = "application/manifest+json";
        r.body = playerPageManifest(site.viewJson);
    } else if (file == "icon.png") {
        r.status = 200;
        r.contentType = "image/png";
        r.body = playerPageIcon();
    } else if (file.size() > 7 && file.rfind("bg-", 0) == 0 && file.compare(file.size() - 4, 4, ".jpg") == 0) {
        // A bundled sheet background (#427): bg-<id>.jpg.
        const std::string id = file.substr(3, file.size() - 7);
        unsigned long size = 0;
        const unsigned char* data = backgroundImage(id, size);
        if (data) {
            r.status = 200;
            r.contentType = "image/jpeg";
            r.body.assign(reinterpret_cast<const char*>(data), size);
        } else if (isOwnBackgroundId(id) && site.portraitsJson) { // a player's own picture (#428)
            const json j = json::parse(*site.portraitsJson, nullptr, false);
            const auto it = j.is_object() ? j.find("#bg:" + id) : j.end();
            if (it != j.end() && it->is_string())
                if (const auto bytes = base64Decode(it->get<std::string>())) {
                    r.status = 200;
                    r.contentType = "image/jpeg";
                    r.body = *bytes;
                }
        }
    } else if (file == "live.json") {
        r = jsonResponse(liveJson(site, token));
    } else if (file == "portraits.json") {
        std::string portraits = site.portraitsJson ? *site.portraitsJson : std::string("{}");
        if (portraits.find("\"#bg:") != std::string::npos) { // players' own backgrounds (#428) are served apart
            json j = json::parse(portraits, nullptr, false);
            if (j.is_object())
                for (auto it = j.begin(); it != j.end();)
                    it = it.key().rfind("#bg:", 0) == 0 ? j.erase(it) : std::next(it);
            portraits = j.is_object() ? j.dump() : "{}";
        }
        r = jsonResponse(portraits);
    } else if (file == "spells.json" && !token.empty()) {
        r = jsonResponse(site.spellsJson ? *site.spellsJson : std::string("{}"));
    } else if (file == "builder.json" && !token.empty()) {
        r = jsonResponse(site.builderJson ? *site.builderJson : std::string("{}"));
    } else if (file == "levelup.json" && !token.empty()) {
        r = jsonResponse(site.levelUpJson ? *site.levelUpJson : std::string("{\"classes\":[],\"spells\":{}}"));
    } else if (file == "state.json" && token.empty()) {
        r = jsonResponse(site.viewJson);
        r.allowAnyOrigin = true;
    } else if (file == "handout" && !site.handoutPath.empty() && groupOf(site, token).empty()) {
        if (auto data = readFile(site.handoutPath)) {
            r.status = 200;
            r.contentType = imageContentType(site.handoutPath);
            r.body = std::move(*data);
        }
    } else if (file.rfind("handout-", 0) == 0 && groupOf(site, token).empty()) { // the open campaign's only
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

} // namespace dnd
