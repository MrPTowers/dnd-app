#pragma once

// Keeps the party's characters and their player combatants in the encounter tracker in step:
// hit points, temporary HP, death saves and conditions changed on either side show on the other.

#include "core/character.h"
#include "core/encounter.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace dnd {

struct CombatState {
    int hp = 0, tempHp = 0;
    int deathSuccesses = 0, deathFailures = 0;
    std::uint32_t conditions = 0; // bits of kConditionNames
    bool operator==(const CombatState& o) const {
        return hp == o.hp && tempHp == o.tempHp && deathSuccesses == o.deathSuccesses &&
               deathFailures == o.deathFailures && conditions == o.conditions;
    }
    bool operator!=(const CombatState& o) const { return !(*this == o); }
};

CombatState combatStateOf(const Character& c);
CombatState combatStateOf(const Combatant& c);
// Conditions outside the standard list ("Concentrating") stay on the character.
void applyCombatState(Character& c, const CombatState& s);
void applyCombatState(Combatant& c, const CombatState& s);

// One sync pass. A player combatant is linked to the character of the same name. The first time
// a pair is seen the character wins (a party just added to the encounter starts with the
// characters' HP, AC and conditions); after that, whichever side changed since the last pass
// wins. `last` remembers each pair's state between passes. Returns the indexes of characters
// that changed (to save).
std::vector<std::size_t> syncPartyWithEncounter(std::vector<Character>& characters, Encounter& encounter,
                                                std::map<std::string, CombatState>& last);

} // namespace dnd
