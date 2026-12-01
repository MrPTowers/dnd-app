#include "core/ability_scores.h"

#include "core/note.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace dnd {

std::optional<AbilityScores> rollBoundedUniform(int minTotal, int maxTotal, Rng& rng, int maxAttempts) {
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

int pointBuyCost(int score) {
    if (score < kPointBuyMin || score > kPointBuyMax) return -1;
    if (score <= 13) return score - 8;
    return score == 14 ? 7 : 9;
}

int pointBuyTotal(const AbilityScores& scores) {
    int total = 0;
    for (int s : scores) {
        const int cost = pointBuyCost(s);
        if (cost < 0) return -1;
        total += cost;
    }
    return total;
}

const std::vector<AncestryBonus>& ancestries2014() {
    //                                        STR DEX CON INT WIS CHA
    static const std::vector<AncestryBonus> list = {
        {"Custom (+2 / +1 of your choice)", {0, 0, 0, 0, 0, 0}, -1},
        {"Dragonborn", {2, 0, 0, 0, 0, 1}, 0},
        {"Hill Dwarf", {0, 0, 2, 0, 1, 0}, 0},
        {"Mountain Dwarf", {2, 0, 2, 0, 0, 0}, 0},
        {"High Elf", {0, 2, 0, 1, 0, 0}, 0},
        {"Wood Elf", {0, 2, 0, 0, 1, 0}, 0},
        {"Drow", {0, 2, 0, 0, 0, 1}, 0},
        {"Forest Gnome", {0, 1, 0, 2, 0, 0}, 0},
        {"Rock Gnome", {0, 0, 1, 2, 0, 0}, 0},
        {"Half-Elf", {0, 0, 0, 0, 0, 2}, 2},
        {"Lightfoot Halfling", {0, 2, 0, 0, 0, 1}, 0},
        {"Stout Halfling", {0, 2, 1, 0, 0, 0}, 0},
        {"Half-Orc", {2, 0, 1, 0, 0, 0}, 0},
        {"Human", {1, 1, 1, 1, 1, 1}, 0},
        {"Variant Human", {0, 0, 0, 0, 0, 0}, 2},
        {"Tiefling", {0, 0, 0, 1, 0, 2}, 0},
    };
    return list;
}

AbilityScores applyBonuses(const AbilityScores& base, const AbilityScores& bonus) {
    AbilityScores out{};
    for (std::size_t i = 0; i < 6; ++i) out[i] = std::min(20, base[i] + bonus[i]);
    return out;
}

namespace {
const char* const kKeys[] = {"str", "dex", "con", "int", "wis", "cha"};
}

std::string scoresIntoNote(const std::string& noteText, const AbilityScores& scores) {
    Note note = Note::parse(noteText);
    for (std::size_t i = 0; i < 6; ++i) note.set(kKeys[i], scores[i]);
    return note.serialize();
}

std::vector<std::string> conflictingScores(const std::string& noteText, const AbilityScores& scores) {
    const Note note = Note::parse(noteText);
    std::vector<std::string> out;
    for (std::size_t i = 0; i < 6; ++i)
        if (note.has(kKeys[i]) && !note.get(kKeys[i], "").empty() && note.getInt(kKeys[i], -1) != scores[i])
            out.emplace_back(kAbilityNames[i]);
    return out;
}

} // namespace dnd
