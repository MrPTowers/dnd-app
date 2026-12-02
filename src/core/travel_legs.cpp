#include "core/travel_legs.h"

#include "core/text.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace dnd {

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
