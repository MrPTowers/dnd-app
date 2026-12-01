#pragma once

#include "core/rng.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

using AbilityScores = std::array<int, 6>;

inline constexpr std::array<const char*, 6> kAbilityNames = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};

// Valid total range for the bounded method (6 scores of 3..18 each).
inline constexpr int kMinPossibleTotal = 6 * 3;
inline constexpr int kMaxPossibleTotal = 6 * 18;

// Six uniform 3..18 rolls, re-rolled until their sum lies in [minTotal, maxTotal].
// The bounds are clamped to the achievable range and swapped if inverted.
// Extreme bounds (e.g. a total of 108) are astronomically unlikely, so this gives
// up after maxAttempts re-rolls and returns std::nullopt instead of freezing.
std::optional<AbilityScores> rollBoundedUniform(int minTotal, int maxTotal, Rng& rng, int maxAttempts = 200000);

// Standard method: for each score roll 4d6 and drop the lowest die.
AbilityScores roll4d6DropLowest(Rng& rng);

// Ability modifier, floor((score - 10) / 2).
int abilityModifier(int score);

int totalOf(const AbilityScores& scores);

// ---- Point buy and standard array ----------------------------------------------------------

inline constexpr int kPointBuyBudget = 27;
inline constexpr int kPointBuyMin = 8;
inline constexpr int kPointBuyMax = 15;
inline constexpr AbilityScores kStandardArray = {15, 14, 13, 12, 10, 8};

// Cost of one score (8 -> 0 ... 13 -> 5, 14 -> 7, 15 -> 9); -1 outside 8..15.
int pointBuyCost(int score);
// Total cost of six scores; -1 if any score is outside 8..15.
int pointBuyTotal(const AbilityScores& scores);

// ---- Ancestry / background bonuses ---------------------------------------------------------

struct AncestryBonus {
    std::string name;      // "Hill Dwarf"
    AbilityScores fixed{}; // e.g. CON +2, WIS +1
    int freeChoices = 0;   // extra +1s to abilities of your choice (Half-Elf: 2)
};

// 2014 Player's Handbook ancestries (subraces included).
const std::vector<AncestryBonus>& ancestries2014();

// Scores plus bonuses, capped at 20.
AbilityScores applyBonuses(const AbilityScores& base, const AbilityScores& bonus);

// Writes str..cha to a note's frontmatter (other content untouched).
std::string scoresIntoNote(const std::string& noteText, const AbilityScores& scores);
// Abilities whose frontmatter value exists and differs from `scores` (names like "STR").
std::vector<std::string> conflictingScores(const std::string& noteText, const AbilityScores& scores);

} // namespace dnd
