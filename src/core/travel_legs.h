#pragma once

// Terrain and travel mode for each leg of a map route, with the speeds used to turn a leg's
// miles into hours. Speeds follow the rules (PHB travel pace, DMG vehicle speeds) and can be
// changed in Settings.

#include <string>
#include <vector>

namespace dnd {

enum class Terrain { Road = 0, Trail, Open, Forest, Hills, Mountains, Swamp, Desert, Arctic, River, Sea, Count };
enum class TravelMode { Foot = 0, Mounted, Cart, Rowboat, Ship, Flying, Portal, Count };

const char* terrainName(Terrain t);                   // "Road", "Open ground", ...
const char* terrainKey(Terrain t);                    // "road", "open", ... (used in route blocks)
const char* travelModeName(TravelMode m);             // "On foot", "Sailing ship", ...
const char* travelModeKey(TravelMode m);              // "foot", "ship", ...
Terrain terrainFromKey(const std::string& key);       // unknown -> Open
TravelMode travelModeFromKey(const std::string& key); // unknown -> Foot

// Difficult terrain (forest, hills, mountains, swamp, arctic) halves land travel speed.
bool isDifficult(Terrain t);
// Land modes are affected by pace and difficult terrain; boats, flying and portals are not.
bool isLandMode(TravelMode m);

struct RouteLeg {
    Terrain terrain = Terrain::Open;
    TravelMode mode = TravelMode::Foot;
    bool operator==(const RouteLeg& o) const { return terrain == o.terrain && mode == o.mode; }
};

// Miles per hour of each mode at a normal pace. Defaults: on foot 3, mounted 3, cart or wagon 3,
// rowboat 1.5, sailing ship 2, flying 8 (airship / griffon), portal 0 (instant).
struct TravelSpeeds {
    double mph[static_cast<int>(TravelMode::Count)] = {3, 3, 3, 1.5, 2, 8, 0};
    double of(TravelMode m) const { return mph[static_cast<int>(m)]; }
};
// "foot=3 mounted=3 cart=3 rowboat=1.5 ship=2 flying=8"; unknown or missing keys keep the default.
std::string serializeTravelSpeeds(const TravelSpeeds& speeds);
TravelSpeeds parseTravelSpeeds(const std::string& text);

// Speed on a leg at a pace (paceFactor: slow 2/3, normal 1, fast 4/3; land modes only),
// halved on difficult terrain for land modes. 0 for a portal.
double legMph(const RouteLeg& leg, const TravelSpeeds& speeds, double paceFactor = 1.0);
// Hours to travel `miles` on a leg (0 for a portal or a zero speed).
double legHours(double miles, const RouteLeg& leg, const TravelSpeeds& speeds, double paceFactor = 1.0);

// "road foot; forest mounted" (one per leg) for the route block's `legs:` line.
std::string serializeLegs(const std::vector<RouteLeg>& legs);
std::vector<RouteLeg> parseLegs(const std::string& text);

} // namespace dnd
