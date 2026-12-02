#pragma once

// Terrain and travel mode for each leg of a map route, with the speeds used to turn a leg's
// miles into hours. Speeds follow the rules (PHB travel pace, DMG vehicle speeds) and can be
// changed in Settings.

#include <optional>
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

// Navigation DC to avoid getting lost (DMG): forest, swamp, mountains 15; arctic, desert, hills,
// open sea 10; open ground 5; 0 where there's nothing to get lost on (road, trail, river).
int navigationDc(Terrain t);

enum class JourneyPace { Slow = 0, Normal = 1, Fast = 2 };
double paceFactor(JourneyPace pace); // 2/3, 1, 4/3

struct JourneyOptions {
    JourneyPace pace = JourneyPace::Normal;
    double hoursPerDay = 8;   // past 8 is a forced march
    bool shipsAllDay = false; // crewed sailing ships travel 24 hours a day
};

struct JourneyResult {
    double hours = 0;            // travel time
    double days = 0;             // travel days as a fraction (2.5 = midway through day 3)
    int wholeDays = 0;           // days on the road (part days count)
    std::vector<int> arrivalDay; // day (1-based) each waypoint is reached; [0] = 1
    std::vector<int> forcedMarchDcs;
    std::string paceEffect;
    std::vector<std::pair<Terrain, int>> navigation; // terrains crossed with a navigation DC
};
// `legMiles[i]` is the length of legs[i].
JourneyResult planJourney(const std::vector<double>& legMiles, const std::vector<RouteLeg>& legs,
                          const TravelSpeeds& speeds, const JourneyOptions& options);

// Terrain painted on a map, on a grid of square cells `cell` image pixels wide. Each row is a
// string of terrain codes ('.' = not painted; see terrainCode).
struct TerrainGrid {
    int cell = 0; // 0 = nothing painted yet
    std::vector<std::string> rows;
    bool empty() const;
    std::optional<Terrain> at(double x, double y) const;
    // Paints (or with no terrain, erases) the cells within `radius` cells of the cell at x, y.
    void paint(double x, double y, int radius, std::optional<Terrain> terrain);
    // Paints (or erases) every cell whose centre is within `radius` image pixels of x, y, and
    // always the cell under x, y.
    void paintCircle(double x, double y, double radius, std::optional<Terrain> terrain);
    // Changes the cell size (in image pixels), keeping the painted terrain: each new cell takes
    // the terrain under its centre.
    void resample(int newCell);
};
char terrainCode(Terrain t); // 'R' road, 'T' trail, 'O' open, 'F' forest, 'H' hills, 'M' mountains,
                             // 'S' swamp, 'D' desert, 'A' arctic, 'V' river, 'W' sea
std::optional<Terrain> terrainFromCode(char c);
// The terrain covering most of the painted part of the segment a-b, if any of it is painted.
std::optional<Terrain> dominantTerrain(const TerrainGrid& grid, double ax, double ay, double bx, double by);

// Where the party is after `progressDays` days of travel (the same day units as planJourney:
// 1.0 = one full travel day). `leg` is the leg they're on (legs.size() once arrived), `t` how far
// along it (0-1), `miles` the distance covered so far.
struct JourneyPosition {
    std::size_t leg = 0;
    double t = 0;
    double miles = 0;
    bool arrived = false;
};
JourneyPosition journeyPosition(const std::vector<double>& legMiles, const std::vector<RouteLeg>& legs,
                                const TravelSpeeds& speeds, const JourneyOptions& options, double progressDays);

// Where the party is after `miles` along the route.
JourneyPosition positionAtMiles(const std::vector<double>& legMiles, double miles);
// Travel days needed to cover the first `miles` of the route (inverse of journeyPosition).
double milesToDays(const std::vector<double>& legMiles, const std::vector<RouteLeg>& legs, const TravelSpeeds& speeds,
                   const JourneyOptions& options, double miles);

// "road foot; forest mounted" (one per leg) for the route block's `legs:` line.
std::string serializeLegs(const std::vector<RouteLeg>& legs);
std::vector<RouteLeg> parseLegs(const std::string& text);

} // namespace dnd
