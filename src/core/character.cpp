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

static std::vector<Companion> companionsFromJson(const nlohmann::json& list);

using nlohmann::json;

const std::vector<SkillInfo>& characterSkills() {
    static const std::vector<SkillInfo> skills = {
        {"Acrobatics", Dex},    {"Animal Handling", Wis}, {"Arcana", Int},   {"Athletics", Str},
        {"Deception", Cha},     {"History", Int},         {"Insight", Wis},  {"Intimidation", Cha},
        {"Investigation", Int}, {"Medicine", Wis},        {"Nature", Int},   {"Perception", Wis},
        {"Performance", Cha},   {"Persuasion", Cha},      {"Religion", Int}, {"Sleight of Hand", Dex},
        {"Stealth", Dex},       {"Survival", Wis},
    };
    return skills;
}

// ---- Derived values ---------------------------------------------------------------------------

int Character::level() const {
    int total = 0;
    for (const auto& c : classes) total += c.level;
    return std::clamp(total, 1, 30);
}

std::string Character::classLine() const {
    std::string out;
    for (const auto& c : classes) {
        if (!out.empty()) out += " / ";
        out += c.name;
        if (!c.subclass.empty()) out += " (" + c.subclass + ")";
        out += " " + std::to_string(c.level);
    }
    return out;
}

int Character::proficiencyBonus() const { return 2 + (level() - 1) / 4; }

int Character::score(Ability a) const {
    const auto i = static_cast<std::size_t>(a);
    int set = 0, bonus = 0;
    const int base = wildShape && i < 3 ? wildShape->physical[i] : abilities[i]; // a beast's STR, DEX, CON
    const auto apply = [&](const CharacterEffect& e) {
        set = std::max(set, e.abilitySet[i]);
        bonus += e.abilityBonus[i];
    };
    for (const auto& e : effects) apply(e);
    for (const auto& item : items)
        if (item.effect && item.equipped && (!item.needsAttunement || item.attuned)) apply(*item.effect);
    return std::clamp(std::max(base + bonus, set), 1, 30);
}

int Character::modifier(Ability a) const {
    const int s = score(a);
    return s >= 10 ? (s - 10) / 2 : -((11 - s) / 2);
}

int Character::saveBonus(Ability a) const {
    return modifier(a) + (saveProficient[static_cast<std::size_t>(a)] ? proficiencyBonus() : 0);
}

int Character::skillLevel(const std::string& skill) const {
    for (const auto& [name, level] : skills)
        if (name == skill) return level;
    return 0;
}

int Character::skillBonus(const std::string& skill) const {
    Ability ability = Str;
    for (const auto& s : characterSkills())
        if (skill == s.name) ability = s.ability;
    const int level = skillLevel(skill);
    const int prof = level >= 2        ? proficiencyBonus() * 2
                     : level == 1      ? proficiencyBonus()
                     : jackOfAllTrades ? proficiencyBonus() / 2
                                       : 0;
    return modifier(ability) + prof;
}

int Character::initiative() const {
    return initiativeOverride ? *initiativeOverride : modifier(Dex) + (jackOfAllTrades ? proficiencyBonus() / 2 : 0);
}

int Character::passivePerception() const {
    return passivePerceptionOverride ? *passivePerceptionOverride : 10 + skillBonus("Perception");
}

int Character::spellAttackBonus() const {
    for (std::size_t i = 0; i < kAbilityKeys.size(); ++i)
        if (spellcastingAbility == kAbilityKeys[i]) return proficiencyBonus() + modifier(static_cast<Ability>(i));
    return proficiencyBonus();
}

int Character::spellSaveDc() const { return 8 + spellAttackBonus(); }

std::string rollKind(const std::string& label) {
    const std::string l = toLower(label);
    if (l.find("damage") != std::string::npos || l.find("(critical)") != std::string::npos ||
        l.find("sneak attack") != std::string::npos)
        return "damage";
    if (l.find("attack") != std::string::npos || l.find("to hit") != std::string::npos) return "attack";
    if (l.find("save") != std::string::npos || l.find("saving throw") != std::string::npos) return "save";
    if (l.find("check") != std::string::npos || l.find("initiative") != std::string::npos) return "check";
    for (const auto& s : characterSkills())
        if (l.rfind(toLower(s.name), 0) == 0) return "check";
    static const char* const abilities[] = {"strength",     "dexterity", "constitution",
                                            "intelligence", "wisdom",    "charisma"};
    for (const char* a : abilities)
        if (l.rfind(a, 0) == 0) return "check";
    return "other";
}

Activation activationOf(const std::string& text) {
    std::string t = text;
    for (char& ch : t) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    static const std::pair<const char*, Activation> patterns[] = {
        {"bonus action", Activation::BonusAction}, {"as a reaction", Activation::Reaction},
        {"your reaction", Activation::Reaction},   {"use a reaction", Activation::Reaction},
        {"1 reaction", Activation::Reaction},      {"as an action", Activation::Action},
        {"use an action", Activation::Action},     {"use your action", Activation::Action},
        {"magic action", Activation::Action},      {"1 action", Activation::Action},
        {"take an action", Activation::Action},    {"utilize action", Activation::Action}};
    std::size_t best = std::string::npos;
    Activation found = Activation::None;
    for (const auto& [pattern, kind] : patterns) {
        const auto at = t.find(pattern);
        // "bonus action" also contains "action": the earliest match wins, ties go to the longer one.
        if (at != std::string::npos && (best == std::string::npos || at < best)) {
            best = at;
            found = kind;
        }
    }
    return found;
}

bool isWebPortrait(const std::string& portrait) {
    return portrait.rfind("http://", 0) == 0 || portrait.rfind("https://", 0) == 0;
}

std::string portraitFileFor(const std::string& name, const std::string& url) {
    std::string path = url.substr(0, url.find_first_of("?#"));
    path = path.substr(path.find_last_of('/') + 1);
    std::string ext = path.find('.') == std::string::npos ? "" : toLower(path.substr(path.rfind('.')));
    if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".gif" && ext != ".bmp") ext = ".jpeg";
    std::string file;
    for (const char ch : name)
        file += std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_' ? ch : '_';
    if (file.empty()) file = "portrait";
    return "portraits/" + file + ext;
}

std::string portraitDownloadUrl(const std::string& url) {
    const auto q = url.find('?');
    if (q == std::string::npos) return url;
    std::string kept;
    std::size_t start = q + 1;
    while (start <= url.size()) {
        const auto amp = std::min(url.find('&', start), url.size());
        const std::string param = url.substr(start, amp - start);
        if (!param.empty() && param.rfind("auto=", 0) != 0) kept += (kept.empty() ? "" : "&") + param;
        start = amp + 1;
    }
    return url.substr(0, q) + (kept.empty() ? "" : "?" + kept);
}

std::string portraitPath(const Character& c) {
    if (c.portrait.empty() || isWebPortrait(c.portrait)) return "";
    const std::filesystem::path p = std::filesystem::u8path(c.portrait);
    if (p.is_absolute() || c.file.empty()) return c.portrait;
    return (std::filesystem::u8path(c.file).parent_path() / p).u8string();
}

FeatureGroup featureGroup(const Character& c, const CharacterFeature& f) {
    std::string source = f.source, lower;
    for (char ch : source) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (lower.empty()) return FeatureGroup::Other;
    const auto startsWith = [&lower](const std::string& name) {
        std::string n;
        for (char ch : name) n += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return !n.empty() && lower.rfind(n, 0) == 0;
    };
    if (lower == "feat" || lower.rfind("feat", 0) == 0 || lower.find(" feat") != std::string::npos)
        return FeatureGroup::Feat;
    for (const auto& k : c.classes)
        if (startsWith(k.name) || startsWith(k.subclass)) return FeatureGroup::Class;
    if (startsWith(c.species) || lower.find("species") != std::string::npos || lower.find("race") != std::string::npos)
        return FeatureGroup::Species;
    if (startsWith(c.background) || lower.find("background") != std::string::npos) return FeatureGroup::Background;
    return FeatureGroup::Other;
}

bool spendSpellSlot(Character& c, int level) {
    if (level < 1 || level > 9) return false;
    const auto i = static_cast<std::size_t>(level - 1);
    if (c.slotsUsed[i] < c.slotsMax[i]) {
        ++c.slotsUsed[i];
        return true;
    }
    if (c.pactSlots > 0 && c.pactLevel >= level && c.pactUsed < c.pactSlots) {
        ++c.pactUsed;
        return true;
    }
    return false;
}

void shortRest(Character& c) {
    PartyMember m = toPartyMember(c);
    m.shortRest();
    applyPartyMember(c, m);
    for (auto& sp : c.spells)
        if (sp.shortRest) sp.used = 0;
    c.effects.erase(
        std::remove_if(c.effects.begin(), c.effects.end(), [](const CharacterEffect& e) { return e.until == "short"; }),
        c.effects.end());
    passTime(c, 600); // a short rest is an hour
}

const CharacterResource* spellResource(const Character& c, const CharacterSpell& spell) {
    if (spell.resource.empty()) return nullptr;
    for (const auto& r : c.resources)
        if (r.name == spell.resource) return &r;
    return nullptr;
}

