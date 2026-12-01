#pragma once

#include "core/rng.h"

#include <array>

namespace dnd {

enum class Difficulty { Easy, Average, Moderate, Hard, VeryHard, Impossible };

inline constexpr std::array<Difficulty, 6> kAllDifficulties = {Difficulty::Easy,     Difficulty::Average,
                                                               Difficulty::Moderate, Difficulty::Hard,
                                                               Difficulty::VeryHard, Difficulty::Impossible};

// Maximum distance a rolled DC can be from its base value.
inline constexpr int kDCDeviation = 3;

const char* difficultyName(Difficulty d);

// Base DC: 5, 10, 15, 20, 25, or 30 for Impossible.
int baseDC(Difficulty d);

// Base DC plus a uniform deviation in [-3, +3]. Impossible is always 30.
int rollDC(Difficulty d, Rng& rng);

} // namespace dnd
