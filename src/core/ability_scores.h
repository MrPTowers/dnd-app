#pragma once

#include "core/rng.h"

#include <array>
#include <optional>

namespace dnd {

using AbilityScores = std::array<int, 6>;

inline constexpr std::array<const char*, 6> kAbilityNames = {"STR", "DEX", "CON",
                                                             "INT", "WIS", "CHA"};

// Valid total range for the bounded method (6 scores of 3..18 each).
inline constexpr int kMinPossibleTotal = 6 * 3;
inline constexpr int kMaxPossibleTotal = 6 * 18;

// Six uniform 3..18 rolls, re-rolled until their sum lies in [minTotal, maxTotal].
// The bounds are clamped to the achievable range and swapped if inverted.
// Extreme bounds (e.g. a total of 108) are astronomically unlikely, so this gives
// up after maxAttempts re-rolls and returns std::nullopt instead of freezing.
std::optional<AbilityScores> rollBoundedUniform(int minTotal, int maxTotal, Rng& rng,
                                                int maxAttempts = 200000);

// Standard method: for each score roll 4d6 and drop the lowest die.
AbilityScores roll4d6DropLowest(Rng& rng);

// Ability modifier, floor((score - 10) / 2).
int abilityModifier(int score);

int totalOf(const AbilityScores& scores);

} // namespace dnd