int spellUsesLeft(const Character& c, const CharacterSpell& spell) {
    if (spell.uses > 0) return std::max(0, spell.uses - spell.used);
    if (const CharacterResource* r = spellResource(c, spell)) return std::max(0, r->max - r->used);
    return -1;
}

bool castWithoutSlot(Character& c, std::size_t index) {
    if (index >= c.spells.size()) return false;
    auto& spell = c.spells[index];
    if (spellUsesLeft(c, spell) == 0) return false;
    if (spell.uses > 0) {
        ++spell.used;
    } else if (spellResource(c, spell)) {
        for (auto& r : c.resources)
            if (r.name == spell.resource) {
                ++r.used;
                break;
            }
    }
    return true;
}

int xpForLevel(int level) {
    static constexpr std::array<int, 20> kXp = {0,      300,    900,    2700,   6500,   14000,  23000,
                                                34000,  48000,  64000,  85000,  100000, 120000, 140000,
                                                165000, 195000, 225000, 265000, 305000, 355000};
    if (level < 1) return 0;
    return level > 20 ? -1 : kXp[static_cast<std::size_t>(level - 1)];
}

int levelForXp(int xp) {
    int level = 1;
    while (level < 20 && xp >= xpForLevel(level + 1)) ++level;
    return level;
}

int exhaustionD20Penalty(const Character& c) { return c.edition == 2024 ? 2 * c.exhaustion : 0; }

std::optional<CharacterEffect> conditionEffect(const std::string& condition, int edition) {
    CharacterEffect e;
    e.name = condition;
    e.source = "Condition";
    const std::string n = toLower(condition);
    if (n == "blinded") {
        e.disadvantage = "attacks";
        e.notes = "Attack rolls against you have advantage.";
    } else if (n == "frightened" || n == "poisoned") {
        e.disadvantage = "attacks, checks";
    } else if (n == "grappled") {
        e.speedPercent = 0;
    } else if (n == "invisible") {
        e.advantage = "attacks";
        e.notes = "Attack rolls against you have disadvantage.";
    } else if (n == "paralyzed" || n == "unconscious" || n == "petrified" || (n == "stunned" && edition != 2024)) {
        e.speedPercent = 0;
        e.notes = "You automatically fail Strength and Dexterity saves; attack rolls against you have advantage.";
        if (n == "petrified") e.resist = "all damage";
    } else if (n == "stunned") {
        e.notes = "You automatically fail Strength and Dexterity saves; attack rolls against you have advantage.";
    } else if (n == "prone") {
        e.disadvantage = "attacks";
    } else if (n == "restrained") {
        e.speedPercent = 0;
        e.disadvantage = "attacks, dex saves";
    } else if (n.rfind("exhaustion ", 0) == 0 && edition != 2024) { // speed is in currentSpeed
        const int level = std::atoi(n.c_str() + 11);
        if (level < 1) return std::nullopt;
        e.disadvantage = level >= 3 ? "attacks, saves, checks" : "checks";
    } else {
        return std::nullopt;
    }
    return e;
}

std::vector<CharacterEffect> allEffects(const Character& c) {
    std::vector<CharacterEffect> out = c.effects;
    for (const auto& item : c.items)
        if (item.effect && item.equipped && (!item.needsAttunement || item.attuned)) {
            out.push_back(*item.effect);
            if (out.back().name.empty()) out.back().name = item.name;
        }
    for (const auto& condition : c.conditions)
        if (auto e = conditionEffect(condition, c.edition)) out.push_back(std::move(*e));
    if (c.exhaustion > 0)
        if (auto e = conditionEffect("Exhaustion " + std::to_string(std::min(c.exhaustion, 3)), c.edition))
            out.push_back(std::move(*e));
    return out;
}

int currentSpeed(const Character& c) {
    int speed = c.wildShape ? std::atoi(c.wildShape->speed.c_str()) : c.speed, percent = 100;
    for (const auto& e : allEffects(c)) {
        speed += e.speed;
        percent = percent * e.speedPercent / 100;
    }
    speed = std::max(0, speed * percent / 100);
    if (c.exhaustion <= 0) return speed;
    if (c.edition == 2024) return std::max(0, speed - 5 * c.exhaustion);
    return c.exhaustion >= 5 ? 0 : c.exhaustion >= 2 ? speed / 2 : speed;
}

int effectiveArmorClass(const Character& c) {
    int ac = c.wildShape ? c.wildShape->armorClass : c.armorClass;
    for (const auto& e : allEffects(c)) ac += e.ac;
    return ac;
}

namespace {
// Whether a list of roll kinds ("attacks, dex saves") covers this roll: its kind ("saves"), or
// the ability's ("dex saves").
bool coversRoll(const std::string& list, const std::string& kind, const std::string& ability) {
    if (list.empty()) return false;
    const std::string l = toLower(list);
    std::size_t start = 0;
    while (start <= l.size()) {
        const auto comma = std::min(l.find(',', start), l.size());
        const std::string item = trim(l.substr(start, comma - start));
        const std::string withAbility = ability.empty() ? std::string() : (ability + ' ').append(kind); // "dex saves"
        if (item == kind || item == kind.substr(0, kind.size() - 1) || (!withAbility.empty() && item == withAbility))
            return true;
        start = comma + 1;
    }
    return false;
}
} // namespace

std::string withEffects(const Character& c, const std::string& label, const std::string& formula) {
    const std::vector<CharacterEffect> effects = allEffects(c);
    if (effects.empty()) return formula;
    static const char* kFull[] = {"strength", "dexterity", "constitution", "intelligence", "wisdom", "charisma"};
    static const char* kShort[] = {"str", "dex", "con", "int", "wis", "cha"};
    std::string l = toLower(label);
    for (const char* tail : {" (advantage)", " (disadvantage)"}) // the page's labels say how it was rolled
        if (const auto at = l.rfind(tail); at != std::string::npos && at + std::strlen(tail) == l.size()) l.erase(at);
    std::string kind, ability;
    const bool d20 = formula.find("d20") != std::string::npos;
    const auto ends = [&l](const std::string& tail) {
        return l.size() >= tail.size() && l.compare(l.size() - tail.size(), tail.size(), tail) == 0;
    };
    if (d20 && (ends("attack") || l.find("attack ") != std::string::npos))
        kind = "attacks";
    else if (d20 && (ends(" save") || ends(" saving throw") || l.rfind("concentration", 0) == 0))
        kind = "saves"; // a death save too; a concentration save is a CON save
    else if (d20 && l.find("initiative") == std::string::npos)
        kind = "checks"; // an ability or skill check
    else if (!d20)
        for (const auto& a : c.attacks)
            if (!a.name.empty() && l.rfind(toLower(a.name), 0) == 0) kind = "damage";
    if (kind.empty()) return formula;
    for (int i = 0; i < 6; ++i)
        if (l.rfind(kFull[i], 0) == 0 || l.rfind(std::string(kShort[i]) + " ", 0) == 0) ability = kShort[i];
    if (l.rfind("concentration", 0) == 0) ability = "con";
    std::string out = formula;
    int advantage = 0, disadvantage = 0;
    for (const auto& e : effects) {
        const std::string& term = kind == "attacks"  ? e.attack
                                  : kind == "saves"  ? e.save
                                  : kind == "checks" ? e.check
                                                     : e.damage;
        const std::string t = trim(term);
        if (!t.empty()) out += (t[0] == '+' || t[0] == '-') ? t : "+" + t;
        if (kind != "damage") {
            advantage += coversRoll(e.advantage, kind, ability) ? 1 : 0;
            disadvantage += coversRoll(e.disadvantage, kind, ability) ? 1 : 0;
        }
    }
    // Advantage and disadvantage cancel out, the roller's own choice included (Shift or Ctrl, or the page's mode).
    if (out.rfind("2d20kh1", 0) == 0) ++advantage;
    if (out.rfind("2d20kl1", 0) == 0) ++disadvantage;
    const std::size_t dieLength = out.rfind("1d20", 0) == 0 ? 4 : out.rfind("2d20k", 0) == 0 ? 7 : 0;
    if (dieLength > 0)
        out = ((advantage > 0) == (disadvantage > 0) ? "1d20"
               : advantage > 0                       ? "2d20kh1"
                                                     : "2d20kl1") +
              out.substr(dieLength);
    return out;
}

std::vector<std::string> tickEffects(std::vector<CharacterEffect>& effects, int rounds) {
    std::vector<std::string> ended;
    if (rounds <= 0) return ended;
    for (std::size_t i = 0; i < effects.size();) {
        CharacterEffect& e = effects[i];
        if (e.rounds <= 0) { // not counted
            ++i;
            continue;
        }
        e.rounds -= rounds;
        if (e.rounds > 0) {
            ++i;
            continue;
        }
        ended.push_back(e.name);
        effects.erase(effects.begin() + static_cast<std::ptrdiff_t>(i));
    }
    return ended;
}

