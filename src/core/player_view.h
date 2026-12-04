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
    int id = 0; // the combatant's id (for player attacks)
    std::string name;
    bool current = false;
    bool player = false;
    bool lair = false;
    bool down = false;
    std::string health; // "" for lair actions
    int healthLevel = 0;
    std::vector<std::string> conditions;
    int deathSuccesses = 0, deathFailures = 0; // a character at 0 HP
};

// A journey shown to the players: the map, the path travelled so far and the party marker, in
// image fractions (0-1). Future stops are never included.
struct PlayerJourney {
    std::string title;
    std::string imagePath; // map image (not sent to the LAN page)
    std::vector<std::pair<double, double>> path;
    double partyX = 0, partyY = 0;
};

struct PlayerView {
    bool combat = false; // an encounter is running
    int round = 0;
    std::string current; // whose turn
    std::string upNext;
    std::vector<PlayerViewEntry> entries; // turn order
    std::string handoutTitle;             // "" when no handout is shown
    std::string handoutPath;              // image file (not sent to the LAN page)
    std::string handoutText;              // text handout (markdown, player-safe); "" for an image
    bool journeyShown = false;            // the journey map instead of a handout / initiative
    PlayerJourney journey;
};

PlayerView buildPlayerView(const Encounter& encounter);
// JSON for the LAN page; `handoutUrl` is where the page fetches the image (handout or journey
// map; "" for none).
std::string playerViewJson(const PlayerView& view, const std::string& handoutUrl);

} // namespace dnd
