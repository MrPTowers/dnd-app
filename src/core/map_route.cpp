#include "core/map_route.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace dnd {

double routePixels(const std::vector<MapPoint>& points) {
    double total = 0;
    for (std::size_t i = 1; i < points.size(); ++i)
        total += std::hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y);
    return total;
}

int nearestPoint(const std::vector<MapPoint>& points, const MapPoint& at, double radius) {
    int best = -1;
    double bestDistance = radius;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const double d = std::hypot(points[i].x - at.x, points[i].y - at.y);
        if (d <= bestDistance) {
            bestDistance = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

int nearestLeg(const std::vector<MapPoint>& points, const MapPoint& at, double radius, MapPoint* onLeg) {
    int best = -1;
    double bestDistance = radius;
    for (std::size_t i = 1; i < points.size(); ++i) {
        const MapPoint& a = points[i - 1];
        const MapPoint& b = points[i];
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double lengthSq = dx * dx + dy * dy;
        const double t = lengthSq > 0 ? std::clamp(((at.x - a.x) * dx + (at.y - a.y) * dy) / lengthSq, 0.0, 1.0) : 0.0;
        const MapPoint closest{a.x + t * dx, a.y + t * dy};
        const double d = std::hypot(closest.x - at.x, closest.y - at.y);
        if (d <= bestDistance) {
            bestDistance = d;
            best = static_cast<int>(i - 1);
            if (onLeg) *onLeg = closest;
        }
    }
    return best;
}

double milesPerUnit(const std::string& unit) {
    const std::string u = toLower(trim(unit));
    if (u == "km" || u == "kilometer" || u == "kilometers" || u == "kilometre" || u == "kilometres") return 0.621371;
    if (u == "ft" || u == "foot" || u == "feet") return 1.0 / 5280.0;
    if (u == "m" || u == "meter" || u == "meters" || u == "metre" || u == "metres") return 0.000621371;
    if (u == "league" || u == "leagues" || u == "lg") return 3.0;
    return 1.0;
}

MapScale calibrateScale(const MapPoint& a, const MapPoint& b, double distance, const std::string& unit) {
    MapScale scale;
    scale.unit = trim(unit).empty() ? "mi" : trim(unit);
    const double pixels = routePixels({a, b});
    if (pixels > 0 && distance > 0) scale.unitsPerPixel = distance / pixels;
    return scale;
}

namespace {
// "[[World Map.png|alias]]" or "![[World Map.png]]" -> "World Map.png"; plain paths unchanged.
std::string imageTarget(std::string value) {
    value = trim(value);
    if (!value.empty() && value.front() == '!') value = value.substr(1);
    if (value.rfind("[[", 0) == 0) {
        const auto end = value.find("]]");
        value = value.substr(2, end == std::string::npos ? std::string::npos : end - 2);
        if (const auto bar = value.find('|'); bar != std::string::npos) value = value.substr(0, bar);
    }
    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
        value = value.substr(1, value.size() - 2);
    return trim(value);
}
} // namespace

std::optional<LeafletMap> parseLeafletBlock(const std::string& code) {
    LeafletMap map;
    std::istringstream in(code);
    std::string line;
    while (std::getline(in, line)) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = toLower(trim(line.substr(0, colon)));
        const std::string value = trim(line.substr(colon + 1));
        if (key == "image" && map.image.empty()) {
            map.image = imageTarget(value);
        } else if (key == "scale") {
            char* end = nullptr;
            const double v = std::strtod(value.c_str(), &end);
            if (end != value.c_str() && v > 0) map.scale = v;
        } else if (key == "unit") {
            map.unit = value;
        } else if (key == "id") {
            map.id = value;
        }
    }
    if (map.image.empty()) return std::nullopt;
    return map;
}

std::vector<LeafletMap> findLeafletMaps(const std::string& markdown) {
    std::vector<LeafletMap> maps;
    std::istringstream in(markdown);
    std::string line, block;
    bool inside = false;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (!inside && (t.rfind("```leaflet", 0) == 0 || t.rfind("~~~leaflet", 0) == 0)) {
            inside = true;
            block.clear();
        } else if (inside && (t.rfind("```", 0) == 0 || t.rfind("~~~", 0) == 0)) {
            inside = false;
            if (auto map = parseLeafletBlock(block)) maps.push_back(std::move(*map));
        } else if (inside) {
            block += line + "\n";
        }
    }
    return maps;
}

std::map<std::string, MapScale> parseMapScales(std::istream& in) {
    std::map<std::string, MapScale> scales;
    std::string line;
    while (std::getline(in, line)) {
        const auto tab1 = line.find('\t');
        const auto tab2 = tab1 == std::string::npos ? std::string::npos : line.find('\t', tab1 + 1);
        if (tab2 == std::string::npos) continue;
        MapScale scale;
        scale.unitsPerPixel = std::strtod(line.substr(tab1 + 1, tab2 - tab1 - 1).c_str(), nullptr);
        scale.unit = trim(line.substr(tab2 + 1));
        if (scale.valid() && tab1 > 0) scales[line.substr(0, tab1)] = scale;
    }
    return scales;
}

std::string serializeMapScales(const std::map<std::string, MapScale>& scales) {
    std::ostringstream out;
    out.precision(10);
    for (const auto& [path, scale] : scales)
        if (scale.valid()) out << path << '\t' << scale.unitsPerPixel << '\t' << scale.unit << '\n';
    return out.str();
}

} // namespace dnd