std::vector<std::string> passTime(Character& c, int rounds) {
    auto ended = tickEffects(c.effects, rounds);
    // A concentration spell that ran out ends the concentration too.
    if (!c.concentration.empty() && std::find(ended.begin(), ended.end(), c.concentration) != ended.end())
        endConcentration(c);
    return ended;
}

void endConcentration(Character& c) {
    const std::string spell = c.concentration;
    c.concentration.clear();
    if (spell.empty()) return;
    c.effects.erase(std::remove_if(c.effects.begin(), c.effects.end(),
                                   [&spell](const CharacterEffect& e) { return e.concentration && e.name == spell; }),
                    c.effects.end());
}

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

int damageCharacter(Character& c, int amount) {
    amount = std::max(0, amount);
    const int absorbed = std::min(c.tempHp, amount);
    c.tempHp -= absorbed;
    amount -= absorbed;
    if (c.wildShape && c.wildShape->ownHp && amount > 0) {
        const int toForm = std::min(c.wildShape->hp, amount);
        c.wildShape->hp -= toForm;
        amount -= toForm;
        if (c.wildShape->hp <= 0) c.wildShape.reset(); // back to normal form; the rest carries over
    }
    const int before = c.hp;
    c.hp = std::max(0, c.hp - amount);
    return before - c.hp;
}

std::vector<std::string> characterDefenses(const Character& c, int which) {
    std::vector<std::string> out = which == 0 ? c.resistances : which == 1 ? c.immunities : c.vulnerabilities;
    if (which != 0) return out;
    const auto addFrom = [&out](const std::string& list) {
        std::size_t start = 0;
        while (start < list.size()) {
            const auto comma = list.find(',', start);
            std::string v = trim(list.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
            if (!v.empty()) {
                v[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(v[0])));
                if (std::none_of(out.begin(), out.end(),
                                 [&v](const std::string& o) { return toLower(o) == toLower(v); }))
                    out.push_back(v);
            }
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
    };
    for (const auto& e : c.effects) addFrom(e.resist);
    for (const auto& item : c.items)
        if (item.effect && item.equipped && (!item.needsAttunement || item.attuned)) addFrom(item.effect->resist);
    return out;
}

std::vector<std::string> saveNotesFor(const Character& c, int ability) {
    static const char* const full[] = {"strength", "dexterity", "constitution", "intelligence", "wisdom", "charisma"};
    static const char* const abbr[] = {"str", "dex", "con", "int", "wis", "cha"};
    const auto names = [](const std::string& lower, int i) {
        const std::string a = abbr[i];
        if (lower.find(full[i]) != std::string::npos) return true;
        for (std::size_t at = lower.find(a); at != std::string::npos; at = lower.find(a, at + 1)) {
            const bool before = at == 0 || !std::isalpha(static_cast<unsigned char>(lower[at - 1]));
            const bool after =
                at + a.size() >= lower.size() || !std::isalpha(static_cast<unsigned char>(lower[at + a.size()]));
            if (before && after) return true;
        }
        return false;
    };
    std::vector<std::string> out;
    if (ability < 0 || ability > 5) return out;
    for (const auto& note : c.saveNotes) {
        const std::string l = toLower(note);
        bool any = false;
        for (int i = 0; i < 6; ++i) any = any || names(l, i);
        if (!any || names(l, ability)) out.push_back(note);
    }
    return out;
}

int damageAfterDefenses(const Character& c, int amount, const std::string& type, std::string* note) {
    if (note) note->clear();
    const std::string t = toLower(trim(type));
    if (t.empty() || amount <= 0) return amount;
    // "Fire", "all damage", "nonmagical bludgeoning" (the DM knows whether the attack was magical).
    const auto has = [&t](const std::vector<std::string>& list) {
        return std::any_of(list.begin(), list.end(), [&t](const std::string& v) {
            const std::string l = toLower(v);
            return l == t || l == "all damage" || l == "all" ||
                   (l.size() > t.size() && l.compare(l.size() - t.size(), t.size(), t) == 0 &&
                    l[l.size() - t.size() - 1] == ' ');
        });
    };
    if (has(characterDefenses(c, 1))) {
        if (note) *note = "immune";
        return 0;
    }
    int out = amount;
    const bool resisted = has(characterDefenses(c, 0)), vulnerable = has(characterDefenses(c, 2));
    if (resisted) out /= 2;
    if (vulnerable) out *= 2;
    if (note)
        *note = resisted && vulnerable ? "resisted and vulnerable"
                : resisted             ? "resisted"
                : vulnerable           ? "vulnerable"
                                       : "";
    return out;
}

int healCharacter(Character& c, int amount) {
    amount = std::max(0, amount);
    if (c.wildShape && c.wildShape->ownHp) {
        c.wildShape->hp = std::min(c.wildShape->maxHp, c.wildShape->hp + amount);
        return 0;
    }
    const int before = c.hp;
    c.hp = std::min(c.currentMaxHp(), c.hp + amount);
    if (c.hp > 0) c.deathSaveSuccesses = c.deathSaveFailures = 0;
    return c.hp - before;
}

bool startWildShape(Character& c, WildShape form) {
    for (auto& r : c.resources)
        if (toLower(r.name) == "wild shape") {
            if (r.used >= r.max) return false;
            ++r.used;
            break;
        }
    int druid = 0;
    for (const auto& k : c.classes)
        if (toLower(k.name) == "druid") druid += k.level;
    form.ownHp = c.edition != 2024;
    form.hp = std::clamp(form.hp, 1, form.maxHp);
    if (!form.ownHp) c.tempHp = std::max(c.tempHp, druid); // 2024: temp HP equal to the Druid level
    c.wildShape = std::move(form);
    return true;
}

void endWildShape(Character& c) { c.wildShape.reset(); }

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
                                     field("notes", 500)});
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

namespace {
// The ammunition word for a weapon: "bolt" for crossbows, "arrow" for bows... ("" = not known).
std::string ammunitionWord(const std::string& weapon) {
    if (containsIgnoreCase(weapon, "crossbow")) return "bolt";
    if (containsIgnoreCase(weapon, "bow")) return "arrow";
    if (containsIgnoreCase(weapon, "blowgun")) return "needle";
    if (containsIgnoreCase(weapon, "sling") || containsIgnoreCase(weapon, "pistol") ||
        containsIgnoreCase(weapon, "musket") || containsIgnoreCase(weapon, "rifle"))
        return "bullet";
    return "";
}
} // namespace

CoinSplit splitCoins(const std::array<int, 5>& coins, int people) {
    CoinSplit out;
    for (std::size_t i = 0; i < 5; ++i) {
        const int total = std::max(0, coins[i]);
        out.share[i] = people > 0 ? total / people : 0;
        out.remainder[i] = people > 0 ? total % people : total;
    }
    return out;
}

SlotRecovery slotRecovery(const Character& c) {
    SlotRecovery out;
    static const std::pair<const char*, const char*> kFeatures[] = {{"Arcane Recovery", "Wizard"},
                                                                    {"Natural Recovery", "Druid"}};
    for (const auto& [feature, cls] : kFeatures) {
        const bool has = std::any_of(c.features.begin(), c.features.end(),
                                     [&](const CharacterFeature& f) { return containsIgnoreCase(f.name, feature); });
        if (!has) continue;
        for (const auto& k : c.classes)
            if (equalsIgnoreCase(k.name, cls)) out.budget = (k.level + 1) / 2;
        if (out.budget == 0) continue;
        out.feature = feature;
        for (std::size_t i = 0; i < c.resources.size(); ++i)
            if (containsIgnoreCase(c.resources[i].name, feature)) out.resource = static_cast<int>(i);
        if (out.resource >= 0 && c.resources[static_cast<std::size_t>(out.resource)].used >=
                                     c.resources[static_cast<std::size_t>(out.resource)].max)
            out.budget = 0; // already used since the last long rest
        return out;
    }
    return out;
}

bool recoverSlots(Character& c, const std::vector<int>& levels) {
    const SlotRecovery rule = slotRecovery(c);
    if (!rule.available() || levels.empty()) return false;
    std::array<int, 9> used = c.slotsUsed;
    int total = 0;
    for (const int level : levels) {
        if (level < 1 || level > rule.maxLevel) return false;
        auto& u = used[static_cast<std::size_t>(level - 1)];
        if (u <= 0) return false;
        --u;
        total += level;
    }
    if (total > rule.budget) return false;
    c.slotsUsed = used;
    if (rule.resource >= 0) ++c.resources[static_cast<std::size_t>(rule.resource)].used;
    return true;
}

std::string critFormula(const std::string& formula, bool doubleDice) {
    static const std::regex dice(R"((\d*)d(\d+))");
    std::string out;
    auto it = std::sregex_iterator(formula.begin(), formula.end(), dice);
    std::size_t last = 0;
    for (; it != std::sregex_iterator(); ++it) {
        const auto& m = *it;
        const int count = m[1].length() ? std::atoi(m[1].str().c_str()) : 1;
        const int faces = std::atoi(m[2].str().c_str());
        out += formula.substr(last, static_cast<std::size_t>(m.position()) - last);
        const std::string die = std::to_string(count) + "d" + std::to_string(faces);
        out += doubleDice ? std::to_string(count * 2) + "d" + std::to_string(faces)
                          : std::to_string(count * faces) + "+" + die;
        last = static_cast<std::size_t>(m.position() + m.length());
    }
    return out + formula.substr(last);
}

