#pragma once

// Encounter setups: encounters planned ahead (monsters and how many of each, notes), kept in a campaign
// (<campaign>/DnD Toolbox/Encounter setups.json) or in the world (<world>/DnD Toolbox/Encounter setups.json, seen
// by every campaign in it), shared as the same JSON in a file, and run by adding their monsters to the tracker.

#include <string>
#include <vector>

namespace dnd {

struct SetupMonster {
    std::string key;            // 5etools bestiary key, "Goblin|MM"
    std::string name;           // "Goblin" (shown when the key isn't in the data)
    std::string challenge = ""; // "1/4"
    int xp = 0;                 // each
    int count = 1;              // 1-99

    bool operator==(const SetupMonster& o) const { return key == o.key; }
};

struct EncounterSetup {
    std::string id; // stable within its file ("s1", "s2"...)
    std::string name;
    std::string notes;
    std::vector<SetupMonster> monsters;

    int monsterCount() const;
    std::vector<int> monsterXp() const; // one entry per monster (count expanded), for rateEncounter
    // Adds `count` of a monster (more of it when it's already there). False when the key is empty.
    bool add(const SetupMonster& m, int count = 1);
};

// "<folder>/DnD Toolbox/Encounter setups.json" (vault-relative; the folder may be "").
std::string encounterSetupsPath(const std::string& folder);
// Reads the file (empty and `error` set when it isn't one). Missing or repeated ids get fresh ones; nameless
// setups are dropped; counts are kept within 1-99.
std::vector<EncounterSetup> parseEncounterSetups(const std::string& json, std::string* error = nullptr);
std::string encounterSetupsJson(const std::vector<EncounterSetup>& setups);
std::string newSetupId(const std::vector<EncounterSetup>& setups);
// "Goblin ambush", or "Goblin ambush 2" when that name is taken (case-insensitive).
std::string uniqueSetupName(const std::vector<EncounterSetup>& setups, const std::string& name);
// Adds `incoming` (from a file, or moved from the other list) with fresh ids and names that don't clash.
// Returns how many were added.
int mergeEncounterSetups(std::vector<EncounterSetup>& into, const std::vector<EncounterSetup>& incoming);

} // namespace dnd
