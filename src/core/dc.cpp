#include "core/dc.h"

namespace dnd {

const char* difficultyName(Difficulty d) {
    switch (d) {
    case Difficulty::Easy: return "Easy";
    case Difficulty::Average: return "Average";
    case Difficulty::Moderate: return "Moderate";
    case Difficulty::Hard: return "Hard";
    case Difficulty::VeryHard: return "Very Hard";
    case Difficulty::Impossible: return "Impossible";
    }
    return "Unknown";
}

int baseDC(Difficulty d) {
    switch (d) {
    case Difficulty::Easy: return 5;
    case Difficulty::Average: return 10;
    case Difficulty::Moderate: return 15;
    case Difficulty::Hard: return 20;
    case Difficulty::VeryHard: return 25;
    case Difficulty::Impossible: return 30;
    }
    return 10;
}

int rollDC(Difficulty d, Rng& rng) {
    if (d == Difficulty::Impossible) return baseDC(d);
    return baseDC(d) + rng.uniform(-kDCDeviation, kDCDeviation);
}

} // namespace dnd