bool critDue(const std::vector<std::string>& rollsNewestFirst, const std::string& name) {
    for (const auto& r : rollsNewestFirst) {
        if (r.rfind(name + " attack", 0) == 0) return naturalD20(r) == 20;
        if (r.rfind(name + " damage", 0) == 0 || r.rfind(name + ":", 0) == 0) return false;
        if (r.find(" attack") != std::string::npos) return false; // another attack since
    }
    return false;
}

int naturalD20(const std::string& rollText) {
    static const std::regex d20(R"(\b\d*d20(?:k[hl]1)?\s*\[([^\]]*)\])");
    std::smatch m;
    if (!std::regex_search(rollText, m, d20)) return 0;
    std::vector<int> kept;
    const std::string dice = m[1].str();
    std::size_t start = 0;
    while (start <= dice.size()) {
        const auto comma = std::min(dice.find(',', start), dice.size());
        const std::string part = trim(dice.substr(start, comma - start));
        if (!part.empty() && std::isdigit(static_cast<unsigned char>(part[0]))) kept.push_back(std::atoi(part.c_str()));
        start = comma + 1;
    }
    return kept.size() == 1 && (kept[0] == 20 || kept[0] == 1) ? kept[0] : 0;
}

std::vector<std::string> partyRecap(const std::vector<Character>& party,
                                    const std::map<std::string, int>& levelsAtStart,
                                    const std::vector<std::string>& events, const std::vector<std::string>& rolls) {
    std::vector<std::string> out;
    for (const auto& c : party) {
        std::string state = "HP " + std::to_string(c.hp) + "/" + std::to_string(c.currentMaxHp());
        if (c.tempHp > 0) state += " (+" + std::to_string(c.tempHp) + " temp)";
        if (c.hp == 0) state += ", down";
        for (const auto& condition : c.conditions) state += ", " + condition;
        if (c.exhaustion > 0) state += ", exhaustion " + std::to_string(c.exhaustion);
        out.push_back("- **" + c.name + "** (level " + std::to_string(c.level()) + "): " + state);
        if (const auto it = levelsAtStart.find(c.name); it != levelsAtStart.end() && c.level() > it->second)
            out.push_back("    - Gained " + std::string(c.level() - it->second == 1 ? "a level" : "levels") + " (" +
                          std::to_string(it->second) + " → " + std::to_string(c.level()) + ")");
        const std::string prefix = c.name + " ";
        for (const auto& e : events)
            if (e.rfind(prefix, 0) == 0) out.push_back("    - " + e.substr(prefix.size()));
        int twenties = 0, ones = 0, best = 0;
        std::string bestWhat;
        const std::string mine = c.name + ": ";
        for (const auto& r : rolls) {
            if (r.rfind(mine, 0) != 0) continue;
            const int nat = naturalD20(r);
            twenties += nat == 20;
            ones += nat == 1;
            const auto damage = r.find(" damage:");
            const auto eq = r.rfind("= ");
            if (damage == std::string::npos || eq == std::string::npos) continue;
            const int total = std::atoi(r.c_str() + eq + 2);
            if (total > best) {
                best = total;
                bestWhat = r.substr(mine.size(), damage - mine.size());
            }
        }
        if (twenties || ones)
            out.push_back("    - Natural 20s: " + std::to_string(twenties) + ", natural 1s: " + std::to_string(ones));
        if (best > 0) out.push_back("    - Biggest hit: " + std::to_string(best) + " damage (" + bestWhat + ")");
    }
    return out;
}

bool usesAmmunition(const CharacterAttack& a) {
    return containsIgnoreCase(a.notes, "ammunition") || !ammunitionWord(a.name).empty();
}

int ammunitionFor(const Character& c, const CharacterAttack& a) {
    if (!usesAmmunition(a)) return -1;
    const std::string word = ammunitionWord(a.name);
    int first = -1;
    for (std::size_t i = 0; i < c.items.size(); ++i) {
        const auto& item = c.items[i];
        const bool match =
            word.empty() ? containsIgnoreCase(item.name, "ammunition") || containsIgnoreCase(item.name, "arrow") ||
                               containsIgnoreCase(item.name, "bolt") || containsIgnoreCase(item.name, "bullet")
                         : containsIgnoreCase(item.name, word);
        if (!match || item.name == a.name) continue;
        if (item.quantity > 0) return static_cast<int>(i);
        if (first < 0) first = static_cast<int>(i);
    }
    return first;
}

std::string exhaustionEffects(const Character& c) {
    const int n = std::clamp(c.exhaustion, 0, 6);
    if (n == 0) return "";
    if (n == 6) return "Exhaustion 6: death.";
    if (c.edition == 2024)
        return "Exhaustion " + std::to_string(n) + ": -" + std::to_string(2 * n) + " to d20 tests, speed -" +
               std::to_string(5 * n) + " ft. A long rest removes one level.";
    static const char* const kLevels[] = {"Disadvantage on ability checks", "Speed halved",
                                          "Disadvantage on attack rolls and saving throws", "Hit point maximum halved",
                                          "Speed reduced to 0"};
    std::string text = "Exhaustion " + std::to_string(n) + ":";
    for (int i = 0; i < n; ++i) text += std::string("\n- ") + kLevels[i];
    return text + "\nA long rest removes one level.";
}

bool checkConcentration(Character& c) {
    if (c.concentration.empty()) return false;
    static const char* const kEnds[] = {"Incapacitated", "Paralyzed", "Petrified", "Stunned", "Unconscious"};
    bool ends = c.hp <= 0;
    for (const auto& name : c.conditions)
        for (const char* e : kEnds) ends |= name == e;
    if (ends) endConcentration(c);
    return ends;
}

void setMaxHpChange(Character& c, int change) {
    const int before = c.currentMaxHp();
    c.maxHpChange = std::clamp(change, -9999, 9999);
    const int after = c.currentMaxHp();
    if (after > before) c.hp += after - before;
    c.hp = std::clamp(c.hp, 0, after);
}

void longRest(Character& c, bool allHitDice) {
    PartyMember m = toPartyMember(c);
    m.longRest();
    applyPartyMember(c, m);
    c.maxHpChange = 0;
    c.exhaustion = std::max(0, c.exhaustion - 1);
    c.hp = c.maxHp;
    c.tempHp = 0;
    c.deathSaveSuccesses = c.deathSaveFailures = 0;
    for (auto& sp : c.spells) sp.used = 0;
    c.effects.erase(
        std::remove_if(c.effects.begin(), c.effects.end(), [](const CharacterEffect& e) { return !e.until.empty(); }),
        c.effects.end());
    passTime(c, 4800); // eight hours
    c.wildShape.reset();
    for (auto& k : c.classes) k.hitDiceUsed = allHitDice ? 0 : std::max(0, k.hitDiceUsed - std::max(1, k.level / 2));
}

bool characterHasSheet(const Character& c) {
    if (!c.ddbId.empty() || !c.skills.empty() || !c.attacks.empty() || !c.species.empty()) return true;
    return std::any_of(c.abilities.begin(), c.abilities.end(), [](int a) { return a != 10; });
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
    j["saveProficiencies"] = saves;
    nlohmann::ordered_json skills = nlohmann::ordered_json::object();
    for (const auto& [name, level] : c.skills) skills[name] = level;
    j["skills"] = skills;
    j["jackOfAllTrades"] = c.jackOfAllTrades;
    j["armorProficiencies"] = c.armorProficiencies;
    j["weaponProficiencies"] = c.weaponProficiencies;
    j["toolProficiencies"] = c.toolProficiencies;
    j["languages"] = c.languages;
    j["senses"] = c.senses;
    if (!c.resistances.empty()) j["resistances"] = c.resistances;
    if (!c.immunities.empty()) j["immunities"] = c.immunities;
    if (!c.vulnerabilities.empty()) j["vulnerabilities"] = c.vulnerabilities;
    if (!c.saveNotes.empty()) j["saveNotes"] = c.saveNotes;

    j["armorClass"] = c.armorClass;
    j["maxHp"] = c.maxHp;
    if (c.maxHpChange != 0) j["maxHpChange"] = c.maxHpChange;
    if (!c.concentration.empty()) j["concentration"] = c.concentration;
    if (c.exhaustion > 0) j["exhaustion"] = c.exhaustion;
    if (c.trackAmmo) j["trackAmmo"] = true;
    if (!c.diceColor.empty()) j["diceColor"] = c.diceColor;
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
    for (const auto& a : c.attacks)
        attacks.push_back(
            {{"name", a.name}, {"toHit", a.toHit}, {"damage", a.damage}, {"range", a.range}, {"notes", a.notes}});
    j["attacks"] = attacks;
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
        if (i.effect) items.back()["effect"] = effectsJson({*i.effect})[0];
    }
    j["items"] = items;
    if (!c.infusions.empty()) {
        nlohmann::ordered_json inf = nlohmann::ordered_json::array();
        for (const auto& x : c.infusions) inf.push_back({{"name", x.name}, {"item", x.item}});
        j["infusions"] = inf;
    }
    if (!c.masteries.empty()) j["masteries"] = c.masteries;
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
    std::vector<std::string> saves;
    read(j, "saveProficiencies", saves);
    for (std::size_t i = 0; i < 6; ++i)
        c.saveProficient[i] = std::find(saves.begin(), saves.end(), kAbilityKeys[i]) != saves.end();
    if (j.contains("skills") && j["skills"].is_object())
        for (const auto& [name, level] : j["skills"].items())
            if (level.is_number_integer() && level.get<int>() > 0)
                c.skills.emplace_back(name, std::min(2, level.get<int>()));
    read(j, "jackOfAllTrades", c.jackOfAllTrades);
    read(j, "armorProficiencies", c.armorProficiencies);
    read(j, "weaponProficiencies", c.weaponProficiencies);
    read(j, "toolProficiencies", c.toolProficiencies);
    read(j, "languages", c.languages);
    read(j, "senses", c.senses);
    read(j, "resistances", c.resistances);
    read(j, "immunities", c.immunities);
    read(j, "vulnerabilities", c.vulnerabilities);
    read(j, "saveNotes", c.saveNotes);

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
    read(j, "exhaustion", c.exhaustion);
    read(j, "trackAmmo", c.trackAmmo);
    read(j, "diceColor", c.diceColor);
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
            c.attacks.push_back(ca);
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
            if (i.contains("effect"))
                if (auto e = effectsFromJson(json::array({i["effect"]})); !e.empty()) ci.effect = e[0];
            c.items.push_back(ci);
        }
    read(j, "masteries", c.masteries);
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

