// Characters: money, infusions, weapon masteries, containers and carried weight.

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

int martialArtsDie(const Character& c) {
    int monk = 0;
    for (const auto& k : c.classes)
        if (toLower(trim(k.name)) == "monk") monk = k.level;
    if (monk <= 0) return 0;
    const int step = monk >= 17 ? 3 : monk >= 11 ? 2 : monk >= 5 ? 1 : 0;
    return (c.edition == 2024 ? 6 : 4) + 2 * step;
}

std::vector<CharacterAttack> derivedAttacks(const Character& c) {
    // Listed already as an action (an import's bonus-action Unarmed Strike doesn't count, #492).
    const auto listed = [&c](const std::string& name) {
        return std::any_of(c.attacks.begin(), c.attacks.end(), [&name](const CharacterAttack& a) {
            return toLower(trim(a.name)) == toLower(name) && attackActivation(a) != 2;
        });
    };
    const auto hasFeature = [&c](const std::string& name) {
        return std::any_of(c.features.begin(), c.features.end(),
                           [&name](const CharacterFeature& f) { return toLower(trim(f.name)) == toLower(name); });
    };
    const auto withMod = [](const std::string& dice, int mod) {
        return dice + (mod > 0 ? "+" + std::to_string(mod) : mod < 0 ? std::to_string(mod) : "");
    };
    const auto signedNum = [](int v) { return (v >= 0 ? "+" : "") + std::to_string(v); };
    const int die = martialArtsDie(c);
    const int prof = c.proficiencyBonus(), str = c.modifier(Str), dex = c.modifier(Dex);
    std::vector<CharacterAttack> out;
    if (!listed("Unarmed Strike")) {
        // Everyone is proficient with unarmed strikes: 1 + STR bludgeoning; Martial Arts uses the better of STR
        // and DEX and the Martial Arts die.
        CharacterAttack a{"Unarmed Strike", "", "", "5 ft.", "", ""};
        if (die > 0) {
            const int m = std::max(str, dex);
            a.toHit = signedNum(m + prof);
            a.damage = withMod("1d" + std::to_string(die), m) + " bludgeoning";
            a.notes = "Martial Arts";
        } else {
            a.toHit = signedNum(str + prof);
            a.damage = std::to_string(std::max(0, 1 + str)) + " bludgeoning";
        }
        out.push_back(a);
    }
    if (die > 0 && c.edition != 2024 && hasFeature("Deflect Missiles") && !listed("Deflect Missiles: throw back") &&
        !listed("Deflect Missiles Attack")) // D&D Beyond's own row (#492)
        // A missile caught (its damage reduced to 0): 1 ki throws it back, proficient, as a monk weapon, 20/60 ft.
        out.push_back({"Deflect Missiles: throw back", signedNum(std::max(str, dex) + prof),
                       withMod("1d" + std::to_string(die), std::max(str, dex)), "20/60 ft.",
                       "Reaction, 1 ki, after a catch; the missile's damage type", ""});
    if (die > 0 && c.edition == 2024 && hasFeature("Deflect Attacks") && !listed("Deflect Attacks: redirect"))
        // An attack's damage reduced to 0: 1 Focus Point redirects it, a DEX save, two Martial Arts dice + DEX.
        out.push_back({"Deflect Attacks: redirect", "DC " + std::to_string(8 + dex + prof) + " DEX",
                       withMod("2d" + std::to_string(die), dex), "60 ft.",
                       "Reaction, 1 Focus Point, after a deflect; the attack's damage type", ""});
    return out;
}

std::vector<CharacterAttack> sheetAttacks(const Character& c) {
    std::vector<CharacterAttack> all = c.attacks;
    for (auto& a : derivedAttacks(c)) all.push_back(std::move(a));
    return all;
}

int attackActivation(const CharacterAttack& attack) {
    const std::string n = toLower(trim(attack.notes));
    if (n.rfind("bonus action", 0) == 0) return 2;
    if (n.rfind("reaction", 0) == 0) return 3;
    return 1;
}

bool weaponUnequipped(const Character& c, const CharacterAttack& attack) {
    const std::string name = toLower(trim(attack.name));
    return std::any_of(c.items.begin(), c.items.end(),
                       [&name](const CharacterItem& i) { return !i.equipped && toLower(trim(i.name)) == name; });
}

int attacksPerAction(const Character& c) {
    int fighter = 0;
    for (const auto& k : c.classes)
        if (toLower(trim(k.name)) == "fighter") fighter = k.level;
    if (fighter >= 20) return 4;
    if (fighter >= 11) return 3;
    const bool extra = std::any_of(c.features.begin(), c.features.end(), [](const CharacterFeature& f) {
        return toLower(trim(f.name)).rfind("extra attack", 0) == 0;
    });
    return extra || fighter >= 5 ? 2 : 1;
}

bool reducesDamage(const Character& c, const CharacterAttack& attack) {
    if (!attack.toHit.empty() || attack.damage.empty()) return false;
    static const std::regex reduce(R"(damage[^.]*\b(is )?reduced by|reduce the damage)", std::regex::icase);
    if (std::regex_search(attack.notes, reduce)) return true;
    const CharacterFeature* f = featureForAttack(c, attack.name);
    return f && toLower(trim(f->name)) == toLower(trim(attack.name)) && std::regex_search(f->text, reduce);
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

} // namespace dnd
