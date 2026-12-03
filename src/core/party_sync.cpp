#include "core/party_sync.h"

#include <algorithm>
#include <set>

namespace dnd {

namespace {

int conditionIndex(const std::string& name) {
    for (std::size_t i = 0; i < kConditionNames.size(); ++i)
        if (name == kConditionNames[i]) return static_cast<int>(i);
    return -1;
}

} // namespace

CombatState combatStateOf(const Character& c) {
    CombatState s;
    s.hp = c.hp;
    s.tempHp = c.tempHp;
    s.deathSuccesses = c.deathSaveSuccesses;
    s.deathFailures = c.deathSaveFailures;
    for (const auto& name : c.conditions)
        if (const int i = conditionIndex(name); i >= 0) s.conditions |= 1u << static_cast<unsigned>(i);
    return s;
}

CombatState combatStateOf(const Combatant& c) {
    CombatState s;
    s.hp = c.hp;
    s.tempHp = c.tempHp;
    s.deathSuccesses = c.deathSuccesses;
    s.deathFailures = c.deathFailures;
    s.conditions = c.conditions;
    return s;
}

void applyCombatState(Character& c, const CombatState& s) {
    c.hp = std::clamp(s.hp, 0, c.currentMaxHp());
    c.tempHp = std::max(0, s.tempHp);
    c.deathSaveSuccesses = std::clamp(s.deathSuccesses, 0, 3);
    c.deathSaveFailures = std::clamp(s.deathFailures, 0, 3);
    // Keep the order of the conditions already there; drop the cleared ones, add the new ones.
    std::vector<std::string> kept;
    std::set<int> present;
    for (const auto& name : c.conditions) {
        const int i = conditionIndex(name);
        if (i < 0 || (s.conditions >> static_cast<unsigned>(i)) & 1u) {
            kept.push_back(name);
            if (i >= 0) present.insert(i);
        }
    }
    for (std::size_t i = 0; i < kConditionNames.size(); ++i)
        if ((s.conditions >> i) & 1u && !present.count(static_cast<int>(i))) kept.emplace_back(kConditionNames[i]);
    c.conditions = std::move(kept);
}

void applyCombatState(Combatant& c, const CombatState& s) {
    c.hp = std::clamp(s.hp, 0, std::max(0, c.maxHp));
    c.tempHp = std::max(0, s.tempHp);
    c.deathSuccesses = std::clamp(s.deathSuccesses, 0, 3);
    c.deathFailures = std::clamp(s.deathFailures, 0, 3);
    for (std::size_t i = 0; i < kConditionNames.size(); ++i) {
        const bool want = (s.conditions >> i) & 1u;
        if (want != c.hasCondition(i)) {
            if (want)
                c.toggleCondition(i);
            else
                c.clearCondition(i);
        }
    }
}

std::vector<std::size_t> syncPartyWithEncounter(std::vector<Character>& characters, Encounter& encounter,
                                                std::map<std::string, CombatState>& last) {
    std::vector<std::size_t> changed;
    std::set<std::string> linked;
    for (auto& combatant : encounter.combatants()) {
        if (!combatant.isPlayer) continue;
        const auto it = std::find_if(characters.begin(), characters.end(),
                                     [&combatant](const Character& c) { return c.name == combatant.name; });
        if (it == characters.end()) continue;
        Character& character = *it;
        linked.insert(character.name);
        const CombatState fromCharacter = combatStateOf(character);
        const CombatState fromCombatant = combatStateOf(combatant);
        const auto seen = last.find(character.name);
        if (seen == last.end()) { // first link: the character's numbers win
            combatant.maxHp = character.currentMaxHp();
            combatant.armorClass = character.armorClass;
            applyCombatState(combatant, fromCharacter);
            last[character.name] = combatStateOf(combatant);
            continue;
        }
        combatant.maxHp = character.currentMaxHp(); // the sheet owns max HP and AC
        combatant.armorClass = character.armorClass;
        if (fromCombatant != seen->second) { // changed in the tracker
            applyCombatState(character, fromCombatant);
            changed.push_back(static_cast<std::size_t>(it - characters.begin()));
            seen->second = combatStateOf(character);
            applyCombatState(combatant, seen->second); // clamped the same way on both sides
        } else if (fromCharacter != seen->second) {    // changed on the sheet or the player's page
            applyCombatState(combatant, fromCharacter);
            seen->second = combatStateOf(combatant);
        }
    }
    // Pairs that went away (removed from the encounter) start over if they come back.
    for (auto it = last.begin(); it != last.end();) it = linked.count(it->first) ? std::next(it) : last.erase(it);
    return changed;
}

} // namespace dnd