// ---- Party members --------------------------------------------------------------------------

namespace {
// The class as PC notes write it: "Warlock, The Fathomless" or "Fighter (3), Wizard (2)".
std::string partyClassText(const Character& c) {
    if (c.classes.size() == 1)
        return c.classes[0].name + (c.classes[0].subclass.empty() ? "" : ", " + c.classes[0].subclass);
    std::string out;
    for (const auto& k : c.classes) {
        if (!out.empty()) out += ", ";
        out += k.name + (k.subclass.empty() ? "" : ", " + k.subclass) + " (" + std::to_string(k.level) + ")";
    }
    return out;
}
} // namespace

PartyMember toPartyMember(const Character& c) {
    PartyMember m;
    m.name = c.name;
    m.player = c.player;
    m.className = partyClassText(c);
    m.level = c.level();
    m.armorClass = c.armorClass;
    m.maxHp = c.maxHp;
    m.initiativeModifier = c.initiative();
    m.passivePerception = c.passivePerception();
    m.pcNote = c.pcNote;
    m.slotsMax = c.slotsMax;
    m.slotsUsed = c.slotsUsed;
    m.pactSlots = c.pactSlots;
    m.pactLevel = c.pactLevel;
    m.pactUsed = c.pactUsed;
    for (const auto& r : c.resources) m.resources.push_back({r.name, r.max, r.used, r.shortRest});
    m.spellList = c.spellList;
    m.file = c.file;
    return m;
}

namespace {
int hitDieFor(const std::string& className) {
    std::string n = className;
    for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (n == "barbarian") return 12;
    if (n == "fighter" || n == "paladin" || n == "ranger") return 10;
    if (n == "sorcerer" || n == "wizard") return 6;
    return 8;
}

// "Warlock, The Fathomless (4)" / "Fighter (3), Wizard (2)" / "Wizard" -> classes.
std::vector<CharacterClass> classesFromLine(const std::string& line, int totalLevel) {
    std::vector<CharacterClass> out;
    std::string rest = line;
    // Split on '/' or on "), " between classes.
    std::vector<std::string> parts;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= rest.size(); ++i) {
        const bool end = i == rest.size();
        if (end || rest[i] == '/' || (rest[i] == ',' && i > 0 && rest[i - 1] == ')')) {
            parts.push_back(rest.substr(start, i - start));
            start = i + 1;
        }
    }
    for (std::string p : parts) {
        const auto trim = [](const std::string& s) {
            const auto b = s.find_first_not_of(" \t");
            const auto e = s.find_last_not_of(" \t");
            return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
        };
        p = trim(p);
        if (p.empty()) continue;
        CharacterClass k;
        k.level = 0;
        if (const auto open = p.rfind('('); open != std::string::npos && p.back() == ')') {
            const std::string inner = p.substr(open + 1, p.size() - open - 2);
            if (!inner.empty() && std::all_of(inner.begin(), inner.end(), ::isdigit)) {
                k.level = std::stoi(inner);
                p = trim(p.substr(0, open));
            }
        }
        if (const auto comma = p.find(','); comma != std::string::npos) {
            k.subclass = trim(p.substr(comma + 1));
            p = trim(p.substr(0, comma));
        }
        k.name = p;
        k.hitDie = hitDieFor(p);
        out.push_back(k);
    }
    if (out.size() == 1 && out[0].level == 0) out[0].level = totalLevel;
    for (auto& k : out) k.level = std::clamp(k.level, 1, 20);
    return out;
}
} // namespace

void applyPartyMember(Character& c, const PartyMember& m) {
    c.name = m.name;
    c.player = m.player;
    if (m.className != partyClassText(c) || m.level != c.level()) {
        auto classes = classesFromLine(m.className, m.level);
        if (classes.size() == 1) classes[0].level = std::clamp(m.level, 1, 20);
        // Keep hit dice and hit die sizes of classes that are still there.
        for (auto& k : classes)
            for (const auto& old : c.classes)
                if (old.name == k.name) {
                    k.hitDie = old.hitDie;
                    k.hitDiceUsed = std::min(old.hitDiceUsed, k.level);
                    if (k.subclass.empty()) k.subclass = old.subclass;
                }
        c.classes = classes;
    }
    c.armorClass = m.armorClass;
    if (c.hp == c.maxHp || c.hp > m.maxHp) c.hp = m.maxHp; // keep damage taken unless it no longer fits
    c.maxHp = m.maxHp;
    if (m.initiativeModifier != c.initiative()) c.initiativeOverride = m.initiativeModifier;
    if (m.passivePerception != c.passivePerception()) c.passivePerceptionOverride = m.passivePerception;
    c.pcNote = m.pcNote;
    c.slotsMax = m.slotsMax;
    c.slotsUsed = m.slotsUsed;
    c.pactSlots = m.pactSlots;
    c.pactLevel = m.pactLevel;
    c.pactUsed = m.pactUsed;
    c.resources.clear();
    for (const auto& r : m.resources) c.resources.push_back({r.name, r.max, r.used, r.shortRest});
    c.spellList = m.spellList;
}

Character characterFromPartyMember(const PartyMember& m) {
    Character c;
    c.classes.clear();
    applyPartyMember(c, m);
    c.hp = c.maxHp;
    c.initiativeOverride = m.initiativeModifier;
    c.passivePerceptionOverride = m.passivePerception;
    return c;
}

// ---- PC note summary ------------------------------------------------------------------------

namespace {
constexpr const char* kSheetHeading = "## Sheet (DnD Toolbox)";

std::string signedNumber(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

std::string sheetSection(const Character& c) {
    std::string s = std::string(kSheetHeading) + "\n\n";
    s += "*Written by DnD Toolbox from the character sheet; changes here are replaced.*\n\n";
    s += "**" + (c.classLine().empty() ? std::string("Level ") + std::to_string(c.level()) : c.classLine()) + "**";
    if (!c.species.empty()) s += " · " + c.species;
    if (!c.background.empty()) s += " · " + c.background;
    s += "\n\n";
    s += "AC " + std::to_string(c.armorClass) + " · HP " + std::to_string(c.maxHp) + " · Speed " +
         std::to_string(c.speed) + " ft. · Initiative " + signedNumber(c.initiative()) + " · Passive Perception " +
         std::to_string(c.passivePerception()) + " · Proficiency " + signedNumber(c.proficiencyBonus()) + "\n\n";
    s += "| STR | DEX | CON | INT | WIS | CHA |\n| --- | --- | --- | --- | --- | --- |\n|";
    for (std::size_t i = 0; i < 6; ++i)
        s += " " + std::to_string(c.abilities[i]) + " (" + signedNumber(c.modifier(static_cast<Ability>(i))) + ") |";
    s += "\n";
    std::string saves;
    for (std::size_t i = 0; i < 6; ++i)
        if (c.saveProficient[i]) {
            std::string key = kAbilityKeys[i];
            key[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(key[0])));
            saves += (saves.empty() ? "" : ", ") + key + " " + signedNumber(c.saveBonus(static_cast<Ability>(i)));
        }
    if (!saves.empty()) s += "\n**Saves:** " + saves + "\n";
    std::string skills;
    for (const auto& info : characterSkills())
        if (c.skillLevel(info.name) > 0)
            skills +=
                (skills.empty() ? "" : ", ") + std::string(info.name) + " " + signedNumber(c.skillBonus(info.name));
    if (!skills.empty()) s += "\n**Skills:** " + skills + "\n";
    if (!c.attacks.empty()) {
        s += "\n**Attacks:**\n";
        for (const auto& a : c.attacks) {
            s += "- " + a.name;
            if (!a.toHit.empty()) s += ": " + a.toHit;
            if (!a.damage.empty()) s += ", " + a.damage;
            s += "\n";
        }
    }
    return s;
}
} // namespace

