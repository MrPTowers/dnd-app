#pragma once

#include "core/character.h"

#include <string>
#include <vector>

namespace dnd {

// Built-in active effects of common spells, class features and actions (Bless, Haste, Rage...),
// scaled to the character (Rage damage by Barbarian level, Bladesong AC by Intelligence).
// Rounds hold the duration (1 minute = 10). What the numbers can't say is in the notes.
std::vector<CharacterEffect> effectTable(const Character& c);

// The table's effects for a spell, feature or resource name (case-insensitive). "Enlarge/Reduce"
// gives both; "Rage" also matches a resource named "Rages". Empty when there's none.
std::vector<CharacterEffect> builtInEffects(const Character& c, const std::string& name);

} // namespace dnd
