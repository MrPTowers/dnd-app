#pragma once

// Encounter difficulty from the party's levels and the monsters' XP.
//
// 2014 rules (DMG): per-character Easy/Medium/Hard/Deadly thresholds; monster XP is
// multiplied by a factor for the number of monsters (one step higher for parties of
// fewer than 3, one lower for 6 or more).
// 2024 rules (DMG 2024): per-character Low/Moderate/High budgets; plain monster XP.

#include <string>
#include <vector>

namespace dnd {

struct DifficultyResult {
    int edition = 2014;
    int monsterCount = 0;
    int totalXp = 0;             // sum of monster XP
    double multiplier = 1.0;     // 2014 only (1 for 2024)
    int adjustedXp = 0;          // totalXp * multiplier
    std::vector<int> thresholds; // party totals: 2014 Easy, Medium, Hard, Deadly; 2024 Low, Moderate, High
    int rating = -1;             // index into difficultyNames(edition); -1 below the first threshold
};

// "Easy", "Medium", "Hard", "Deadly" (2014) or "Low", "Moderate", "High" (2024).
std::vector<std::string> difficultyNames(int edition);
// Rating label, including "Trivial" for -1.
std::string difficultyLabel(int edition, int rating);

// Party levels outside 1..20 are clamped; monsters with 0 XP still count for the 2014 multiplier.
DifficultyResult rateEncounter(const std::vector<int>& partyLevels, const std::vector<int>& monsterXp, int edition);

// 2014 multiplier for a number of monsters and party size.
double encounterMultiplier(int monsters, int partySize);

} // namespace dnd
