#include "core/map_route.h"

#include "core/campaign.h" // safeNoteName
#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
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

bool isTownScale(const MapScale& scale) { return scale.valid() && milesPerUnit(scale.unit) < 0.01; }

std::string townDistance(const MapScale& scale, double pixels) {
    const bool meters = milesPerUnit(scale.unit) > 1.0 / 2000;
    const double d = std::max(0.0, pixels * scale.unitsPerPixel);
    const double step = meters ? (d < 50 ? 1 : 5) : (d < 100 ? 5 : 10);
    std::string text = std::to_string(static_cast<long long>(std::llround(d / step) * step));
    if (text.size() > 3) text.insert(text.size() - 3, ",");
    return text + (meters ? " m" : " ft");
}

double walkMinutes(double miles, JourneyPace pace, const TravelSpeeds& speeds) {
    const double feet = pace == JourneyPace::Slow ? 200 : pace == JourneyPace::Fast ? 400 : 300;
    const double changed = speeds.of(TravelMode::Foot) / TravelSpeeds{}.of(TravelMode::Foot);
    return changed > 0 ? miles * 5280 / (feet * changed) : 0;
}

std::string walkTime(double minutes) {
    const int whole = static_cast<int>(std::lround(minutes));
    if (whole < 1) return "under a minute";
    if (whole < 60) return "about " + std::to_string(whole) + " min";
    return "about " + std::to_string(whole / 60) + " h" +
           (whole % 60 ? " " + std::to_string(whole % 60) + " min" : std::string());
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

LeafletMap::Marker leafletMarkerAt(const LeafletMap& map, MapPoint pixel, double imageW, double imageH) {
    const double lat0 = map.hasBounds ? map.bounds[0] : 0, lng0 = map.hasBounds ? map.bounds[1] : 0;
    const double lat1 = map.hasBounds ? map.bounds[2] : imageH, lng1 = map.hasBounds ? map.bounds[3] : imageW;
    LeafletMap::Marker m;
    m.type = "default";
    const double fx = imageW > 0 ? pixel.x / imageW : 0, fy = imageH > 0 ? 1.0 - pixel.y / imageH : 0;
    m.lng = lng0 + fx * (lng1 - lng0);
    m.lat = lat0 + fy * (lat1 - lat0);
    return m;
}

std::string leafletMarkerLine(const LeafletMap::Marker& marker) {
    auto number = [](double v) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.2f", v);
        std::string text = buffer;
        while (text.find('.') != std::string::npos && (text.back() == '0' || text.back() == '.')) {
            const bool dot = text.back() == '.';
            text.pop_back();
            if (dot) break;
        }
        return text;
    };
    return "marker: " + (marker.type.empty() ? std::string("default") : marker.type) + ", " + number(marker.lat) +
           ", " + number(marker.lng) + (marker.link.empty() ? "" : ", [[" + marker.link + "]]");
}