std::string newPcNoteText(const std::string& filledTemplate, const Character& c) {
    std::string text = filledTemplate;
    if (text.empty()) text = "---\ntags:\n  - pc\n---\n# " + c.name + "\n";
    // Make sure the note carries the tag the app finds PC notes by.
    if (text.find("\n  - pc\n") == std::string::npos && text.find("tags: pc") == std::string::npos &&
        text.find("[pc") == std::string::npos) {
        if (text.rfind("---\n", 0) == 0 && text.find("\ntags:\n") != std::string::npos)
            text.insert(text.find("\ntags:\n") + 7, "  - pc\n");
        else if (text.rfind("---\n", 0) == 0)
            text.insert(4, "tags:\n  - pc\n");
        else
            text = "---\ntags:\n  - pc\n---\n" + text;
    }
    return pcNoteWithSummary(text, c);
}

std::string pcNoteWithSummary(const std::string& noteText, const Character& c) {
    Note note = Note::parse(noteText);
    note.set("level", c.level());
    if (!c.classLine().empty()) note.set("class", c.classLine());
    note.set("ac", c.armorClass);
    note.set("max-hp", c.maxHp);
    for (std::size_t i = 0; i < 6; ++i) note.set(kAbilityKeys[i], c.abilities[i]);

    std::string body = note.body;
    const std::string section = sheetSection(c);
    const auto at = body.find(kSheetHeading);
    if (at != std::string::npos && (at == 0 || body[at - 1] == '\n')) {
        // Replace up to the next heading of the same or higher level.
        std::size_t end = body.size();
        for (std::size_t pos = body.find('\n', at); pos != std::string::npos; pos = body.find('\n', pos + 1)) {
            if (body.compare(pos + 1, 3, "## ") == 0 || body.compare(pos + 1, 2, "# ") == 0) {
                end = pos + 1;
                break;
            }
        }
        const bool more = end < body.size();
        body = body.substr(0, at) + section + (more ? "\n" : "") + body.substr(end);
    } else {
        while (!body.empty() && (body.back() == '\n' || body.back() == ' ')) body.pop_back();
        body += (body.empty() ? "" : "\n\n") + section;
    }
    note.body = body;
    return note.serialize();
}

std::string casterKind(const std::string& className) {
    const std::string n = toLower(trim(className));
    if (n == "cleric" || n == "druid" || n == "paladin" || n == "artificer") return "prepared";
    if (n == "bard" || n == "sorcerer" || n == "warlock" || n == "ranger") return "known";
    if (n == "wizard") return "spellbook";
    return "";
}

std::string spellCasterKind(const Character& c, const CharacterSpell& spell) {
    if (!spell.source.empty()) {
        const std::string kind = casterKind(spell.source);
        if (!kind.empty()) return kind;
    }
    return c.classes.size() == 1 ? casterKind(c.classes.front().name) : "";
}

int preparedSpellCount(const std::string& className, int classLevel, int abilityModifier) {
    const std::string n = toLower(trim(className));
    int levelPart = classLevel;
    if (n == "paladin")
        levelPart = classLevel / 2;
    else if (n == "artificer")
        levelPart = (classLevel + 1) / 2;
    return std::max(1, levelPart + abilityModifier);
}

int featureResource(const Character& c, const CharacterFeature& feature) {
    const std::string n = toLower(trim(feature.name));
    if (n.size() < 3) return -1;
    for (std::size_t i = 0; i < c.resources.size(); ++i) {
        const std::string m = toLower(trim(c.resources[i].name));
        if (m.empty()) continue;
        if (m == n || (m.size() >= 4 && (n.rfind(m, 0) == 0 || m.rfind(n, 0) == 0))) return static_cast<int>(i);
    }
    return -1;
}

std::string featureSummary(const std::string& text) {
    std::string plain;
    bool space = false;
    std::size_t lineStart = 0;
    while (lineStart <= text.size()) {
        std::size_t end = text.find('\n', lineStart);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim(text.substr(lineStart, end - lineStart));
        lineStart = end + 1;
        if (!line.empty() && line.front() == '|') continue; // a table row
        for (const char ch : line + " ") {
            if (std::strchr("*_#>`", ch) != nullptr) continue;
            if (std::isspace(static_cast<unsigned char>(ch)) != 0) {
                space = !plain.empty();
                continue;
            }
            if (space) plain += ' ';
            space = false;
            plain += ch;
        }
        if (end == text.size()) break;
    }
    // The first sentence end after 20 characters.
    for (std::size_t i = 20; i < plain.size(); ++i)
        if (std::strchr(".!?", plain[i]) != nullptr && (i + 1 == plain.size() || plain[i + 1] == ' ')) {
            plain.resize(i + 1);
            break;
        }
    if (plain.size() > 160) {
        plain.resize(157);
        plain += "...";
    }
    return plain;
}

int spellEdition(const Character& c, const CharacterSpell& spell) {
    return spell.edition == 2014 || spell.edition == 2024 ? spell.edition : c.edition;
}

std::map<std::string, std::string> sheetRules(const Character& c) {
    static const char* names[] = {"Strength", "Dexterity", "Constitution", "Intelligence", "Wisdom", "Charisma"};
    static const char* abbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    static const char* uses[] = {
        "Physical power: melee attacks and damage, Athletics, carrying and lifting.",
        "Agility and reflexes: AC without heavy armor, initiative, ranged and finesse attacks, Acrobatics, Sleight of "
        "Hand and Stealth.",
        "Health and stamina: hit points per level and concentration saves.",
        "Reasoning and memory: Arcana, History, Investigation, Nature and Religion; spellcasting for some classes.",
        "Perception and insight: Animal Handling, Insight, Medicine, Perception and Survival; spellcasting for some "
        "classes.",
        "Force of personality: Deception, Intimidation, Performance and Persuasion; spellcasting for some classes."};
    const auto sign = [](int n) { return (n >= 0 ? "+" : "") + std::to_string(n); };
    const int pb = c.proficiencyBonus();
    std::map<std::string, std::string> out;
    const int ac = effectiveArmorClass(c);
    out["Armor Class"] = "**Armor Class " + std::to_string(ac) + "**" +
                         (ac != c.armorClass ? " (" + std::to_string(c.armorClass) + " without effects)" : "") +
                         "\n\nHow hard you are to hit: an attack hits when its roll equals or beats your AC. Armor, a "
                         "shield, your DEX modifier and magic set it.";
    out["Initiative"] = "**Initiative " + sign(c.initiative()) + "**" +
                        (c.initiativeOverride ? std::string() : " (DEX " + sign(c.modifier(Dex)) + ")") +
                        "\n\nAt the start of combat everyone rolls a d20 plus initiative; turns go from highest to "
                        "lowest. A DEX check.";
    const int speed = currentSpeed(c);
    out["Speed"] = "**Speed " + std::to_string(speed) + " ft.**" +
                   (speed != c.speed ? " (" + std::to_string(c.speed) + " ft. normally)" : "") +
                   "\n\nHow far you can move on your turn. You can split it around your action; difficult terrain "
                   "costs double, and the Dash action doubles it for the turn.";
    out["Proficiency Bonus"] = "**Proficiency bonus " + sign(pb) + "** at level " + std::to_string(c.level()) +
                               "\n\nAdded to attacks with weapons you're proficient with, your spell attacks and save "
                               "DC, and the checks and saves you're proficient in (twice with expertise). It grows "
                               "with your total level: +2 at 1, +3 at 5, +4 at 9, +5 at 13, +6 at 17.";
    out["Passive Perception"] = "**Passive Perception " + std::to_string(c.passivePerception()) +
                                "** (10 + Perception " + sign(c.skillBonus("Perception")) + ")" +
                                "\n\nWhat you notice without looking: the DM compares it with a hidden creature's "
                                "Stealth or a trap's DC. Passive Insight " +
                                std::to_string(10 + c.skillBonus("Insight")) + ", Passive Investigation " +
                                std::to_string(10 + c.skillBonus("Investigation")) + ".";
    out["Hit Points"] = "**Hit points " + std::to_string(c.hp) + " / " + std::to_string(c.currentMaxHp()) + "**" +
                        (c.tempHp > 0 ? ", " + std::to_string(c.tempHp) + " temporary" : std::string()) +
                        "\n\nDamage takes temporary hit points first, then hit points. At 0 you fall unconscious and "
                        "make death saving throws (a d20 each turn: 10 or more succeeds; three successes stabilize "
                        "you, three failures and you die). Healing brings you back up.";
    out["Inspiration"] =
        "**Heroic Inspiration**\n\nThe DM awards it for great play. " +
        std::string(c.edition == 2024 ? "Spend it to reroll any die you just rolled (keep the new roll)."
                                      : "Spend it for advantage on one attack, save or ability check.") +
        " You either have it or you don't.";
    out["Exhaustion"] = "**Exhaustion " + std::to_string(c.exhaustion) + "**" +
                        (c.exhaustion > 0 ? "\n\n" + exhaustionEffects(c) : std::string()) +
                        "\n\nA long rest removes one level; level 6 is death.";
    for (int i = 0; i < 6; ++i) {
        const auto a = static_cast<Ability>(i);
        const int mod = c.modifier(a);
        out[std::string("Ability:") + abbr[i]] = std::string("**") + names[i] + " " + std::to_string(c.score(a)) +
                                                 " (" + sign(mod) + ")**\n\n" + uses[i] +
                                                 " The modifier is (score - 10) / 2, rounded down.";
        const bool prof = c.saveProficient[static_cast<std::size_t>(i)];
        out[std::string("Save:") + abbr[i]] = std::string("**") + names[i] + " saving throw " + sign(c.saveBonus(a)) +
                                              "** (" + abbr[i] + " " + sign(mod) +
                                              (prof ? ", proficient " + sign(pb) : std::string()) +
                                              ")\n\nRolled to resist an effect: a d20 plus this, "
                                              "against the effect's DC.";
    }
    for (const auto& sk : characterSkills()) {
        const int level = c.skillLevel(sk.name);
        const int i = static_cast<int>(sk.ability);
        out[std::string("Skill:") + sk.name] =
            std::string("**") + sk.name + " " + sign(c.skillBonus(sk.name)) + "** (" + abbr[i] + " " +
            sign(c.modifier(sk.ability)) +
            (level == 2   ? ", expertise " + sign(pb * 2)
             : level == 1 ? ", proficient " + sign(pb)
                          : std::string()) +
            ")\n\n" + (names[i][0] == 'I' ? "An " : "A ") + names[i] +
            " check: a d20 plus this, against a DC the DM sets (10 easy, 15 medium, 20 hard).";
    }
    return out;
}

