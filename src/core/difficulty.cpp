#include "core/difficulty.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dnd {

namespace {

// Per-character XP thresholds by level (index 0 = level 1).
constexpr std::array<std::array<int, 4>, 20> k2014 = {
    {{25, 50, 75, 100},        {50, 100, 150, 200},      {75, 150, 225, 400},       {125, 250, 375, 500},
     {250, 500, 750, 1100},    {300, 600, 900, 1400},    {350, 750, 1100, 1700},    {450, 900, 1400, 2100},
     {550, 1100, 1600, 2400},  {600, 1200, 1900, 2800},  {800, 1600, 2400, 3600},   {1000, 2000, 3000, 4500},
     {1100, 2200, 3400, 5100}, {1250, 2500, 3800, 5700}, {1400, 2800, 4300, 6400},  {1600, 3200, 4800, 7200},
     {2000, 3900, 5900, 8800}, {2100, 4200, 6300, 9500}, {2400, 4900, 7300, 10900}, {2800, 5700, 8500, 12700}}};

constexpr std::array<std::array<int, 3>, 20> k2024 = {
    {{50, 75, 100},      {100, 150, 200},     {150, 225, 400},     {250, 375, 500},      {500, 750, 1100},
     {600, 1000, 1400},  {750, 1300, 1700},   {1000, 1700, 2100},  {1300, 2000, 2600},   {1600, 2300, 3100},
     {1900, 2900, 4100}, {2200, 3700, 4700},  {2600, 4200, 5400},  {2900, 4900, 6200},   {3300, 5400, 7800},
     {3800, 6100, 9800}, {4500, 7200, 11700}, {5000, 8700, 14200}, {5500, 10700, 17200}, {6400, 13200, 22000}}};

constexpr std::array<double, 8> kMultipliers = {0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 4.0, 5.0};

} // namespace

std::vector<std::string> difficultyNames(int edition) {
    if (edition == 2024) return {"Low", "Moderate", "High"};
    return {"Easy", "Medium", "Hard", "Deadly"};
}

std::string difficultyLabel(int edition, int rating) {
    const auto names = difficultyNames(edition);
    if (rating < 0) return "Trivial";
    return names[static_cast<std::size_t>(std::min(rating, static_cast<int>(names.size()) - 1))];
}

double encounterMultiplier(int monsters, int partySize) {
    if (monsters <= 0) return 1.0;
    int step = monsters == 1 ? 1 : monsters == 2 ? 2 : monsters <= 6 ? 3 : monsters <= 10 ? 4 : monsters <= 14 ? 5 : 6;
    if (partySize > 0 && partySize < 3) ++step;
    if (partySize >= 6) --step;
    return kMultipliers[static_cast<std::size_t>(std::clamp(step, 0, 7))];
}

DifficultyResult rateEncounter(const std::vector<int>& partyLevels, const std::vector<int>& monsterXp, int edition) {
    DifficultyResult r;
    r.edition = edition == 2024 ? 2024 : 2014;
    r.monsterCount = static_cast<int>(monsterXp.size());
    for (int xp : monsterXp) r.totalXp += std::max(0, xp);
    const std::size_t tiers = r.edition == 2024 ? 3 : 4;
    r.thresholds.assign(tiers, 0);
    for (int level : partyLevels) {
        const auto index = static_cast<std::size_t>(std::clamp(level, 1, 20) - 1);
        for (std::size_t t = 0; t < tiers; ++t)
            r.thresholds[t] += r.edition == 2024 ? k2024[index][t] : k2014[index][t];
    }
    r.multiplier = r.edition == 2024 ? 1.0 : encounterMultiplier(r.monsterCount, static_cast<int>(partyLevels.size()));
    r.adjustedXp = static_cast<int>(std::lround(r.totalXp * r.multiplier));
    if (partyLevels.empty() || r.monsterCount == 0) return r;
    for (std::size_t t = 0; t < tiers; ++t)
        if (r.adjustedXp >= r.thresholds[t]) r.rating = static_cast<int>(t);
    return r;
}

} // namespace dnd
