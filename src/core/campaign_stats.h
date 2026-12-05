#pragma once

// Stats per character over the campaign: natural 20s and 1s on d20 rolls, damage rolled, kills and gold
// received. Kept with the campaign as DnD Toolbox/Stats.json and recorded as play happens.

#include <map>
#include <string>
#include <vector>

namespace dnd {

struct CharacterStats {
    int rolls = 0; // d20 rolls seen
    int nat20 = 0, nat1 = 0;
    int damage = 0;       // total of damage rolls
    int biggestHit = 0;   // the largest single damage roll
    int kills = 0;        // monsters dropped to 0 by damage the player sent
    long long goldCp = 0; // coins received, in copper
    bool operator==(const CharacterStats& o) const {
        return rolls == o.rolls && nat20 == o.nat20 && nat1 == o.nat1 && damage == o.damage &&
               biggestHit == o.biggestHit && kills == o.kills && goldCp == o.goldCp;
    }
};
using CampaignStats = std::map<std::string, CharacterStats>;

std::string statsToJson(const CampaignStats& stats);  // {"version":1,"characters":{"Icarus":{...}}}
CampaignStats statsFromJson(const std::string& json); // empty on bad input

// A roll from the history ("Icarus: Longsword damage: 1d8 [6] + 3 = 9"): the d20s and damage of the
// character it starts with, when that's one of `characters`. True when it counted.
bool recordRoll(CampaignStats& stats, const std::string& rollText, const std::vector<std::string>& characters);

// Coins (cp, sp, ep, gp, pp) in copper: 1, 10, 50, 100, 1000 each.
long long coinsInCopper(int cp, int sp, int ep, int gp, int pp);

// For the players' Campaign tab: [{"name","nat20","nat1","damage","biggestHit","kills","gold"}] (gold
// in gp, rounded down), by name.
std::string statsPageJson(const CampaignStats& stats);

} // namespace dnd