std::string setLeafletMarkers(const std::string& markdown, const std::string& image,
                              const std::vector<LeafletMap::Marker>& markers) {
    std::vector<std::string> lines;
    {
        std::size_t start = 0;
        while (start <= markdown.size()) {
            std::size_t end = markdown.find('\n', start);
            if (end == std::string::npos) end = markdown.size();
            lines.push_back(markdown.substr(start, end - start));
            start = end + 1;
        }
    }
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string t = trim(lines[i]);
        if (t.rfind("```leaflet", 0) != 0 && t.rfind("~~~leaflet", 0) != 0) continue;
        std::size_t close = i + 1;
        std::string block;
        while (close < lines.size() && trim(lines[close]).rfind("```", 0) != 0 &&
               trim(lines[close]).rfind("~~~", 0) != 0)
            block += lines[close++] + "\n";
        const auto map = parseLeafletBlock(block);
        if (!map || map->image != image || close >= lines.size()) {
            i = close;
            continue;
        }
        std::vector<std::string> out(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(i) + 1);
        bool placed = false;
        auto place = [&] {
            for (const auto& m : markers) out.push_back(leafletMarkerLine(m));
            placed = true;
        };
        for (std::size_t j = i + 1; j < close; ++j) {
            const std::string key = toLower(trim(lines[j].substr(0, lines[j].find(':'))));
            if (key == "marker") {
                if (!placed) place();
                continue;
            }
            out.push_back(lines[j]);
        }
        if (!placed) place();
        out.insert(out.end(), lines.begin() + static_cast<std::ptrdiff_t>(close), lines.end());
        std::string text;
        for (std::size_t j = 0; j < out.size(); ++j) text += out[j] + (j + 1 < out.size() ? "\n" : "");
        return text;
    }
    return markdown;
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
        std::snprintf(line, sizeof(line), "journey: day=%d miles=%.2f pace=%s hours=%g ships=%d\n", route.journeyDay,
                      route.journeyMiles, paces[std::clamp(static_cast<int>(route.journeyOptions.pace), 0, 2)],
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
                if (name == "miles") route.journeyMiles = std::max(0.0, std::strtod(v.c_str(), nullptr));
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

namespace {
// What a note's text calls a stop: its title, also when the route names it by its path. Never a link, so that routes
// stay apart from the places in Obsidian's graph (#549).
std::string stopText(const std::string& stop) { return stop.substr(stop.rfind('/') + 1); }
constexpr const char* kStopsLine = "**Stops:** ";
std::string stopsLine(const std::vector<std::string>& stops) {
    std::vector<std::string> places;
    for (const auto& s : stops)
        if (!s.empty() && std::find(places.begin(), places.end(), stopText(s)) == places.end())
            places.push_back(stopText(s));
    std::string out;
    for (const auto& name : places) out += (out.empty() ? kStopsLine : ", ") + name;
    return out;
}
} // namespace

std::string renameRouteStops(const std::string& was, const std::string& now) {
    const auto before = findRouteBlock(was), after = findRouteBlock(now);
    if (!before || !after || before->stops == after->stops || before->stops.size() != after->stops.size()) return now;
    std::map<std::string, std::string> cells;
    for (std::size_t i = 0; i < before->stops.size(); ++i)
        if (!before->stops[i].empty()) cells[stopText(before->stops[i])] = stopText(after->stops[i]);
    const std::string line = stopsLine(before->stops);
    std::string out;
    bool fence = false;
    for (std::size_t at = 0; at < now.size();) {
        const std::size_t end = std::min(now.size(), now.find('\n', at));
        std::string l = now.substr(at, end - at);
        if (trim(l).rfind("```", 0) == 0) fence = !fence;
        if (!fence && trim(l) == line) {
            l = stopsLine(after->stops);
        } else if (!fence && l.rfind("| ", 0) == 0) {
            for (std::size_t from = 2; from < l.size();) {
                const std::size_t to = l.find(" |", from);
                if (to == std::string::npos) break;
                const auto cell = cells.find(l.substr(from, to - from));
                if (cell != cells.end()) l.replace(from, to - from, cell->second);
                from += (cell != cells.end() ? cell->second.size() : to - from) + 3;
            }
        }
        out += l + (end < now.size() ? "\n" : "");
        at = end + 1;
    }
    return out;
}

std::string routeNoteText(const SavedRoute& route, const MapScale& scale, const TravelSpeeds& speeds) {
    Note note = Note::parse("");
    note.setList("tags", {"route", "dnd-toolbox/route"});
    note.set("map", "[[" + route.map + "]]");
    const bool named = route.stops.size() == route.points.size();
    auto stop = [&](std::size_t i) {
        if (named && !route.stops[i].empty()) return stopText(route.stops[i]);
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
    const bool town = isTownScale(scale);
    const bool withLegs = !town && route.legs.size() + 1 == route.points.size();
    auto hours = [](double h) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.1f", h);
        return std::string(buffer);
    };
    if (route.points.size() >= 2) {
        body += "| Leg | From | To |";
        if (withLegs) body += " Terrain | Travel |";
        if (scale.valid()) body += town ? " Distance | On foot |" : withLegs ? " Miles | Hours |" : " Miles |";
        body += "\n|";
        const int columns = 3 + (withLegs ? 2 : 0) + (scale.valid() ? (withLegs || town ? 2 : 1) : 0);
        for (int c = 0; c < columns; ++c) body += " --- |";
        body += "\n";
        double totalHours = 0;
        for (std::size_t i = 1; i < route.points.size(); ++i) {
            body += "| " + std::to_string(i) + " | " + stop(i - 1) + " | " + stop(i) + " |";
            const double px = routePixels({route.points[i - 1], route.points[i]});
            if (withLegs)
                body += std::string(" ") + terrainName(route.legs[i - 1].terrain) + " | " +
                        travelModeName(route.legs[i - 1].mode) + " |";
            if (town) {
                body += " " + townDistance(scale, px) + " | " +
                        walkTime(walkMinutes(scale.miles(px), JourneyPace::Normal, speeds)) + " |";
            } else if (scale.valid()) {
                body += " " + miles(px) + " |";
                if (withLegs) {
                    const double h = legHours(scale.miles(px), route.legs[i - 1], speeds);
                    totalHours += h;
                    body += " " + hours(h) + " |";
                }
            }
            body += "\n";
        }
        if (town) {
            const double px = routePixels(route.points);
            body += "\n**Total:** " + townDistance(scale, px) + ", " +
                    walkTime(walkMinutes(scale.miles(px), JourneyPace::Normal, speeds)) + " on foot at a normal pace\n";
        } else if (scale.valid()) {
            body += "\n**Total:** " + miles(routePixels(route.points)) + " miles";
            if (withLegs) body += ", " + hours(totalHours) + " hours at a normal pace";
            body += "\n";
        }
    }
    if (const std::string line = named ? stopsLine(route.stops) : ""; !line.empty()) body += "\n" + line + "\n";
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

const std::vector<CityLook>& cityLooks() {
    static const std::vector<CityLook> all = {{"night", "Night", "night", Weather::Plain, true},
                                              {"winter", "Winter", "winter", Weather::Winter, false},
                                              {"winter-night", "Winter night", "winter night", Weather::Winter, true},
                                              {"autumn", "Autumn", "autumn", Weather::Autumn, false},
                                              {"autumn-night", "Autumn night", "autumn night", Weather::Autumn, true},
                                              {"rain", "Rain", "rain", Weather::Rain, false},
                                              {"rain-night", "Rainy night", "rainy night", Weather::Rain, true}};
    return all;
}

const CityLook* cityLook(const std::string& key) {
    for (const CityLook& l : cityLooks())
        if (key == l.key) return &l;
    return nullptr;
}

std::string playersPicture(const std::string& image, const std::string& players, const LookPicture* look) {
    if (look && !look->players.empty()) return look->players;
    if (!players.empty()) return players;
    return look && !look->image.empty() ? look->image : image;
}

std::string serializeMapBlock(const MapPlaces& places) {
    std::string out = "map: " + places.map + "\n";
    for (const auto& p : places.places) {
        char at[64];
        std::snprintf(at, sizeof(at), "%.1f,%.1f", p.at.x, p.at.y);
        out += "place: " + p.name + " | " + at;
        const bool more = p.number > 0 || p.hidden || !p.city.empty() || !p.battles.empty();
        if (!p.note.empty() || more) out += " | " + p.note;
        if (more)
            out += " | " + std::string(p.number > 0 ? std::to_string(p.number) : "") + (p.hidden ? " hidden" : "");
        if (!p.city.empty() || !p.battles.empty()) out += " | " + p.city;
        for (const auto& battle : p.battles) out += " | " + battle;
        out += "\n";
    }
    if (!places.players.empty()) out += "players: " + places.players + "\n";
    for (const LookPicture& l : places.looks)
        if (!l.image.empty())
            out += "look: " + l.look + " | " + l.image + (l.players.empty() ? "" : " | " + l.players) + "\n";
    if (!places.town.empty()) out += "town: " + places.town + "\n";
    for (const auto& [name, id] : places.noteIds) // of the notes it does link to
        if (name == places.town || std::any_of(places.places.begin(), places.places.end(),
                                               [&, &link = name](const MapPlace& p) { return p.note == link; }))
            out.append("id: ").append(id).append(" | ").append(name).append("\n");
    if (places.hideNames) out += "names: hidden\n";
    if (places.scale.valid()) {
        char scale[48];
        std::snprintf(scale, sizeof(scale), "%.8g ", places.scale.unitsPerPixel);
        out += "scale: " + (scale + places.scale.unit) + "\n";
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
        if (key == "players") result.players = value;
        if (key == "look") {
            const auto bar = value.find('|'), next = bar == std::string::npos ? bar : value.find('|', bar + 1);
            const std::string look = trim(value.substr(0, bar));
            if (bar == std::string::npos || !cityLook(look)) continue;
            LookPicture l{look, trim(value.substr(bar + 1, next == std::string::npos ? next : next - bar - 1)), ""};
            if (next != std::string::npos) l.players = trim(value.substr(next + 1));
            if (!l.image.empty()) result.looks.push_back(std::move(l));
        }
        if (key == "town") result.town = value;
        if (key == "id")
            if (const auto bar = value.find('|'); bar != std::string::npos && validNoteId(trim(value.substr(0, bar))))
                result.noteIds[trim(value.substr(bar + 1))] = trim(value.substr(0, bar));
        if (key == "names") result.hideNames = toLower(value) == "hidden";
        if (key == "scale") {
            char* end = nullptr;
            const double perPixel = std::strtod(value.c_str(), &end);
            const std::string unit = trim(end);
            result.scale = {perPixel, unit.empty() ? "mi" : unit};
        }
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
        if (bar2 != std::string::npos) {
            const auto bar3 = value.find('|', bar2 + 1);
            place.note = trim(value.substr(bar2 + 1, bar3 == std::string::npos ? std::string::npos : bar3 - bar2 - 1));
            if (bar3 != std::string::npos) {
                place.number = std::max(0, static_cast<int>(std::strtol(value.c_str() + bar3 + 1, nullptr, 10)));
                const auto bar4 = value.find('|', bar3 + 1);
                place.hidden = value.substr(bar3, bar4 == std::string::npos ? bar4 : bar4 - bar3).find("hidden") !=
                               std::string::npos;
                for (auto bar = bar4; bar != std::string::npos;) { // the city map, then the battle maps
                    const auto next = value.find('|', bar + 1);
                    const std::string file =
                        trim(value.substr(bar + 1, next == std::string::npos ? next : next - bar - 1));
                    if (bar == bar4)
                        place.city = file;
                    else if (!file.empty())
                        place.battles.push_back(file);
                    bar = next;
                }
            }
        }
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

std::string setMapBlock(const std::string& markdown, const MapPlaces& places) {
    std::size_t at = 0;
    while (at < markdown.size()) {
        const std::size_t end = markdown.find('\n', at);
        const std::string line = trim(markdown.substr(at, end == std::string::npos ? std::string::npos : end - at));
        if (end == std::string::npos) break;
        if (line.rfind("```dnd-map", 0) == 0) {
            const std::size_t bodyStart = end + 1;
            std::size_t close = bodyStart;
            while (close < markdown.size()) {
                const std::size_t e = markdown.find('\n', close);
                const std::string l =
                    trim(markdown.substr(close, e == std::string::npos ? std::string::npos : e - close));
                if (l.rfind("```", 0) == 0) break;
                if (e == std::string::npos) return markdown; // never closed
                close = e + 1;
            }
            if (close >= markdown.size()) return markdown;
            return markdown.substr(0, bodyStart) + serializeMapBlock(places) + markdown.substr(close);
        }
        at = end + 1;
    }
    return markdown;
}

namespace {

// A place as the map calls it. Its note is in the block: a link here would tie the map to it in Obsidian's graph
// (#549).
std::string placeText(const MapPlace& p) { return p.name + (p.hidden ? std::string(" ") + kHiddenMark : ""); }

std::vector<std::string> numberedLines(const std::vector<MapPlace>& places) {
    std::vector<const MapPlace*> all;
    for (const auto& p : places)
        if (p.number > 0) all.push_back(&p);
    std::sort(all.begin(), all.end(), [](const auto* a, const auto* b) { return a->number < b->number; });
    std::vector<std::string> out;
    out.reserve(all.size());
    for (const auto* p : all) out.push_back(std::to_string(p->number) + ". " + placeText(*p));
    return out;
}

} // namespace

std::string setNoteList(const std::string& markdown, const std::string& name, const std::vector<std::string>& fresh,
                        const std::function<bool(const std::string&)>& ours) {
    std::vector<std::string> lines;
    for (std::size_t at = 0; at < markdown.size();) {
        const std::size_t end = std::min(markdown.size(), markdown.find('\n', at));
        lines.push_back(markdown.substr(at, end - at));
        at = end + 1;
    }
    const std::string heading = "## " + name;
    std::size_t head = lines.size();
    bool fence = false;
    for (std::size_t i = 0; i < lines.size() && head == lines.size(); ++i) {
        if (trim(lines[i]).rfind("```", 0) == 0) fence = !fence;
        if (!fence && trim(lines[i]) == heading) head = i;
    }
    if (head == lines.size()) {
        if (fresh.empty()) return markdown;
        // Before the map's block, which belongs at the end, or else at the end.
        const auto block = std::find_if(lines.begin(), lines.end(),
                                        [](const std::string& l) { return trim(l).rfind("```dnd-map", 0) == 0; });
        std::vector<std::string> more = {heading, ""};
        more.insert(more.end(), fresh.begin(), fresh.end());
        if (block != lines.end())
            more.emplace_back();
        else if (!lines.empty() && !trim(lines.back()).empty())
            more.insert(more.begin(), "");
        lines.insert(block, more.begin(), more.end());
    } else {
        std::size_t end = head + 1, first = 0;
        std::vector<std::string> kept;
        for (; end < lines.size() && lines[end].rfind("# ", 0) != 0 && lines[end].rfind("## ", 0) != 0 &&
               trim(lines[end]).rfind("```", 0) != 0;
             ++end) {
            if (!ours(lines[end]))
                kept.push_back(lines[end]);
            else if (first == 0)
                first = kept.size() + 1;
        }
        const bool bare = std::all_of(kept.begin(), kept.end(), [](const auto& l) { return trim(l).empty(); });
        if (first == 0) { // there was no list: right under the heading
            kept.insert(kept.begin(), "");
            first = 2;
        }
        kept.insert(kept.begin() + static_cast<std::ptrdiff_t>(first - 1), fresh.begin(), fresh.end());
        const std::size_t from = fresh.empty() && bare ? head : head + 1;
        if (fresh.empty() && bare) kept.clear();
        const auto at = lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(from),
                                    lines.begin() + static_cast<std::ptrdiff_t>(end));
        lines.insert(at, kept.begin(), kept.end());
    }
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}

namespace {

// What a list's line shows: "- [[Ravenmoor|The old town]]" -> "The old town" and "Ravenmoor".
std::pair<std::string, std::string> listedPlace(const std::string& line) {
    std::string t = trim(line);
    if (t.rfind("- ", 0) != 0) return {};
    t = trim(t.substr(2));
    const std::string hidden = kHiddenMark;
    if (t.size() > hidden.size() && t.compare(t.size() - hidden.size(), hidden.size(), hidden) == 0)
        t = trim(t.substr(0, t.size() - hidden.size()));
    if (t.rfind("[[", 0) != 0) return {t, ""};
    if (t.find("]]") != t.size() - 2) return {}; // more than the link: the user's own line
    t = t.substr(2, t.size() - 4);
    const auto bar = t.find('|');
    return {bar == std::string::npos ? t : trim(t.substr(bar + 1)), trim(t.substr(0, bar))};
}

} // namespace

std::string setNumberedList(const std::string& markdown, const std::vector<MapPlace>& places) {
    return setNoteList(markdown, kNumbersHeading, numberedLines(places), [](const std::string& line) {
        const std::size_t dot = line.find_first_not_of("0123456789");
        return dot != std::string::npos && dot > 0 && line.compare(dot, 2, ". ") == 0;
    });
}

std::string updateMapNote(const std::string& markdown, const MapPlaces& places) {
    const auto old = findMapBlock(markdown);
    if (!old) return markdown;
    const auto tags = Note::parse(markdown).tags();
    const bool ours = std::find(tags.begin(), tags.end(), "dnd-toolbox/map") != tags.end();
    std::string out = setMapBlock(markdown, places);
    std::vector<std::string> fresh;
    for (const auto& p : places.places)
        if (p.number == 0) fresh.push_back("- " + placeText(p));
    const std::string heading = std::string("## ") + kPlacesHeading;
    if (ours || out.rfind(heading + "\n", 0) == 0 || out.find("\n" + heading + "\n") != std::string::npos)
        out = setNoteList(out, kPlacesHeading, fresh, [&](const std::string& line) {
            const auto [name, link] = listedPlace(line);
            const auto same = [&, &name = name, &link = link](const MapPlace& p) {
                return !name.empty() && p.number == 0 && (p.name == name || (!link.empty() && p.note == link));
            };
            return std::any_of(old->places.begin(), old->places.end(), same) ||
                   std::any_of(places.places.begin(), places.places.end(), same);
        });
    return setNumberedList(out, places.places);
}

namespace {
constexpr const char* kCityMapKey = "city-map";
}

std::string pickedCityMap(const std::string& townNote) {
    std::string link = trim(Note::parse(townNote).get(kCityMapKey, ""));
    if (link.rfind("[[", 0) != 0) return link;
    link.erase(0, 2);
    return trim(link.substr(0, link.find_first_of("|]")));
}

std::string setPickedCityMap(const std::string& townNote, const std::string& picture) {
    Note note = Note::parse(townNote);
    if (picture.empty())
        note.remove(kCityMapKey);
    else
        note.set(kCityMapKey, "[[" + picture + "]]");
    return note.serialize();
}

std::string mapNoteName(const std::string& picture) {
    return "Map - " + safeNoteName(std::filesystem::u8path(picture).stem().u8string());
}

std::string mapNoteText(const MapPlaces& places) {
    Note note = Note::parse("");
    note.setList("tags", {"map", "dnd-toolbox/map"});
    std::string body = "![[" + places.map + "]]\n\n";
    if (std::any_of(places.places.begin(), places.places.end(), [](const auto& p) { return p.number == 0; })) {
        body += std::string("## ") + kPlacesHeading + "\n\n";
        for (const auto& p : places.places)
            if (p.number == 0) body += "- " + placeText(p) + "\n";
        body += "\n";
    }
    if (const auto numbers = numberedLines(places.places); !numbers.empty()) {
        body += std::string("## ") + kNumbersHeading + "\n\n";
        for (const auto& line : numbers) body += line + "\n";
        body += "\n";
    }
    body += "```dnd-map\n" + serializeMapBlock(places) + "```\n";
    note.body = body;
    return note.serialize();
}

} // namespace dnd
