#include "core/travel_legs.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace dnd {

static const char* terrainKey(Terrain t);                    // "road", "open", ... (used in route blocks)
static const char* travelModeKey(TravelMode m);              // "foot", "ship", ...
static Terrain terrainFromKey(const std::string& key);       // unknown -> Open
static TravelMode travelModeFromKey(const std::string& key); // unknown -> Foot
// Land modes are affected by pace and difficult terrain; boats, flying and portals are not.
static bool isLandMode(TravelMode m);
// Speed on a leg at a pace (paceFactor: slow 2/3, normal 1, fast 4/3; land modes only),
// halved on difficult terrain for land modes. 0 for a portal.
static double legMph(const RouteLeg& leg, const TravelSpeeds& speeds, double paceFactor = 1.0);
static char terrainCode(Terrain t); // 'R' road, 'T' trail, 'O' open, 'F' forest, 'H' hills, 'M' mountains,

namespace {

struct TerrainInfo {
    const char* name;
    const char* key;
    bool difficult;
};
constexpr TerrainInfo kTerrains[] = {
    {"Road", "road", false},    {"Trail", "trail", false},   {"Open ground", "open", false},
    {"Forest", "forest", true}, {"Hills", "hills", true},    {"Mountains", "mountains", true},
    {"Swamp", "swamp", true},   {"Desert", "desert", false}, {"Arctic", "arctic", true},
    {"River", "river", false},  {"Sea", "sea", false},
};

struct ModeInfo {
    const char* name;
    const char* key;
    bool land;
};
constexpr ModeInfo kModes[] = {
    {"On foot", "foot", true},     {"Mounted", "mounted", true},    {"Cart or wagon", "cart", true},
    {"Rowboat", "rowboat", false}, {"Sailing ship", "ship", false}, {"Flying", "flying", false},
    {"Portal", "portal", false},
};

static_assert(sizeof(kTerrains) / sizeof(kTerrains[0]) == static_cast<std::size_t>(Terrain::Count));
static_assert(sizeof(kModes) / sizeof(kModes[0]) == static_cast<std::size_t>(TravelMode::Count));

const TerrainInfo& info(Terrain t) {
    const int i = static_cast<int>(t);
    return kTerrains[i >= 0 && i < static_cast<int>(Terrain::Count) ? i : static_cast<int>(Terrain::Open)];
}
const ModeInfo& info(TravelMode m) {
    const int i = static_cast<int>(m);
    return kModes[i >= 0 && i < static_cast<int>(TravelMode::Count) ? i : 0];
}

} // namespace

const char* terrainName(Terrain t) { return info(t).name; }
const char* terrainKey(Terrain t) { return info(t).key; }
const char* travelModeName(TravelMode m) { return info(m).name; }
const char* travelModeKey(TravelMode m) { return info(m).key; }

Terrain terrainFromKey(const std::string& key) {
    const std::string k = toLower(trim(key));
    for (int i = 0; i < static_cast<int>(Terrain::Count); ++i)
        if (k == kTerrains[i].key) return static_cast<Terrain>(i);
    return Terrain::Open;
}

TravelMode travelModeFromKey(const std::string& key) {
    const std::string k = toLower(trim(key));
    for (int i = 0; i < static_cast<int>(TravelMode::Count); ++i)
        if (k == kModes[i].key) return static_cast<TravelMode>(i);
    return TravelMode::Foot;
}

bool isDifficult(Terrain t) { return info(t).difficult; }
bool isLandMode(TravelMode m) { return info(m).land; }

std::string serializeTravelSpeeds(const TravelSpeeds& speeds) {
    std::string out;
    for (int i = 0; i < static_cast<int>(TravelMode::Count); ++i) {
        if (static_cast<TravelMode>(i) == TravelMode::Portal) continue;
        char buffer[48];
        std::snprintf(buffer, sizeof(buffer), "%s%s=%g", out.empty() ? "" : " ", kModes[i].key, speeds.mph[i]);
        out += buffer;
    }
    return out;
}

