#pragma once

// What the players see on the Player View (second screen and LAN page): the initiative order
// with health descriptors instead of numbers, the names the DM chose, and handouts.

#include "core/encounter.h"

#include <string>
#include <vector>

namespace dnd {

// "Healthy", "Wounded", "Bloodied" (half or less), "Near death" (a quarter or less), "Down".
std::string healthDescriptor(int hp, int maxHp);
// 0 healthy .. 4 down (for colours).
int healthLevel(int hp, int maxHp);

// The name players see: the display name if the DM set one ("???" hides it).
std::string playerFacingName(const Combatant& c);

struct PlayerViewEntry {
    std::string name;
    bool current = false;
    bool player = false;
    bool lair = false;
    bool down = false;
    std::string health; // "" for lair actions
    int healthLevel = 0;
    std::vector<std::string> conditions;
};

struct PlayerView {
    bool combat = false; // an encounter is running
    int round = 0;
    std::string current; // whose turn
    std::string upNext;
    std::vector<PlayerViewEntry> entries; // turn order
    std::string handoutTitle;             // "" when no handout is shown
    std::string handoutPath;              // image file (not sent to the LAN page)
};

PlayerView buildPlayerView(const Encounter& encounter);
// JSON for the LAN page; `handoutUrl` is where the page fetches the image ("" for none).
std::string playerViewJson(const PlayerView& view, const std::string& handoutUrl);

} // namespace dnd
