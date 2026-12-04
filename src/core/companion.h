#pragma once

#include "core/bestiary.h"
#include "core/character.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

// A companion from a bestiary creature: its AC, average HP, speed, scores, attacks read from its
// actions ("{@hit 4}" and the first "{@damage ...} slashing") and its traits and actions as notes.
Companion companionFromMonster(const Monster& m, const std::string& kind = "Companion");

// Attacks in a monster's actions: to hit, damage with its type, reach or range.
std::vector<CharacterAttack> monsterAttacks(const Monster& m);

// Class companions that scale with their owner: Steel Defender, Homunculus Servant (Artificer),
// Beast of the Land / Sea / Sky (Ranger, Primal Companion), Drake Companion (Drakewarden).
std::vector<std::string> classCompanionNames();
// One built for `owner` (AC, HP, attack bonus and damage from its level and scores, by edition).
std::optional<Companion> classCompanion(const std::string& name, const Character& owner);

// For a scaling companion: the owner's level or scores changed its numbers (AC, max HP or an
// attack). `rescaleCompanion` applies them, keeping the HP lost and other edits.
bool companionNeedsRescale(const Companion& m, const Character& owner);
void rescaleCompanion(Companion& m, const Character& owner);

} // namespace dnd
