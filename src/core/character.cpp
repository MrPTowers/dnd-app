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
    const bool beast = wildShape && i < 3;
    if (!beast && abilityOverride[i] > 0) return std::clamp(abilityOverride[i], 1, 30);
    for (const auto& e : effects) apply(e);
    for (const auto& item : items)
        if (item.effect && item.equipped && (!item.needsAttunement || item.attuned)) apply(*item.effect);
    return std::clamp(std::max(base + (beast ? 0 : abilityOther[i]) + bonus, set), 1, 30);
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
    const int level = skillLevel(skill), half = skillHalf(skill);
    const int prof = level >= 2   ? proficiencyBonus() * 2
                     : level == 1 ? proficiencyBonus()
                     : half == 2  ? (proficiencyBonus() + 1) / 2
                     : half == 1  ? proficiencyBonus() / 2
                                  : 0;
    return modifier(ability) + prof;
}

int Character::skillHalf(const std::string& skill) const {
    if (skillLevel(skill) > 0) return 0;
    int half = jackOfAllTrades ? 1 : 0;
    for (const auto& [name, kind] : halfSkills)
        if (name == skill) half = std::max(half, kind);
    return half;
}

int Character::initiative() const {
    return initiativeOverride
               ? *initiativeOverride
               : modifier(Dex) + (jackOfAllTrades ? proficiencyBonus() / 2 : 0) + featInitiativeBonus(*this);
}

int Character::passivePerception() const {
    return passivePerceptionOverride ? *passivePerceptionOverride
                                     : 10 + skillBonus("Perception") + featPassiveBonus(*this);
}

int Character::passiveInvestigation() const { return 10 + skillBonus("Investigation") + featPassiveBonus(*this); }

int Character::spellAttackBonus() const {
    for (std::size_t i = 0; i < kAbilityKeys.size(); ++i)
        if (spellcastingAbility == kAbilityKeys[i]) return proficiencyBonus() + modifier(static_cast<Ability>(i));
    return proficiencyBonus();
}

int Character::spellSaveDc() const { return 8 + spellAttackBonus(); }

int spellAttackBonusFor(const Character& c, const CharacterSpell& spell) {
    for (std::size_t i = 0; i < kAbilityKeys.size(); ++i)
        if (spell.ability == kAbilityKeys[i]) return c.proficiencyBonus() + c.modifier(static_cast<Ability>(i));
    return c.spellAttackBonus();
}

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
    for (auto& it : c.items)
        if (it.chargesReset == "short") it.chargesUsed = 0;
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
        for (const auto& a : sheetAttacks(c))
            if (!a.name.empty() && l.rfind(toLower(a.name), 0) == 0 && !reducesDamage(c, a)) kind = "damage";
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
    c.concentrationSaveDc = 0;
    if (spell.empty()) return;
    c.effects.erase(std::remove_if(c.effects.begin(), c.effects.end(),
                                   [&spell](const CharacterEffect& e) { return e.concentration && e.name == spell; }),
                    c.effects.end());
}

