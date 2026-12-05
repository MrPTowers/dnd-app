#pragma once

// World page generators: random encounters for a biome and difficulty, weather that changes
// day to day by climate and season, and names / plot hooks / rumors.

#include "core/bestiary.h"
#include "core/difficulty.h"
#include "core/rng.h"

#include <array>
#include <istream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

// ---- Encounters ------------------------------------------------------------------------------

inline constexpr std::array<const char*, 12> kBiomes = {"arctic",    "coastal",   "desert",     "forest",
                                                        "grassland", "hill",      "mountain",   "planar",
                                                        "swamp",     "underdark", "underwater", "urban"};

struct EncounterRequest {
    std::vector<int> partyLevels;
    int edition = 2014;
    int difficulty = 1; // index into difficultyNames(edition): 2014 0 Easy..3 Deadly; 2024 0 Low..2 High
    std::string biome;  // "" = any biome
};

struct EncounterGroup {
    const Monster* monster = nullptr;
    int count = 1;
};

struct GeneratedEncounter {
    std::vector<EncounterGroup> groups;
    DifficultyResult rating;
};

// Monsters of a biome (those listed for "any" environment count everywhere).
std::vector<const Monster*> monstersForBiome(const std::vector<const Monster*>& pool, const std::string& biome);

// Builds an encounter from `pool` whose rating matches the requested difficulty (a leader,
// sometimes with minions). Empty groups if nothing fits.
GeneratedEncounter generateEncounter(const std::vector<const Monster*>& pool, const EncounterRequest& request,
                                     Rng& rng);

// ---- Weather -----------------------------------------------------------------------------------

inline constexpr std::array<const char*, 7> kClimates = {"Temperate", "Arctic",  "Tropical", "Desert",
                                                         "Mountain",  "Coastal", "Swamp"};

struct Weather {
    int temperature = 3;   // 0 frigid, 1 cold, 2 cool, 3 mild, 4 warm, 5 hot, 6 scorching
    int wind = 1;          // 0 calm, 1 light, 2 strong, 3 gale
    int precipitation = 0; // 0 none, 1 light, 2 heavy, 3 storm
    bool fog = false;

    std::string summary() const;              // "Cool, light wind, heavy rain"
    std::vector<std::string> effects() const; // mechanical notes (visibility, travel, cold, fire)
};

// Season names come from the campaign calendar (e.g. "Monsoon"); unknown seasons count as spring.
Weather startWeather(const std::string& climate, const std::string& season, Rng& rng);
// The next day's weather: drifts from yesterday toward what the climate and season favour.
Weather nextWeather(const Weather& previous, const std::string& climate, const std::string& season, Rng& rng);

// Today's weather for the campaign file: "3,1,2,0" (temperature, wind, precipitation, fog), and back
// (nullopt on bad input).
std::string weatherToString(const Weather& w);
std::optional<Weather> weatherFromString(const std::string& text);

// ---- Names, hooks, rumors ------------------------------------------------------------------------

struct WorldLists {
    std::map<std::string, std::vector<std::string>> lists; // "tavern adjective" -> words
    const std::string& pick(const std::string& list, Rng& rng) const;
};

// "[tavern adjective]\nPrancing\n..." (assets/data/world.txt).
WorldLists parseWorldLists(std::istream& in);
WorldLists loadWorldLists(const std::string& path);

std::string tavernName(const WorldLists& lists, Rng& rng);     // "The Prancing Pony"
std::string settlementName(const WorldLists& lists, Rng& rng); // "Ashford"

struct PlotHook {
    std::string patron, task, twist;
    std::string text() const { return patron + " " + task + ", " + twist + "."; }
};
PlotHook plotHook(const WorldLists& lists, Rng& rng);

} // namespace dnd
