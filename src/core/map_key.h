#pragma once

// A generated map's room key (#509): what's in each numbered room (a feature, monsters, a trap, treasure), made for
// the party's level and the map's type from the bestiary, every line editable.

#include "core/map_generator.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dnd {

// A monster the key may use (from the bestiary for the rules edition in use).
struct KeyCandidate {
    std::string key;  // "Goblin|XMM"
    std::string name; // "Goblin"
    int xp = 0;
    std::vector<std::string> environments; // lower case, "underdark"...
};

// The 5etools environments that fit a map ("underdark", "urban"...).
std::vector<std::string> mapEnvironments(const GeneratedMap& map);

// A medium encounter's XP for one character of a level (1-20).
int keyXpPerCharacter(int level);

// Writes room `number`'s key line (and its monsters) from `seed`; its name stays. Room 1, the way in, is quieter.
void generateRoomKey(GeneratedMap& map, int number, int partyLevel, int partySize,
                     const std::vector<KeyCandidate>& bestiary, std::uint32_t seed);
// Every room's.
void generateMapKey(GeneratedMap& map, int partyLevel, int partySize, const std::vector<KeyCandidate>& bestiary,
                    std::uint32_t seed);

} // namespace dnd
