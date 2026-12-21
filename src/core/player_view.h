#pragma once

// What the players see on the Player View (second screen and LAN page): the initiative order
// with health descriptors instead of numbers, the names the DM chose, and handouts.

#include "core/battle_map.h"
#include "core/encounter.h"
#include "core/sight.h"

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

// The battle map as players see it: the grid, the tokens they may see (monsters under the fog or hidden
// from the initiative are left out; health words follow the encounter's visibility) and solid fog.
struct PlayerMapToken {
    std::string name; // the player-facing name
    int col = 0, row = 0;
    bool player = false; // the party's side
    bool current = false;
    bool down = false;
    std::string health; // "" when the DM hides it
    int healthLevel = 0;
    // A free token (#515): its color and size; its picture only for the Player View window (not sent to pages).
    bool free = false;
    std::string color, picture;
    int size = 1;
};
struct PlayerBattleMap {
    std::string name;
    std::string imagePath;     // not sent to the pages
    int width = 0, height = 0; // the image's size in pixels
    double cell = 50, offsetX = 0, offsetY = 0;
    bool fog = false;
    std::vector<std::pair<int, int>> revealed; // with fog: the revealed cells on the image
    std::vector<PlayerMapToken> tokens;
    // Line of sight (#504): `revealed` is then what the party knows (explored), `seen` what its tokens see now (one
    // digit per cell from c0, r0, `cols` a row: SeenLevel), and the doors (never secret ones) and walls next to
    // known cells, so players can open doors and a plain board shows the walls.
    bool sight = false;
    int c0 = 0, r0 = 0, cols = 0;
    std::string seen;
    std::vector<MapDoor> doors;
    std::vector<MapWall> walls;
    bool seenAt(int col, int row) const;
};
// `partySight`: what every party token sees, when the map has line of sight on (else null).
PlayerBattleMap buildPlayerBattleMap(const BattleMap& map, const Encounter& encounter, int width, int height,
                                     const SightGrid* partySight = nullptr);
// One player's own view of a map with line of sight (#504), sent with their sheet only:
// {"map":name,"c0","r0","cols","seen":"0123...","tokens":[the others they see]}.
std::string playerMapSightJson(const BattleMap& map, const Encounter& encounter, const SightGrid& own);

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
    bool battleMapShown = false; // the battle map (under a handout or the journey)
    PlayerBattleMap battleMap;
};

PlayerView buildPlayerView(const Encounter& encounter);
// JSON for the LAN page; `handoutUrl` is where the page fetches the image (handout or journey
// map; "" for none) and `battleMapUrl` the battle map's ("" over the internet: a plain board).
std::string playerViewJson(const PlayerView& view, const std::string& handoutUrl, const std::string& battleMapUrl = "");

} // namespace dnd