bool changeCoins(std::array<int, 5>& coins, int index, int amount, std::string* note) {
    static const int value[5] = {1, 10, 50, 100, 1000}; // in cp
    static const char* const names[5] = {"cp", "sp", "ep", "gp", "pp"};
    if (index < 0 || index > 4) return false;
    const auto k = static_cast<std::size_t>(index);
    if (note) note->clear();
    if (amount >= 0) {
        coins[k] = std::min(99999999, coins[k] + amount);
        return true;
    }
    int need = -amount;
    long long total = 0;
    for (std::size_t i = 0; i < 5; ++i) total += static_cast<long long>(coins[i]) * value[i];
    if (total < static_cast<long long>(need) * value[k]) return false;
    auto wallet = coins;
    std::vector<std::string> notes;
    const int own = std::min(wallet[k], need);
    wallet[k] -= own;
    need -= own;
    // Break larger coins, the smallest first, into this coin.
    for (std::size_t j = k + 1; j < 5 && need > 0; ++j) {
        const int per = value[j] / value[k];
        const int broken = std::min(wallet[j], (need + per - 1) / per);
        if (broken == 0) continue;
        wallet[j] -= broken;
        wallet[k] += broken * per - need;
        notes.push_back("broke " + std::to_string(broken) + " " + names[j] + " into " + std::to_string(broken * per) +
                        " " + names[k]);
        need = 0;
        if (wallet[k] < 0) { // not enough of this larger coin: take what it gave and keep going
            need = -wallet[k];
            wallet[k] = 0;
        }
    }
    // Then pay with smaller coins, the largest first.
    long long rest = static_cast<long long>(need) * value[k];
    for (std::size_t j = k; j-- > 0 && rest > 0;) {
        const long long use = std::min<long long>(wallet[j], rest / value[j]);
        if (use == 0) continue;
        wallet[j] -= static_cast<int>(use);
        rest -= use * value[j];
        notes.push_back("paid with " + std::to_string(use) + " " + names[j]);
    }
    if (rest > 0) return false;
    coins = wallet;
    if (note)
        for (const auto& n : notes) *note += (note->empty() ? "" : ", ") + n;
    return true;
}

SpellScaling spellScaling(const std::string& text) {
    SpellScaling s;
    static const std::regex perSlot(R"(increases? by (\d+d\d+)[^.]*?for (?:each|every) (?:spell )?slot level above)",
                                    std::regex::icase);
    std::smatch m;
    if (std::regex_search(text, m, perSlot)) s.perSlot = m[1].str();
    static const std::regex cantrip(R"(when you reach (?:5th level|levels? 5)|reach 5th level)", std::regex::icase);
    s.cantrip = std::regex_search(text, cantrip);
    return s;
}

std::string scaledSpellDice(const std::string& dice, const SpellScaling& scaling, int spellLevel, int castLevel,
                            int characterLevel) {
    static const std::regex first(R"((\d+)d(\d+))");
    std::smatch m;
    if (dice.empty() || !std::regex_search(dice, m, first)) return dice;
    const int count = std::stoi(m[1].str()), faces = std::stoi(m[2].str());
    int extra = 0;
    if (spellLevel == 0 && scaling.cantrip) {
        const int tier = 1 + (characterLevel >= 5) + (characterLevel >= 11) + (characterLevel >= 17);
        extra = count * (tier - 1);
    } else if (spellLevel > 0 && castLevel > spellLevel && !scaling.perSlot.empty()) {
        std::smatch p;
        if (std::regex_search(scaling.perSlot, p, first) && std::stoi(p[2].str()) == faces)
            extra = std::stoi(p[1].str()) * (castLevel - spellLevel);
        else if (std::regex_search(scaling.perSlot, p, first)) // another die: added as its own term
            return dice + "+" + std::to_string(std::stoi(p[1].str()) * (castLevel - spellLevel)) + "d" + p[2].str();
    }
    if (extra == 0) return dice;
    return m.prefix().str() + std::to_string(count + extra) + "d" + std::to_string(faces) + m.suffix().str();
}

std::pair<int, int> infusionLimits(const Character& c) {
    int level = 0;
    for (const auto& k : c.classes)
        if (toLower(k.name) == "artificer") level = k.level;
    if (level < 2) return {0, 0};
    const int step = level >= 18 ? 4 : level >= 14 ? 3 : level >= 10 ? 2 : level >= 6 ? 1 : 0;
    return {4 + 2 * step, 2 + step};
}

namespace {
// The 2024 Player's Handbook weapons and their mastery properties.
const std::vector<std::pair<const char*, const char*>>& masteryTable() {
    static const std::vector<std::pair<const char*, const char*>> table = {{"Club", "Slow"},
                                                                           {"Dagger", "Nick"},
                                                                           {"Greatclub", "Push"},
                                                                           {"Handaxe", "Vex"},
                                                                           {"Javelin", "Slow"},
                                                                           {"Light Hammer", "Nick"},
                                                                           {"Mace", "Sap"},
                                                                           {"Quarterstaff", "Topple"},
                                                                           {"Sickle", "Nick"},
                                                                           {"Spear", "Sap"},
                                                                           {"Dart", "Vex"},
                                                                           {"Light Crossbow", "Slow"},
                                                                           {"Shortbow", "Vex"},
                                                                           {"Sling", "Slow"},
                                                                           {"Battleaxe", "Topple"},
                                                                           {"Flail", "Sap"},
                                                                           {"Glaive", "Graze"},
                                                                           {"Greataxe", "Cleave"},
                                                                           {"Greatsword", "Graze"},
                                                                           {"Halberd", "Cleave"},
                                                                           {"Lance", "Topple"},
                                                                           {"Longsword", "Sap"},
                                                                           {"Maul", "Topple"},
                                                                           {"Morningstar", "Sap"},
                                                                           {"Pike", "Push"},
                                                                           {"Rapier", "Vex"},
                                                                           {"Scimitar", "Nick"},
                                                                           {"Shortsword", "Vex"},
                                                                           {"Trident", "Topple"},
                                                                           {"Warhammer", "Push"},
                                                                           {"War Pick", "Sap"},
                                                                           {"Whip", "Slow"},
                                                                           {"Blowgun", "Vex"},
                                                                           {"Hand Crossbow", "Vex"},
                                                                           {"Heavy Crossbow", "Push"},
                                                                           {"Longbow", "Slow"},
                                                                           {"Musket", "Slow"},
                                                                           {"Pistol", "Vex"}};
    return table;
}
bool hasWord(const std::string& text, const std::string& word) {
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
        const bool before = at == 0 || !std::isalpha(static_cast<unsigned char>(text[at - 1]));
        const std::size_t end = at + word.size();
        const bool after = end >= text.size() || !std::isalpha(static_cast<unsigned char>(text[end]));
        if (before && after) return true;
    }
    return false;
}
} // namespace

std::string weaponMasteryProperty(const std::string& weapon) {
    const std::string l = toLower(trim(weapon));
    for (const auto& [name, property] : masteryTable())
        if (toLower(name) == l) return property;
    return "";
}

