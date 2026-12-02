#include "core/map_route.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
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
        } else if (key == "marker") {
            // type, lat, long, [[link]] (extra fields ignored)
            std::vector<std::string> parts;
            std::size_t start = 0;
            while (parts.size() < 4) {
                const auto comma = value.find(',', start);
                parts.push_back(
                    trim(value.substr(start, comma == std::string::npos ? std::string::npos : comma - start)));
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
            if (parts.size() >= 3) {
                LeafletMap::Marker m;
                m.type = parts[0];
                m.lat = std::strtod(parts[1].c_str(), nullptr);
                m.lng = std::strtod(parts[2].c_str(), nullptr);
                if (parts.size() >= 4) m.link = imageTarget(parts[3]);
                map.markers.push_back(m);
            }
        } else if (key == "bounds") {
            double v[4];
            int n = 0;
            const char* c = value.c_str();
            while (*c && n < 4) {
                if (std::isdigit(static_cast<unsigned char>(*c)) || *c == '-' || *c == '.') {
                    char* end = nullptr;
                    v[n++] = std::strtod(c, &end);
                    c = end;
                } else {
                    ++c;
                }
            }
            if (n == 4) {
                map.hasBounds = true;
                std::copy(v, v + 4, map.bounds);
            }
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
    if (!route.legs.empty() && route.legs.size() + 1 == route.points.size())
        out << "legs: " << serializeLegs(route.legs) << "\n";
    if (route.journey) {
        const char* paces[] = {"slow", "normal", "fast"};
        char line[160];
        std::snprintf(line, sizeof(line), "journey: day=%d progress=%.4f pace=%s hours=%g ships=%d\n", route.journeyDay,
                      route.journeyProgress, paces[std::clamp(static_cast<int>(route.journeyOptions.pace), 0, 2)],
                      route.journeyOptions.hoursPerDay, route.journeyOptions.shipsAllDay ? 1 : 0);
        out << line;
        for (const auto& entry : route.journeyLog) out << "journey-log: " << entry << "\n";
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
        if (key == "legs") route.legs = parseLegs(value);
        if (key == "journey-log") route.journeyLog.push_back(value);
        if (key == "journey") {
            route.journey = true;
            std::istringstream fields(value);
            std::string field;
            while (fields >> field) {
                const auto eq = field.find('=');
                if (eq == std::string::npos) continue;
                const std::string name = field.substr(0, eq), v = field.substr(eq + 1);
                if (name == "day")
                    route.journeyDay = std::max(1, static_cast<int>(std::strtol(v.c_str(), nullptr, 10)));
                if (name == "progress") route.journeyProgress = std::max(0.0, std::strtod(v.c_str(), nullptr));
                if (name == "pace")
                    route.journeyOptions.pace = v == "slow"   ? JourneyPace::Slow
                                                : v == "fast" ? JourneyPace::Fast
                                                              : JourneyPace::Normal;
                if (name == "hours")
                    route.journeyOptions.hoursPerDay = std::clamp(std::strtod(v.c_str(), nullptr), 1.0, 24.0);
                if (name == "ships") route.journeyOptions.shipsAllDay = v == "1";
            }
        }
    }
    if (route.map.empty() || route.points.empty()) return std::nullopt;
    if (route.stops.size() != route.points.size()) route.stops.clear();
    if (route.legs.size() + 1 != route.points.size()) route.legs.clear();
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

std::string routeNoteText(const SavedRoute& route, const MapScale& scale, const TravelSpeeds& speeds) {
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
    const bool withLegs = route.legs.size() + 1 == route.points.size();
    auto hours = [](double h) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.1f", h);
        return std::string(buffer);
    };
    if (route.points.size() >= 2) {
        body += "| Leg | From | To |";
        if (withLegs) body += " Terrain | Travel |";
        if (scale.valid()) body += withLegs ? " Miles | Hours |" : " Miles |";
        body += "\n|";
        const int columns = 3 + (withLegs ? 2 : 0) + (scale.valid() ? (withLegs ? 2 : 1) : 0);
        for (int c = 0; c < columns; ++c) body += " --- |";
        body += "\n";
        double totalHours = 0;
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            body += "| " + std::to_string(i) + " | " + stop(i - 1) + " | " + stop(i) + " |";
            const double px = routePixels({route.points[i - 1], route.points[i]});
            if (withLegs)
                body += std::string(" ") + terrainName(route.legs[i - 1].terrain) + " | " +
                        travelModeName(route.legs[i - 1].mode) + " |";
            if (scale.valid()) {
                body += " " + miles(px) + " |";
                if (withLegs) {
                    const double h = legHours(scale.miles(px), route.legs[i - 1], speeds);
                    totalHours += h;
                    body += " " + hours(h) + " |";
                }
            }
            body += "\n";
        }
        if (scale.valid()) {
            body += "\n**Total:** " + miles(routePixels(route.points)) + " miles";
            if (withLegs) body += ", " + hours(totalHours) + " hours at a normal pace";
            body += "\n";
        }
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
    if (route.journey) {
        body += "\n## Journey\n\nDay " + std::to_string(route.journeyDay) + " of the journey.\n\n";
        for (const auto& entry : route.journeyLog) body += "- " + entry + "\n";
    }
    body += "\n```dnd-route\n" + serializeRouteBlock(route) + "```\n";
    note.body = body;
    return note.serialize();
}

MapPoint leafletMarkerPixel(const LeafletMap& map, const LeafletMap::Marker& marker, double imageW, double imageH) {
    const double lat0 = map.hasBounds ? map.bounds[0] : 0, lng0 = map.hasBounds ? map.bounds[1] : 0;
    const double lat1 = map.hasBounds ? map.bounds[2] : imageH, lng1 = map.hasBounds ? map.bounds[3] : imageW;
    const double fx = lng1 != lng0 ? (marker.lng - lng0) / (lng1 - lng0) : 0;
    const double fy = lat1 != lat0 ? (marker.lat - lat0) / (lat1 - lat0) : 0;
    return {fx * imageW, (1.0 - fy) * imageH};
}

std::string serializeMapBlock(const MapPlaces& places) {
    std::string out = "map: " + places.map + "\n";
    for (const auto& p : places.places) {
        char at[64];
        std::snprintf(at, sizeof(at), "%.1f,%.1f", p.at.x, p.at.y);
        out += "place: " + p.name + " | " + at + (p.note.empty() ? "" : " | " + p.note) + "\n";
    }
    if (!places.terrain.empty()) {
        out += "terrain-cell: " + std::to_string(places.terrain.cell) + "\n";
        for (std::size_t y = 0; y < places.terrain.rows.size(); ++y)
            if (!places.terrain.rows[y].empty())
                out += "terrain: " + std::to_string(y) + " " + places.terrain.rows[y] + "\n";
    }
    return out;
}

std::optional<MapPlaces> parseMapBlock(const std::string& code) {
    MapPlaces result;
    std::istringstream in(code);
    std::string line;
    while (std::getline(in, line)) {
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = toLower(trim(line.substr(0, colon)));
        const std::string value = trim(line.substr(colon + 1));
        if (key == "map") result.map = value;
        if (key == "terrain-cell")
            result.terrain.cell = std::max(0, static_cast<int>(std::strtol(value.c_str(), nullptr, 10)));
        if (key == "terrain") {
            const auto space = value.find(' ');
            const long row = std::strtol(value.c_str(), nullptr, 10);
            if (space == std::string::npos || row < 0 || row > 100000) continue;
            auto& rows = result.terrain.rows;
            if (static_cast<std::size_t>(row) >= rows.size()) rows.resize(static_cast<std::size_t>(row) + 1);
            rows[static_cast<std::size_t>(row)] = trim(value.substr(space + 1));
        }
        if (key != "place") continue;
        const auto bar1 = value.find('|');
        if (bar1 == std::string::npos) continue;
        const auto bar2 = value.find('|', bar1 + 1);
        const std::string at =
            trim(value.substr(bar1 + 1, bar2 == std::string::npos ? std::string::npos : bar2 - bar1 - 1));
        const auto comma = at.find(',');
        if (comma == std::string::npos) continue;
        MapPlace place;
        place.name = trim(value.substr(0, bar1));
        place.at = {std::strtod(at.substr(0, comma).c_str(), nullptr), std::strtod(at.c_str() + comma + 1, nullptr)};
        if (bar2 != std::string::npos) place.note = trim(value.substr(bar2 + 1));
        if (!place.name.empty()) result.places.push_back(std::move(place));
    }
    if (result.map.empty()) return std::nullopt;
    return result;
}

std::optional<MapPlaces> findMapBlock(const std::string& markdown) {
    const auto start = markdown.find("```dnd-map");
    if (start == std::string::npos) return std::nullopt;
    const auto body = markdown.find('\n', start);
    if (body == std::string::npos) return std::nullopt;
    const auto end = markdown.find("```", body);
    return parseMapBlock(markdown.substr(body + 1, end == std::string::npos ? std::string::npos : end - body - 1));
}

std::string mapNoteText(const MapPlaces& places) {
    Note note = Note::parse("");
    note.setList("tags", {"map", "dnd-toolbox/map"});
    std::string body = "![[" + places.map + "]]\n\n";
    if (!places.places.empty()) {
        body += "## Places\n\n";
        for (const auto& p : places.places)
            body +=
                "- " + (p.note.empty() ? p.name : "[[" + p.note + (p.note == p.name ? "" : "|" + p.name) + "]]") + "\n";
        body += "\n";
    }
    body += "```dnd-map\n" + serializeMapBlock(places) + "```\n";
    note.body = body;
    return note.serialize();
}

} // namespace dnd
