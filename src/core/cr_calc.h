#pragma once

// Challenge rating from the 2014 Dungeon Master's Guide "Creating a Monster" table (used for both
// rules editions: the 2024 books have no such table). Defensive CR from hit points (adjusted for
// resistances / immunities) and armor class, offensive CR from damage per round and attack bonus
// or save DC, and the final CR as their average.

#include "core/bestiary.h"
#include "core/statblock.h"

#include <string>

namespace dnd {

enum class DamageDefenses { None = 0, Resistant = 1, Immune = 2 }; // to most nonmagical / common damage

struct CrInput {
    int hitPoints = 1;
    int armorClass = 10;
    DamageDefenses defenses = DamageDefenses::None;
    int damagePerRound = 0;
    int attackBonus = 3; // or the save DC when useSaveDc
    bool useSaveDc = false;
};

struct CrResult {
    int effectiveHp = 0;
    std::string defensive, offensive, final;                                   // "1/2", "5"
    int expectedAc = 13, expectedAttack = 3, expectedDc = 13, proficiency = 2; // for the final CR
};

CrResult calculateCr(const CrInput& in);
// CR index (0 = CR 0, 1 = 1/8, 2 = 1/4, 3 = 1/2, 4 = CR 1, ... 33 = CR 30) <-> text.
std::string crText(int index);
int crIndex(const std::string& cr);

// Average of every "XdY + Z" in the text ("{@damage 2d6 + 3}" or "7 (2d6)" forms).
int averageDamage(const std::string& text);
// Rough damage per round of a monster: the action with the most damage, times the attacks of a
// Multiattack ("makes two attacks") when it has one.
int estimateDamagePerRound(const Monster& m);
// Highest "+N to hit" / "{@hit N}" in the actions, or the highest "DC N", 0 if none.
int estimateAttackBonus(const Monster& m);
int estimateSaveDc(const Monster& m);

// A bestiary monster as an editable stat block. Feature text joins its paragraphs, with 5etools tags turned into
// plain text, or kept with keepTags (the homebrew workshop's monster form).
Statblock statblockFromMonster(const Monster& m, bool keepTags = false);

} // namespace dnd