TravelSpeeds parseTravelSpeeds(const std::string& text) {
    TravelSpeeds speeds;
    std::istringstream in(text);
    std::string token;
    while (in >> token) {
        const auto eq = token.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = toLower(token.substr(0, eq));
        const double value = std::strtod(token.c_str() + eq + 1, nullptr);
        for (int i = 0; i < static_cast<int>(TravelMode::Count); ++i)
            if (key == kModes[i].key && static_cast<TravelMode>(i) != TravelMode::Portal && value > 0)
                speeds.mph[i] = value;
    }
    return speeds;
}

double legMph(const RouteLeg& leg, const TravelSpeeds& speeds, double paceFactor) {
    if (leg.mode == TravelMode::Portal) return 0;
    double mph = speeds.of(leg.mode);
    if (isLandMode(leg.mode)) {
        mph *= paceFactor;
        if (isDifficult(leg.terrain)) mph /= 2.0;
    }
    return mph;
}

double legHours(double miles, const RouteLeg& leg, const TravelSpeeds& speeds, double paceFactor) {
    const double mph = legMph(leg, speeds, paceFactor);
    return mph > 0 && miles > 0 ? miles / mph : 0.0;
}

int navigationDc(Terrain t) {
    switch (t) {
    case Terrain::Forest:
    case Terrain::Swamp:
    case Terrain::Mountains: return 15;
    case Terrain::Arctic:
    case Terrain::Desert:
    case Terrain::Hills:
    case Terrain::Sea: return 10;
    case Terrain::Open: return 5;
    default: return 0;
    }
}

double paceFactor(JourneyPace pace) {
    return pace == JourneyPace::Slow ? 2.0 / 3.0 : pace == JourneyPace::Fast ? 4.0 / 3.0 : 1.0;
}

JourneyResult planJourney(const std::vector<double>& legMiles, const std::vector<RouteLeg>& legs,
                          const TravelSpeeds& speeds, const JourneyOptions& options) {
    JourneyResult r;
    const double perDay = std::clamp(options.hoursPerDay, 1.0, 24.0);
    const double factor = paceFactor(options.pace);
    r.arrivalDay.push_back(1);
    for (std::size_t i = 0; i < legs.size(); ++i) {
        const double miles = i < legMiles.size() ? legMiles[i] : 0.0;
        const double h = legHours(miles, legs[i], speeds, factor);
        const bool allDay = options.shipsAllDay && legs[i].mode == TravelMode::Ship;
        r.hours += h;
        r.days += h / (allDay ? 24.0 : perDay);
        r.arrivalDay.push_back(std::max(1, static_cast<int>(std::ceil(r.days - 1e-9))));
        const int dc = navigationDc(legs[i].terrain);
        if (dc > 0 && legs[i].mode != TravelMode::Portal &&
            std::none_of(r.navigation.begin(), r.navigation.end(),
                         [&](const auto& n) { return n.first == legs[i].terrain; }))
            r.navigation.emplace_back(legs[i].terrain, dc);
    }
    r.wholeDays = r.hours > 0 ? std::max(1, static_cast<int>(std::ceil(r.days - 1e-9))) : 0;
    // Forced march: each hour past 8 in a day calls for a CON save, DC 10 + 1 per hour past 8.
    const int extra = static_cast<int>(std::ceil(std::min(perDay, r.hours) - 8.0 - 1e-9));
    for (int h = 1; h <= extra; ++h) r.forcedMarchDcs.push_back(10 + h);
    r.paceEffect = options.pace == JourneyPace::Fast   ? "Fast pace: -5 to passive Wisdom (Perception)"
                   : options.pace == JourneyPace::Slow ? "Slow pace: the group can travel stealthily"
                                                       : "Normal pace";
    return r;
}

namespace {
constexpr char kCodes[] = "RTOFHMSDAVW";
static_assert(sizeof(kCodes) - 1 == static_cast<std::size_t>(Terrain::Count));
} // namespace

