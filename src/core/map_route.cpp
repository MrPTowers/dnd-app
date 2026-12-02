#include "core/map_route.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

std::string serializeRouteBlock(const SavedRoute& route) {
    std::ostringstream out;
    out << "name: " << route.name << "\n";
    out << "map: " << route.map << "\n";
    if (!route.color.empty()) out << "color: " << route.color << "\n";
    out << "points:";
    for (std::size_t i = 0; i < route.points.size(); ++i) {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%s %.1f,%.1f", i ? ";" : "", route.points[i].x, route.points[i].y);
        out << buffer;
    }
    out << "\n";
    const bool anyStop = std::any_of(route.stops.begin(), route.stops.end(), [](const auto& n) { return !n.empty(); });
    if (anyStop && route.stops.size() == route.points.size()) {
        out << "stops:";
        for (std::size_t i = 0; i < route.stops.size(); ++i) out << (i ? "; " : " ") << route.stops[i];
        out << "\n";
    }
    return out.str();
}

std::optional<SavedRoute> parseRouteBlock(const std::string& code) {
    SavedRoute route;
    std::istringstream in(code);
    std::string line;
    auto split = [](const std::string& text) {
        std::vector<std::string> parts;
        std::size_t start = 0;
        while (true) {
            const auto end = text.find(';', start);
            parts.push_back(trim(text.substr(start, end == std::string::npos ? std::string::npos : end - start)));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return parts;
    };
    while (std::getline(in, line)) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = toLower(trim(line.substr(0, colon)));
        const std::string value = trim(line.substr(colon + 1));
        if (key == "name") route.name = value;
        if (key == "map") route.map = value;
        if (key == "color" || key == "colour") route.color = value;
        if (key == "points")
            for (const auto& part : split(value)) {
                const auto comma = part.find(',');
                if (comma == std::string::npos) continue;
                route.points.push_back({std::strtod(part.substr(0, comma).c_str(), nullptr),
                                        std::strtod(part.c_str() + comma + 1, nullptr)});
            }
        if (key == "stops") route.stops = split(value);
    }
    if (route.map.empty() || route.points.empty()) return std::nullopt;
    if (route.stops.size() != route.points.size()) route.stops.clear();
    return route;
}

std::optional<SavedRoute> findRouteBlock(const std::string& markdown) {
    const auto start = markdown.find("```dnd-route");
    if (start == std::string::npos) return std::nullopt;
    const auto body = markdown.find('\n', start);
    if (body == std::string::npos) return std::nullopt;
    const auto end = markdown.find("```", body);
    return parseRouteBlock(markdown.substr(body + 1, end == std::string::npos ? std::string::npos : end - body - 1));
}

std::string routeNoteText(const SavedRoute& route, const MapScale& scale) {
    Note note = Note::parse("");
    note.setList("tags", {"route", "dnd-toolbox/route"});
    note.set("map", "[[" + route.map + "]]");
    const bool named = route.stops.size() == route.points.size();
    auto stop = [&](std::size_t i) {
        if (named && !route.stops[i].empty()) return "[[" + route.stops[i] + "]]";
        return i == 0                         ? std::string("Start")
               : i + 1 == route.points.size() ? "End"
                                              : "Waypoint " + std::to_string(i + 1);
    };
    auto miles = [&](double pixels) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.1f", scale.miles(pixels));
        return std::string(buffer);
    };
    std::string body = "# " + route.name + "\n\n![[" + route.map + "]]\n\n";
    if (route.points.size() >= 2) {
        body += scale.valid() ? "| Leg | From | To | Miles |\n| --- | --- | --- | --- |\n"
                              : "| Leg | From | To |\n| --- | --- | --- |\n";
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            body += "| " + std::to_string(i) + " | " + stop(i - 1) + " | " + stop(i) + " |";
            if (scale.valid()) body += " " + miles(routePixels({route.points[i - 1], route.points[i]})) + " |";
            body += "\n";
        }
        if (scale.valid()) body += "\n**Total:** " + miles(routePixels(route.points)) + " miles\n";
    }
    std::vector<std::string> places;
    if (named)
        for (const auto& name : route.stops)
            if (!name.empty() && std::find(places.begin(), places.end(), name) == places.end()) places.push_back(name);
    if (!places.empty()) {
        body += "\n**Stops:** ";
        for (std::size_t i = 0; i < places.size(); ++i) body += (i ? ", [[" : "[[") + places[i] + "]]";
        body += "\n";
    }
    body += "\n```dnd-route\n" + serializeRouteBlock(route) + "```\n";
    note.body = body;
    return note.serialize();
}

} // namespace dnd
