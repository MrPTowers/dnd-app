#include "core/ability_scores.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace dnd {

std::optional<AbilityScores> rollBoundedUniform(int minTotal, int maxTotal, Rng& rng,
                                                int maxAttempts) {
    if (minTotal > maxTotal) std::swap(minTotal, maxTotal);
    minTotal = std::clamp(minTotal, kMinPossibleTotal, kMaxPossibleTotal);
    maxTotal = std::clamp(maxTotal, kMinPossibleTotal, kMaxPossibleTotal);

    AbilityScores scores{};
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        for (int& s : scores) s = rng.uniform(3, 18);
        const int total = totalOf(scores);
        if (total >= minTotal && total <= maxTotal) return scores;
    }
    return std::nullopt;
}

AbilityScores roll4d6DropLowest(Rng& rng) {
    AbilityScores scores{};
    for (int& s : scores) {
        std::array<int, 4> dice{};
        for (int& d : dice) d = rng.die(6);
        s = std::accumulate(dice.begin(), dice.end(), 0) - *std::min_element(dice.begin(), dice.end());
    }
    return scores;
}

int abilityModifier(int score) {
    const int diff = score - 10;
    return diff >= 0 ? diff / 2 : -((-diff + 1) / 2);
}

int totalOf(const AbilityScores& scores) { return std::accumulate(scores.begin(), scores.end(), 0); }

} // namespace dnd