char terrainCode(Terrain t) {
    const int i = static_cast<int>(t);
    return i >= 0 && i < static_cast<int>(Terrain::Count) ? kCodes[i] : '.';
}

std::optional<Terrain> terrainFromCode(char c) {
    for (int i = 0; i < static_cast<int>(Terrain::Count); ++i)
        if (kCodes[i] == c) return static_cast<Terrain>(i);
    return std::nullopt;
}

bool TerrainGrid::empty() const {
    if (cell <= 0) return true;
    for (const auto& row : rows)
        if (row.find_first_not_of('.') != std::string::npos) return false;
    return true;
}

std::optional<Terrain> TerrainGrid::at(double x, double y) const {
    if (cell <= 0 || x < 0 || y < 0) return std::nullopt;
    const auto cy = static_cast<std::size_t>(y / cell);
    const auto cx = static_cast<std::size_t>(x / cell);
    if (cy >= rows.size() || cx >= rows[cy].size()) return std::nullopt;
    return terrainFromCode(rows[cy][cx]);
}

void TerrainGrid::paint(double x, double y, int radius, std::optional<Terrain> terrain) {
    if (cell <= 0 || x < 0 || y < 0) return;
    const int cx = static_cast<int>(x / cell), cy = static_cast<int>(y / cell);
    radius = std::max(0, radius);
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy > radius * radius + radius) continue; // roughly round
            const int px = cx + dx, py = cy + dy;
            if (px < 0 || py < 0) continue;
            const auto ux = static_cast<std::size_t>(px), uy = static_cast<std::size_t>(py);
            if (!terrain && (uy >= rows.size() || ux >= rows[uy].size())) continue;
            if (uy >= rows.size()) rows.resize(uy + 1);
            if (ux >= rows[uy].size()) rows[uy].resize(ux + 1, '.');
            rows[uy][ux] = terrain ? terrainCode(*terrain) : '.';
        }
    for (auto& row : rows) row.erase(row.find_last_not_of('.') + 1);
    while (!rows.empty() && rows.back().empty()) rows.pop_back();
}

void TerrainGrid::paintCircle(double x, double y, double radius, std::optional<Terrain> terrain) {
    if (cell <= 0 || x < 0 || y < 0) return;
    paint(x, y, 0, terrain);
    const int reach = static_cast<int>(std::ceil(std::max(0.0, radius) / cell));
    const int cx = static_cast<int>(x / cell), cy = static_cast<int>(y / cell);
    for (int py = cy - reach; py <= cy + reach; ++py)
        for (int px = cx - reach; px <= cx + reach; ++px) {
            if (px < 0 || py < 0) continue;
            const double mx = (px + 0.5) * cell - x, my = (py + 0.5) * cell - y;
            if (mx * mx + my * my <= radius * radius) paint((px + 0.5) * cell, (py + 0.5) * cell, 0, terrain);
        }
}

void TerrainGrid::resample(int newCell) {
    if (newCell <= 0 || newCell == cell) return;
    if (cell <= 0) {
        cell = newCell;
        return;
    }
    std::size_t width = 0;
    for (const auto& row : rows) width = std::max(width, row.size());
    const double scale = static_cast<double>(cell) / newCell;
    const auto newRows = static_cast<std::size_t>(std::ceil(static_cast<double>(rows.size()) * scale));
    const auto newWidth = static_cast<std::size_t>(std::ceil(static_cast<double>(width) * scale));
    std::vector<std::string> out(newRows, std::string(newWidth, '.'));
    for (std::size_t y = 0; y < newRows; ++y)
        for (std::size_t x = 0; x < newWidth; ++x)
            if (const auto t = at((static_cast<double>(x) + 0.5) * newCell, (static_cast<double>(y) + 0.5) * newCell))
                out[y][x] = terrainCode(*t);
    rows = std::move(out);
    cell = newCell;
    for (auto& row : rows) row.erase(row.find_last_not_of('.') + 1);
    while (!rows.empty() && rows.back().empty()) rows.pop_back();
}