std::string masteryRule(const std::string& property) {
    static const std::map<std::string, std::string> rules = {
        {"Cleave", "Hit a creature with a melee attack: make an attack roll against a second creature within 5 feet "
                   "of it and within your reach. On a hit it takes the weapon's damage, without your ability modifier "
                   "unless that's negative. Once per turn."},
        {"Graze", "Miss a creature: it takes damage equal to the ability modifier you used for the attack (the "
                  "weapon's damage type)."},
        {"Nick", "The extra attack from the Light property is part of the Attack action instead of a Bonus Action. "
                 "Once per turn."},
        {"Push", "Hit a creature: push it up to 10 feet straight away from you if it's Large or smaller."},
        {"Sap", "Hit a creature: it has Disadvantage on its next attack roll before the start of your next turn."},
        {"Slow", "Hit and deal damage: the creature's Speed drops by 10 feet until the start of your next turn (not "
                 "more than 10 feet from several hits)."},
        {"Topple", "Hit a creature: it makes a Constitution save (DC 8 + the attack's ability modifier + your "
                   "Proficiency Bonus) or has the Prone condition."},
        {"Vex", "Hit and deal damage: you have Advantage on your next attack roll against that creature before the "
                "end of your next turn."}};
    const auto it = rules.find(property);
    return it == rules.end() ? "" : it->second;
}

int masteryLimit(const Character& c) {
    if (c.edition != 2024) return 0;
    int total = 0;
    for (const auto& k : c.classes) {
        const std::string n = toLower(k.name);
        if (n == "fighter")
            total += k.level >= 16 ? 6 : k.level >= 10 ? 5 : k.level >= 4 ? 4 : 3;
        else if (n == "barbarian")
            total += k.level >= 10 ? 4 : k.level >= 4 ? 3 : 2;
        else if (n == "paladin" || n == "ranger" || n == "rogue")
            total += 2;
    }
    return total;
}

std::string attackWeapon(const std::string& attackName) {
    std::string l = toLower(attackName);
    // D&D Beyond's "Crossbow, Light" -> "light crossbow".
    if (const auto comma = l.find(','); comma != std::string::npos)
        l += " " + trim(l.substr(comma + 1)) + " " + trim(l.substr(0, comma));
    std::string best;
    for (const auto& entry : masteryTable()) {
        const std::string name = entry.first;
        if (name.size() > best.size() && hasWord(l, toLower(name))) best = name;
    }
    return best;
}

std::string attackMastery(const Character& c, const CharacterAttack& attack) {
    if (c.edition != 2024 || c.masteries.empty()) return "";
    const std::string weapon = attackWeapon(attack.name);
    if (weapon.empty()) return "";
    for (const auto& m : c.masteries)
        if (toLower(trim(m)) == toLower(weapon)) return weaponMasteryProperty(weapon);
    return "";
}

std::optional<ContainerRule> containerRule(const CharacterItem& item) {
    if (item.capacity > 0 || item.weightless) return ContainerRule{item.capacity, item.weightless};
    static const std::vector<std::pair<const char*, ContainerRule>> table = {{"backpack", {30, false}},
                                                                             {"bag of holding", {500, true}},
                                                                             {"handy haversack", {120, true}},
                                                                             {"heward's handy haversack", {120, true}},
                                                                             {"portable hole", {0, true}},
                                                                             {"pouch", {6, false}},
                                                                             {"sack", {30, false}},
                                                                             {"chest", {300, false}},
                                                                             {"basket", {40, false}},
                                                                             {"barrel", {0, false}},
                                                                             {"saddlebags", {0, false}},
                                                                             {"bag of holding (2024)", {500, true}}};
    const std::string n = toLower(trim(item.name));
    for (const auto& [name, rule] : table)
        if (n == name) return rule;
    return std::nullopt;
}

namespace {
const CharacterItem* findContainer(const Character& c, const std::string& name) {
    if (name.empty()) return nullptr;
    for (const auto& it : c.items)
        if (it.name == name && containerRule(it)) return &it;
    return nullptr;
}
// Whether an item's weight is carried: no container up its chain weighs its contents as nothing.
bool weightCounts(const Character& c, const CharacterItem& item) {
    const CharacterItem* at = &item;
    for (int depth = 0; depth < 8; ++depth) {
        const CharacterItem* box = findContainer(c, at->container);
        if (box == nullptr || box == at) return true;
        if (containerRule(*box)->weightless) return false;
        at = box;
    }
    return true;
}
} // namespace

double carriedWeight(const Character& c) {
    double total = 0;
    for (const auto& it : c.items)
        if (weightCounts(c, it)) total += it.weight * it.quantity;
    if (c.settings.coinWeight) {
        int coins = 0;
        for (int n : c.coins) coins += n;
        total += coins / 50.0;
    }
    return total;
}

int encumbranceMode(const Character& c, bool campaignOn) {
    const std::string& e = c.settings.encumbrance;
    if (e == "off") return 0;
    if (e == "variant") return 2;
    if (e == "on") return 1;
    return campaignOn ? 1 : 0;
}

std::vector<std::string> multiclassRequirements(const std::string& className) {
    static const std::map<std::string, std::vector<std::string>> table = {
        {"artificer", {"int"}},     {"barbarian", {"str"}},   {"bard", {"cha"}},        {"cleric", {"wis"}},
        {"druid", {"wis"}},         {"fighter", {"str|dex"}}, {"monk", {"dex", "wis"}}, {"paladin", {"str", "cha"}},
        {"ranger", {"dex", "wis"}}, {"rogue", {"dex"}},       {"sorcerer", {"cha"}},    {"warlock", {"cha"}},
        {"wizard", {"int"}}};
    const auto it = table.find(toLower(trim(className)));
    return it == table.end() ? std::vector<std::string>{} : it->second;
}

bool meetsMulticlassRequirements(const Character& c, const std::string& className) {
    for (const auto& need : multiclassRequirements(className)) {
        bool ok = false;
        for (std::size_t start = 0; start <= need.size();) {
            std::size_t end = need.find('|', start);
            if (end == std::string::npos) end = need.size();
            const std::string key = need.substr(start, end - start);
            for (std::size_t a = 0; a < kAbilityKeys.size(); ++a)
                if (key == kAbilityKeys[a] && c.abilities[a] >= 13) ok = true;
            start = end + 1;
        }
        if (!ok) return false;
    }
    return true;
}

double containerContentsWeight(const Character& c, const std::string& container) {
    double total = 0;
    std::vector<std::string> open{container};
    for (int depth = 0; depth < 8 && !open.empty(); ++depth) {
        std::vector<std::string> next;
        for (const auto& name : open)
            for (const auto& it : c.items) {
                if (it.container != name || it.name == name) continue;
                total += it.weight * it.quantity;
                if (const auto rule = containerRule(it); rule && !rule->weightless) next.push_back(it.name);
            }
        open = std::move(next);
    }
    return total;
}

int containerItemCount(const Character& c, const std::string& container) {
    int n = 0;
    for (const auto& it : c.items)
        if (it.container == container && it.name != container) ++n;
    return n;
}

bool canPutInContainer(const Character& c, std::size_t item, const std::string& container) {
    if (item >= c.items.size()) return false;
    if (container.empty()) return true;
    const CharacterItem* box = findContainer(c, container);
    if (box == nullptr || box == &c.items[item]) return false;
    // No loops: the target mustn't be inside the item being moved.
    const CharacterItem* at = box;
    for (int depth = 0; depth < 8 && at != nullptr; ++depth) {
        if (at->container == c.items[item].name) return false;
        at = findContainer(c, at->container);
    }
    return true;
}

void renameContainer(Character& c, const std::string& oldName, const std::string& newName) {
    if (oldName.empty() || oldName == newName) return;
    if (std::any_of(c.items.begin(), c.items.end(), [&](const CharacterItem& it) { return it.name == oldName; }))
        return; // another item (a second Backpack) still has the name
    for (auto& it : c.items)
        if (it.container == oldName) it.container = newName;
}

const std::vector<std::pair<const char*, std::string CharacterDetails::*>>& CharacterDetails::fields() {
    static const std::vector<std::pair<const char*, std::string CharacterDetails::*>> list = {
        {"gender", &CharacterDetails::gender},
        {"eyes", &CharacterDetails::eyes},
        {"size", &CharacterDetails::size},
        {"height", &CharacterDetails::height},
        {"faith", &CharacterDetails::faith},
        {"hair", &CharacterDetails::hair},
        {"skin", &CharacterDetails::skin},
        {"age", &CharacterDetails::age},
        {"weight", &CharacterDetails::weight},
        {"traits", &CharacterDetails::traits},
        {"ideals", &CharacterDetails::ideals},
        {"bonds", &CharacterDetails::bonds},
        {"flaws", &CharacterDetails::flaws},
        {"appearance", &CharacterDetails::appearance},
        {"organizations", &CharacterDetails::organizations},
        {"allies", &CharacterDetails::allies},
        {"enemies", &CharacterDetails::enemies},
        {"backstory", &CharacterDetails::backstory}};
    return list;
}

bool CharacterDetails::empty() const {
    for (const auto& field : fields())
        if (!(this->*field.second).empty()) return false;
    return true;
}

} // namespace dnd
