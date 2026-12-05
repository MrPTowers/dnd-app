#pragma once

#include "core/character.h"
#include "core/reference.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

// What an effect does, for tooltips: "Bless (Spell)\nattacks +1d4, saves +1d4, 10 rounds left".
std::string effectSummary(const CharacterEffect& e);

// Built-in active effects of common spells, class features and actions (Bless, Haste, Rage...),
// scaled to the character (Rage damage by Barbarian level, Bladesong AC by Intelligence).
// Rounds hold the duration (1 minute = 10). What the numbers can't say is in the notes.
std::vector<CharacterEffect> effectTable(const Character& c);

// The table's effects for a spell, feature or resource name (case-insensitive). "Enlarge/Reduce"
// gives both; "Rage" also matches a resource named "Rages". Empty when there's none.
std::vector<CharacterEffect> builtInEffects(const Character& c, const std::string& name);

// An equipped magic item's always-on effect from its 5etools fields (`raw`: bonusAc,
// bonusSavingThrow, bonusAbilityCheck, ability, resist, reqAttune) or, without them, its name
// ("+1 Chain Mail", "Shield, +2"). Weapon bonuses are left to the attack's own line. Sets
// `needsAttunement`. nullopt when it has nothing to apply.
std::optional<CharacterEffect> itemEffect(const std::string& name, const std::string& raw,
                                          bool* needsAttunement = nullptr);

// A Reference item given to a character (the Reference's "Add to..."): `quantity` of it, not equipped, with
// what 5etools says filled in like a D&D Beyond item: weight, cost, type, rarity, properties, attunement,
// the description (markdown) and an equipped magic item's always-on effect (itemEffect).
CharacterItem characterItemFromReference(const RefEntry& entry, int quantity);

} // namespace dnd