int damageCharacter(Character& c, int amount) {
    amount = std::max(0, amount);
    // Concentrating: a CON save, DC max(10, half the damage) up to 30 (#390). A new hit replaces the old DC.
    if (amount > 0 && !c.concentration.empty()) c.concentrationSaveDc = std::clamp(amount / 2, 10, 30);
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
        // A note naming no ability is for every save, except one about concentration: those saves are
        // Constitution saves (War Caster's note names no ability, #498).
        const bool concentration = !any && l.find("concentrat") != std::string::npos;
        if (concentration ? ability == Con : !any || names(l, ability)) out.push_back(note);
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
    // Charges back on a rest come back; "at dawn" ones too (the rest runs through it), unless they regain a roll
    // ("1d4 charges daily at dawn"), which stays by hand.
    static const std::regex roll(R"(\d+d\d+)");
    for (auto& it : c.items)
        if (it.chargesReset == "short" || it.chargesReset == "long" ||
            (it.chargesReset == "dawn" && !std::regex_search(it.chargesNote, roll)))
            it.chargesUsed = 0;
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

std::vector<int> asiLevels(const std::string& className, int /*edition*/) {
    const std::string n = toLower(trim(className));
    std::vector<int> out{4, 8, 12, 16, 19};
    if (n == "fighter") out.insert(out.end(), {6, 14});
    if (n == "rogue") out.push_back(10);
    std::sort(out.begin(), out.end());
    return out;
}

namespace {

bool isAsiFeature(const CharacterFeature& f) {
    const std::string n = toLower(trim(f.name));
    return n == "ability score improvement" || n == "epic boon";
}

std::array<int, 6> increaseIn(const std::string& text) {
    static const char* abbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    static const std::regex part(R"(\b(STR|DEX|CON|INT|WIS|CHA) \+(\d+))");
    std::array<int, 6> d{};
    for (auto it = std::sregex_iterator(text.begin(), text.end(), part); it != std::sregex_iterator(); ++it)
        for (int i = 0; i < 6; ++i)
            if ((*it)[1].str() == abbr[i]) d[static_cast<std::size_t>(i)] += std::stoi((*it)[2].str());
    return d;
}

} // namespace

std::string increaseText(const std::array<int, 6>& increase) {
    static const char* abbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    std::string out;
    for (std::size_t i = 0; i < 6; ++i)
        if (increase[i]) out += (out.empty() ? "" : ", ") + std::string(abbr[i]) + " +" + std::to_string(increase[i]);
    return out;
}

AsiRecord asiRecord(const Character& c, const std::string& className, int level) {
    const std::string src = toLower(trim(className)) + " " + std::to_string(level);
    AsiRecord r;
    for (const auto& f : c.features) {
        const std::string fs = toLower(trim(f.source));
        if (isAsiFeature(f) && fs == src) {
            r.increase = increaseIn(f.text.substr(0, f.text.find("\n\n")));
            r.known = std::any_of(r.increase.begin(), r.increase.end(), [](int v) { return v != 0; });
            if (r.known) return r;
        } else if (fs == "feat, " + src) {
            r.known = true;
            r.feat = f.name;
            const auto chosen = f.text.find("Chosen: ");
            r.increase = chosen == std::string::npos
                             ? std::array<int, 6>{}
                             : increaseIn(f.text.substr(chosen, f.text.find('\n', chosen) - chosen));
            return r;
        }
    }
    return r;
}

void recordAsi(Character& c, const std::string& className, int level, const std::string& feat,
               const std::array<int, 6>& increase, bool apply, const std::string& featText) {
    const std::string source = trim(className) + " " + std::to_string(level), src = toLower(source);
    const std::string inc = increaseText(increase);
    auto asi = std::find_if(c.features.begin(), c.features.end(), [&](const CharacterFeature& f) {
        return isAsiFeature(f) && toLower(trim(f.source)) == src;
    });
    if (feat.empty()) {
        if (asi == c.features.end())
            c.features.push_back({"Ability Score Improvement", source, inc});
        else
            asi->text = inc + (asi->text.empty() ? "" : "\n\n" + asi->text);
    } else {
        if (asi != c.features.end()) c.features.erase(asi); // the feat takes the level's place
        const std::string chosen = inc.empty() ? "" : "\n\nChosen: " + inc;
        auto it = std::find_if(c.features.begin(), c.features.end(), [&](const CharacterFeature& f) {
            return equalsIgnoreCase(trim(f.name), trim(feat)) && toLower(f.source).rfind("feat, ", 0) != 0;
        });
        if (it != c.features.end()) {
            it->source = "Feat, " + source;
            if (it->text.find("Chosen: ") == std::string::npos) it->text += chosen;
        } else {
            c.features.push_back({trim(feat), "Feat, " + source, featText + chosen});
        }
    }
    if (apply)
        for (std::size_t i = 0; i < 6; ++i) c.abilities[i] = std::min(30, c.abilities[i] + increase[i]);
}

bool hasFeat(const Character& c, const std::string& feat) {
    return std::any_of(c.features.begin(), c.features.end(),
                       [&](const CharacterFeature& f) { return equalsIgnoreCase(trim(f.name), feat); });
}

int featInitiativeBonus(const Character& c) {
    return hasFeat(c, "Alert") ? (c.edition == 2024 ? c.proficiencyBonus() : 5) : 0;
}

int featPassiveBonus(const Character& c) { return c.edition != 2024 && hasFeat(c, "Observant") ? 5 : 0; }

std::string spellRangeWithFeats(const Character& c, const std::string& range, bool attack) {
    if (!attack || !hasFeat(c, "Spell Sniper")) return range;
    static const std::regex feet(R"(^\s*(\d+)\s*(feet|foot|ft\.?)(.*)$)", std::regex::icase);
    std::smatch m;
    if (!std::regex_match(range, m, feet)) return range;
    const int ft = std::stoi(m[1].str());
    if (c.edition == 2024 && ft < 10) return range;
    return std::to_string(c.edition == 2024 ? ft + 60 : ft * 2) + " " + m[2].str() + m[3].str();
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

const CharacterFeature* featureForAttack(const Character& c, const std::string& attack) {
    const std::string name = toLower(trim(attack));
    if (name.empty()) return nullptr;
    const auto find = [&c](auto&& pred) -> const CharacterFeature* {
        for (const auto& f : c.features)
            if (pred(toLower(trim(f.name)))) return &f;
        return nullptr;
    };
    if (const auto* f = find([&](const std::string& n) { return n == name; })) return f;
    const std::string base = trim(name.substr(0, std::min(name.find(':'), name.find('('))));
    if (!base.empty() && base != name)
        if (const auto* f = find([&](const std::string& n) { return n == base; })) return f;
    if (const auto* f = find([&](const std::string& n) { return n.rfind(name + ":", 0) == 0; })) return f;
    for (const auto& f : c.features)
        if (toLower(f.text).find(name) != std::string::npos) return &f;
    return nullptr;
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
                                std::to_string(c.passiveInvestigation()) + ".";
    out["Passive Investigation"] = "**Passive Investigation " + std::to_string(c.passiveInvestigation()) +
                                   "** (10 + Investigation " + sign(c.skillBonus("Investigation")) +
                                   (featPassiveBonus(c) ? ", +5 Observant" : "") + ")" +
                                   "\n\nWhat you work out without searching: the DM may compare it with a hidden "
                                   "door's or a clue's DC when you're not actively looking.";
    out["Passive Insight"] = "**Passive Insight " + std::to_string(10 + c.skillBonus("Insight")) + "** (10 + Insight " +
                             sign(c.skillBonus("Insight")) + ")" +
                             "\n\nWhat you sense without trying: the DM compares it with a creature's Deception "
                             "check when it lies to you.";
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

SpellScaling spellScaling(const std::string& text) {
    SpellScaling s;
    static const std::regex perSlot(R"(increases? by (\d+d\d+)[^.]*?for (?:each|every) (?:spell )?slot level above)",
                                    std::regex::icase);
    std::smatch m;
    if (std::regex_search(text, m, perSlot)) s.perSlot = m[1].str();
    static const std::regex cantrip(R"(when you reach (?:5th level|levels? 5)|reach 5th level)", std::regex::icase);
    s.cantrip = std::regex_search(text, cantrip);
    // The higher-level rule: its paragraph, from the heading (or the sentence) that names a higher slot.
    static const std::regex higher(
        R"((At Higher Levels|Using a Higher-Level Spell Slot)[.:*_ ]*|(When you cast this spell using a (?:spell slot of \w+ level or higher|level \d+\+? or higher spell slot|higher-level spell slot)))",
        std::regex::icase);
    if (std::regex_search(text, m, higher)) {
        std::size_t from = static_cast<std::size_t>(m.position(0)) + (m[1].matched ? m.length(0) : 0);
        while (from < text.size() && std::isspace(static_cast<unsigned char>(text[from])))
            ++from; // past "##" and blank lines
        std::size_t to = text.find("\n\n", from);
        std::string rule = text.substr(from, to == std::string::npos ? std::string::npos : to - from);
        rule = std::regex_replace(rule, std::regex(R"([*_]|\{@\w+ ([^|}]*)[^}]*\})"), "$1");
        rule = trim(std::regex_replace(rule, std::regex(R"(\s+)"), " "));
        if (rule.size() > 400) rule = rule.substr(0, 397) + "...";
        s.upcast = !rule.empty();
        s.higher = rule;
    } else if (!s.perSlot.empty()) {
        s.upcast = true;
    }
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
        {"lifestyle", &CharacterDetails::lifestyle},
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