std::optional<Terrain> dominantTerrain(const TerrainGrid& grid, double ax, double ay, double bx, double by) {
    if (grid.cell <= 0) return std::nullopt;
    const double length = std::hypot(bx - ax, by - ay);
    const int samples = std::max(1, static_cast<int>(length / (grid.cell * 0.5)));
    int counts[static_cast<int>(Terrain::Count)] = {};
    bool any = false;
    for (int i = 0; i <= samples; ++i) {
        const double t = static_cast<double>(i) / samples;
        if (const auto terrain = grid.at(ax + (bx - ax) * t, ay + (by - ay) * t)) {
            ++counts[static_cast<int>(*terrain)];
            any = true;
        }
    }
    if (!any) return std::nullopt;
    int best = 0;
    for (int i = 1; i < static_cast<int>(Terrain::Count); ++i)
        if (counts[i] > counts[best]) best = i;
    return static_cast<Terrain>(best);
}

JourneyPosition journeyPosition(const std::vector<double>& legMiles, const std::vector<RouteLeg>& legs,
                                const TravelSpeeds& speeds, const JourneyOptions& options, double progressDays) {
    JourneyPosition pos;
    const double perDay = std::clamp(options.hoursPerDay, 1.0, 24.0);
    const double factor = paceFactor(options.pace);
    double left = std::max(0.0, progressDays);
    for (std::size_t i = 0; i < legs.size(); ++i) {
        const double miles = i < legMiles.size() ? legMiles[i] : 0.0;
        const bool allDay = options.shipsAllDay && legs[i].mode == TravelMode::Ship;
        const double days = legHours(miles, legs[i], speeds, factor) / (allDay ? 24.0 : perDay);
        if (left < days - 1e-9) {
            pos.leg = i;
            pos.t = days > 0 ? left / days : 0.0;
            pos.miles += miles * pos.t;
            return pos;
        }
        left -= days;
        pos.miles += miles;
    }
    pos.leg = legs.size();
    pos.t = 0;
    pos.arrived = true;
    return pos;
}

JourneyPosition positionAtMiles(const std::vector<double>& legMiles, double miles) {
    JourneyPosition pos;
    double left = std::max(0.0, miles);
    for (std::size_t i = 0; i < legMiles.size(); ++i) {
        if (left < legMiles[i] - 1e-9) {
            pos.leg = i;
            pos.t = legMiles[i] > 0 ? left / legMiles[i] : 0.0;
            pos.miles += left;
            return pos;
        }
        left -= legMiles[i];
        pos.miles += legMiles[i];
    }
    pos.leg = legMiles.size();
    pos.arrived = true;
    return pos;
}

double milesToDays(const std::vector<double>& legMiles, const std::vector<RouteLeg>& legs, const TravelSpeeds& speeds,
                   const JourneyOptions& options, double miles) {
    const double perDay = std::clamp(options.hoursPerDay, 1.0, 24.0);
    const double factor = paceFactor(options.pace);
    double left = std::max(0.0, miles), days = 0;
    for (std::size_t i = 0; i < legs.size() && i < legMiles.size() && left > 0; ++i) {
        const double part = std::min(left, legMiles[i]);
        const bool allDay = options.shipsAllDay && legs[i].mode == TravelMode::Ship;
        days += legHours(part, legs[i], speeds, factor) / (allDay ? 24.0 : perDay);
        left -= part;
    }
    return days;
}

std::string serializeLegs(const std::vector<RouteLeg>& legs) {
    std::string out;
    for (std::size_t i = 0; i < legs.size(); ++i) {
        if (i) out += "; ";
        out += std::string(terrainKey(legs[i].terrain)) + " " + travelModeKey(legs[i].mode);
    }
    return out;
}

std::vector<RouteLeg> parseLegs(const std::string& text) {
    std::vector<RouteLeg> legs;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto end = text.find(';', start);
        std::istringstream part(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
        std::string terrain, mode;
        if (part >> terrain) {
            part >> mode;
            legs.push_back({terrainFromKey(terrain), travelModeFromKey(mode)});
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return legs;
}

} // namespace dnd
