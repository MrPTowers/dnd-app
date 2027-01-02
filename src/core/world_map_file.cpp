#include "core/world_map_file.h"
#include "core/city_scale.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

// stb's own copies for the core library, as in pdf.cpp.
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wuseless-cast"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include <stb_image.h>
#include <stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace dnd {

namespace {

constexpr const char* kMagic = "DND-WORLDMAP ";  // and the version
constexpr const char* kSheerKey = "see-through"; // the layer beside the terrains, not one of them (#550)

// Runs of one value, as painted layers mostly are: the value and how often (up to 65536, low byte first). It leaves
// the slower compressor little to do.
void packLayer(std::string& out, const std::vector<std::uint8_t>& data) {
    for (std::size_t i = 0; i < data.size();) {
        std::size_t end = i + 1;
        while (end < data.size() && data[end] == data[i] && end - i < 65536) ++end;
        const std::size_t more = end - i - 1;
        out += static_cast<char>(data[i]);
        out += static_cast<char>(more & 0xff);
        out += static_cast<char>(more >> 8);
        i = end;
    }
}

bool unpackLayer(const std::string& in, std::size_t& at, std::vector<std::uint8_t>& data, std::size_t size) {
    data.clear();
    data.reserve(size);
    while (data.size() < size) {
        if (at + 3 > in.size()) return false;
        const auto byte = [&](std::size_t i) { return static_cast<std::uint8_t>(in[at + i]); };
        const std::size_t count = 1 + byte(1) + (static_cast<std::size_t>(byte(2)) << 8);
        if (count > size - data.size()) return false;
        data.insert(data.end(), count, byte(0));
        at += 3;
    }
    return true;
}

std::string squeeze(const std::string& raw) {
    int length = 0;
    auto* data = reinterpret_cast<unsigned char*>(const_cast<char*>(raw.data()));
    unsigned char* z = stbi_zlib_compress(data, static_cast<int>(raw.size()), &length, 6);
    if (!z) return "";
    std::string out(reinterpret_cast<char*>(z), static_cast<std::size_t>(length));
    STBIW_FREE(z);
    return out;
}

std::optional<std::string> unsqueeze(const std::string& packed) {
    int length = 0;
    char* raw = stbi_zlib_decode_malloc(packed.data(), static_cast<int>(packed.size()), &length);
    if (!raw) return std::nullopt;
    std::string out(raw, static_cast<std::size_t>(length));
    stbi_image_free(raw);
    return out;
}

constexpr const char* kOldAshen = "volcanic"; // what it was called at first

bool knownLayer(const std::string& key) {
    if (key == kSheerKey || key == kOldAshen) return true;
    for (int g = 0; g < kGroundCount; ++g)
        if (groundInfo(static_cast<Ground>(g)).key == key) return true;
    return false;
}

bool knownStamp(const MapStamp& s) { return s.own() || isNumberList(s) || isLight(s.id) || findStamp(s.id) != nullptr; }

nlohmann::json stampJson(const MapStamp& s) {
    // Rounded: a hundredth of a pixel is plenty, and it keeps files with thousands of trees small.
    const auto round = [](double v, double to) { return std::round(v * to) / to; };
    nlohmann::json j = {{"id", s.id},
                        {"x", round(s.x, 100)},
                        {"y", round(s.y, 100)},
                        {"size", round(s.size, 10000)},
                        {"wide", round(s.wide, 100)},
                        {"tall", round(s.tall, 100)}};
    if (s.variant) j["variant"] = s.variant;
    if (s.turn != 0) j["turn"] = round(s.turn, 10000);
    if (s.flip) j["flip"] = true;
    if (!s.own()) j["color"] = s.color;
    if (s.layer != kUsualLayer) j["layer"] = s.layer;
    if (s.ownColors) j["ownColors"] = true;
    if (!s.text.empty()) j["text"] = s.text;
    if (!s.font.empty()) j["font"] = s.font;
    if (s.textColor) j["textColor"] = *s.textColor;
    if (!s.name.empty()) j["name"] = s.name;
    if (!s.note.empty()) j["note"] = s.note;
    if (!s.city.empty()) j["city"] = s.city;
    if (!s.battles.empty()) j["battles"] = s.battles;
    if (s.showName) j["showName"] = true;
    if (s.number > 0) j["number"] = s.number;
    if (s.hidden) j["hidden"] = true;
    if (s.opacity < 1) j["opacity"] = round(s.opacity, 100);
    if (s.shadow != MapStamp::Shadow::Usual)
        j["shadow"] = s.shadow == MapStamp::Shadow::None   ? "none"
                      : s.shadow == MapStamp::Shadow::Soft ? "soft"
                                                           : "long";
    if (s.columns > 1) j["columns"] = s.columns;
    if (s.windows != MapStamp::Windows::AsMap) j["windows"] = s.windows == MapStamp::Windows::Lit ? "lit" : "dark";
    return j;
}

MapStamp readStamp(const nlohmann::json& j) {
    MapStamp s;
    s.id = j.at("id");
    s.x = j.at("x");
    s.y = j.at("y");
    s.size = std::clamp(j.value("size", 1.0), kSmallestStamp, kLargestStamp);
    s.wide = std::clamp(j.value("wide", 100.0), 1.0, 10000.0);
    s.tall = std::clamp(j.value("tall", 100.0), 1.0, 10000.0);
    s.variant = std::max(0, j.value("variant", 0));
    s.turn = j.value("turn", 0.0);
    s.flip = j.value("flip", false);
    s.color = j.value("color", 0u) & 0xffffff;
    s.layer = std::clamp(j.value("layer", kUsualLayer), kLowestLayer, kHighestLayer);
    s.ownColors = j.value("ownColors", false);
    s.text = j.value("text", "");
    s.font = j.value("font", "");
    if (j.contains("textColor")) s.textColor = j.at("textColor").get<std::uint32_t>() & 0xffffff;
    s.name = j.value("name", "");
    s.note = j.value("note", "");
    s.city = j.value("city", "");
    s.battles = j.value("battles", std::vector<std::string>{});
    s.showName = j.value("showName", false);
    s.number = std::max(0, j.value("number", 0));
    s.hidden = j.value("hidden", false);
    s.opacity = std::clamp(j.value("opacity", 1.0), kFaintestStamp, 1.0);
    const std::string shadow = j.value("shadow", "");
    s.shadow = shadow == "none"   ? MapStamp::Shadow::None
               : shadow == "soft" ? MapStamp::Shadow::Soft
               : shadow == "long" ? MapStamp::Shadow::Long
                                  : MapStamp::Shadow::Usual;
    s.columns = std::clamp(j.value("columns", 1), 1, kMostColumns);
    const std::string windows = j.value("windows", "");
    s.windows = windows == "lit"    ? MapStamp::Windows::Lit
                : windows == "dark" ? MapStamp::Windows::Dark
                                    : MapStamp::Windows::AsMap;
    return s;
}

nlohmann::json labelJson(const MapLabel& l) {
    nlohmann::json j = {
        {"text", l.text}, {"style", l.style},     {"font", l.font}, {"x", l.x},       {"y", l.y},
        {"size", l.size}, {"spacing", l.spacing}, {"bend", l.bend}, {"turn", l.turn}, {"outlineWide", l.outlineWide}};
    if (l.color) j["color"] = *l.color;
    if (l.outline) j["outline"] = *l.outline;
    if (l.glow) j["glow"] = true;
    if (!l.note.empty()) j["note"] = l.note;
    if (!l.city.empty()) j["city"] = l.city;
    return j;
}

MapLabel readLabel(const nlohmann::json& j) {
    MapLabel l;
    l.text = j.at("text");
    l.x = j.at("x");
    l.y = j.at("y");
    l.style = j.value("style", l.style);
    l.font = j.value("font", l.font);
    l.size = std::clamp(j.value("size", l.size), kSmallestLabel, kLargestLabel);
    l.spacing = std::clamp(j.value("spacing", 0.0), kLeastSpacing, kMostSpacing);
    l.bend = std::clamp(j.value("bend", 0.0), -kMostBend, kMostBend);
    l.turn = j.value("turn", 0.0);
    l.outlineWide = std::clamp(j.value("outlineWide", 5), 0, kWidestOutline);
    l.glow = j.value("glow", false);
    l.note = j.value("note", "");
    l.city = j.value("city", "");
    if (j.contains("color")) l.color = j.at("color").get<std::uint32_t>() & 0xffffff;
    if (j.contains("outline")) l.outline = j.at("outline").get<std::uint32_t>() & 0xffffff;
    return l;
}

nlohmann::json pointsJson(const MapPoints& points) {
    auto out = nlohmann::json::array();
    for (const auto& p : points) out.push_back({std::round(p.first * 10) / 10, std::round(p.second * 10) / 10});
    return out;
}
MapPoints readPoints(const nlohmann::json& j) {
    MapPoints out;
    for (const auto& p : j) {
        // Far off the map a curve would only take time.
        const auto kept = [](double v) { return std::clamp(v, -20000.0, 30000.0); };
        out.emplace_back(kept(p.at(0)), kept(p.at(1)));
    }
    return out;
}

nlohmann::json lightsJson(const LightChoice& c) {
    nlohmann::json j = {{"kinds", c.kinds}};
    if (c.color) j["color"] = *c.color;
    return j;
}
LightChoice readLights(const nlohmann::json& j) {
    LightChoice c;
    for (const std::string& id : j.value("kinds", std::vector<std::string>{}))
        if (id == kDoorLanterns || isLight(id)) c.kinds.push_back(id);
    if (j.contains("color")) c.color = j.at("color").get<std::uint32_t>() & 0xffffff;
    return c;
}

nlohmann::json pathJson(const MapPath& p) {
    nlohmann::json j = {{"kind", pathKind(p.kind).key}, {"points", pointsJson(p.points)}, {"width", p.width}};
    if (p.kind == PathKind::River) j["widthEnd"] = p.widthEnd;
    if (p.color) j["color"] = p.color;
    if (!p.plain.empty()) j["plain"] = pointsJson(p.plain);
    if (!p.gates.empty()) j["gates"] = pointsJson(p.gates);
    if (p.lights) j["lights"] = lightsJson(*p.lights);
    if (!p.dark.empty()) j["dark"] = pointsJson(p.dark);
    return j;
}
std::optional<MapPath> readPath(const nlohmann::json& j) {
    const std::string key = j.at("kind");
    for (int k = 0; k < kPathKinds; ++k) {
        const auto kind = static_cast<PathKind>(k);
        if (key != pathKind(kind).key) continue;
        MapPath p = newPath(kind);
        p.points = readPoints(j.at("points"));
        p.width = std::clamp(j.value("width", p.width), kThinnestPath, kWidestPath);
        p.widthEnd =
            kind == PathKind::River ? std::clamp(j.value("widthEnd", p.widthEnd), kThinnestPath, kWidestPath) : p.width;
        p.color = j.value("color", p.color) & 0xffffff;
        if (j.contains("plain")) p.plain = readPoints(j.at("plain"));
        if (j.contains("gates") && kind == PathKind::Wall) p.gates = readPoints(j.at("gates"));
        if (j.contains("lights")) p.lights = readLights(j.at("lights"));
        if (j.contains("dark")) p.dark = readPoints(j.at("dark"));
        return p;
    }
    return std::nullopt; // one this version doesn't know
}

nlohmann::json regionJson(const MapRegion& g) {
    nlohmann::json j = {{"points", pointsJson(g.points)},
                        {"color", g.color},
                        {"strength", g.strength},
                        {"reach", g.reach},
                        {"onLand", g.onLand},
                        {"name", g.name}};
    if (!g.note.empty()) j["note"] = g.note;
    return j;
}
MapRegion readRegion(const nlohmann::json& j) {
    MapRegion g;
    g.points = readPoints(j.at("points"));
    g.color = j.value("color", g.color) & 0xffffff;
    g.strength = std::clamp(j.value("strength", g.strength), 0.0, 1.0);
    g.reach = std::clamp(j.value("reach", g.reach), kLeastGlow, kMostGlow);
    g.onLand = j.value("onLand", true);
    g.name = j.value("name", "");
    g.note = j.value("note", "");
    return g;
}

nlohmann::json gridJson(const TerrainGrid& grid) { return {{"cell", grid.cell}, {"rows", grid.rows}}; }

} // namespace

std::size_t worldMapHeadAt(const std::string& bytes, int* version) {
    const std::string magic = kMagic;
    if (bytes.compare(0, magic.size(), magic) != 0) return 0;
    std::size_t at = magic.size();
    int number = 0;
    for (; at < bytes.size() && at < magic.size() + 6 && bytes[at] >= '0' && bytes[at] <= '9'; ++at)
        number = number * 10 + (bytes[at] - '0');
    if (number < 1 || at >= bytes.size() || bytes[at] != '\n') return 0;
    if (version) *version = number;
    return at + 1;
}

std::vector<std::string> linkedNotes(const WorldMapFile& map) {
    std::vector<std::string> out;
    const auto add = [&](const std::string& name) {
        if (!name.empty()) out.push_back(name);
    };
    add(map.town);
    for (const auto& p : map.parts) add(p.note);
    for (const auto& s : map.stamps) add(s.note);
    for (const auto& l : map.labels) add(l.note);
    for (const auto& g : map.paint.regions) add(g.note);
    for (const auto& p : map.placed) add(p.note);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string serializeWorldMap(const WorldMapFile& map) {
    const WorldPaint& m = map.paint;
    nlohmann::json head;
    head["name"] = map.name;
    head["width"] = m.width;
    head["height"] = m.height;
    head["seed"] = m.seed;
    head["look"] = m.look == PaintLook::Ink ? "ink" : "painted";
    head["coast"] = m.coast == CoastStyle::Ripples ? "ripples"
                    : m.coast == CoastStyle::Plain ? "plain"
                    : m.coast == CoastStyle::Lines ? "lines"
                                                   : "glow";
    head["rough"] = m.rough;
    head["blend"] = m.blend;
    if (m.townUnit > 0) head["city"] = {{"view", m.above ? "above" : "corner"}, {"unit", m.townUnit}};
    if (map.scale.valid()) head["scale"] = {{"perPixel", map.scale.unitsPerPixel}, {"unit", map.scale.unit}};
    if (!map.guide.image.empty())
        head["guide"] = {{"image", map.guide.image},
                         {"x", map.guide.x},
                         {"y", map.guide.y},
                         {"w", map.guide.w},
                         {"opacity", map.guide.opacity},
                         {"visible", map.guide.visible}};
    if (!map.image.empty()) head["image"] = map.image;
    if (!map.playersImage.empty()) head["playersImage"] = map.playersImage;
    if (!map.note.empty()) head["note"] = map.note;
    if (!(map.lights == CityLights{})) {
        head["lights"] = lightsJson(map.lights.streets);
        head["lights"]["windows"] = map.lights.windows;
    }
    for (const LookPicture& l : map.looks) {
        nlohmann::json j = {{"look", l.look}};
        if (!l.image.empty()) j["image"] = l.image;
        if (!l.players.empty()) j["players"] = l.players;
        head["looks"].push_back(std::move(j));
    }
    if (!map.town.empty()) head["town"] = map.town;
    if (!map.partOf.empty()) head["partOf"] = map.partOf;
    for (const MapPart& p : map.parts) {
        nlohmann::json j = {{"x", p.x}, {"y", p.y}, {"w", p.w}, {"h", p.h}, {"map", p.map}};
        if (!p.note.empty()) j["note"] = p.note;
        head["parts"].push_back(std::move(j));
    }
    if (map.townFeet > 0) head["townFeet"] = map.townFeet;
    for (const std::string& name : linkedNotes(map))
        if (const auto id = map.noteIds.find(name); id != map.noteIds.end()) head["ids"][name] = id->second;
    if (!map.filled.empty()) head["filled"] = gridJson(map.filled);
    if (!map.stamps.empty()) {
        auto& all = head["stamps"] = nlohmann::json::array();
        for (const MapStamp& s : map.stamps) all.push_back(stampJson(s));
    }
    if (!map.labels.empty()) {
        auto& all = head["labels"] = nlohmann::json::array();
        for (const MapLabel& l : map.labels) all.push_back(labelJson(l));
    }
    if (!m.paths.empty()) {
        auto& all = head["paths"] = nlohmann::json::array();
        for (const MapPath& p : m.paths) all.push_back(pathJson(p));
    }
    if (!m.regions.empty()) {
        auto& all = head["regions"] = nlohmann::json::array();
        for (const MapRegion& g : m.regions) all.push_back(regionJson(g));
    }
    if (!map.placed.empty()) {
        auto& all = head["placed"] = nlohmann::json::array();
        for (const MapPlace& p : map.placed) {
            all.push_back({{"name", p.name}, {"note", p.note}});
            if (!p.city.empty()) all.back()["city"] = p.city;
            if (!p.battles.empty()) all.back()["battles"] = p.battles;
        }
    }
    if (map.border.style >= 0) head["border"] = {{"style", map.border.style}, {"color", map.border.color}};
    for (const auto& [name, set] : {std::pair{"hidden", &map.view.hidden}, {"locked", &map.view.locked}}) {
        if (!set->any()) continue;
        auto& out = head["view"][name] = nlohmann::json::array(); // names, and the numbers of stamps
        for (int i = 0; i < kMapLayers; ++i)
            if (set->has(static_cast<MapLayer>(i))) out.push_back(mapLayer(static_cast<MapLayer>(i)).key);
        for (int n = kLowestLayer; n <= kHighestLayer; ++n)
            if (set->has(n)) out.push_back(n);
    }
    std::string raw;
    auto& layers = head["layers"] = nlohmann::json::array();
    packLayer(raw, m.land);
    for (int g = 0; g <= kSheerLayer; ++g) {
        const auto& cover = paintLayer(m, g);
        // A layer that was painted over completely isn't worth keeping.
        if (std::all_of(cover.begin(), cover.end(), [](std::uint8_t v) { return v == 0; })) continue;
        layers.push_back(g == kSheerLayer
                             ? kSheerKey
                             : groundInfo(static_cast<Ground>(g)).key); // by name: terrains can move in the list
        packLayer(raw, cover);
    }
    const std::string preview =
        map.preview.rgb.empty() ? "" : squeeze(std::string(map.preview.rgb.begin(), map.preview.rgb.end()));
    head["preview"] = {map.preview.width, map.preview.height, preview.size()};
    const std::string data = squeeze(raw);
    head["data"] = data.size();
    return kMagic + std::to_string(kWorldMapVersion) + "\n" +
           head.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + "\n" + preview + data;
}

std::optional<WorldMapFile> parseWorldMap(const std::string& bytes, bool headOnly) {
    int version = 0;
    const std::size_t from = worldMapHeadAt(bytes, &version);
    if (from == 0) return std::nullopt;
    const auto end = bytes.find('\n', from);
    if (end == std::string::npos) return std::nullopt;
    const auto head = nlohmann::json::parse(bytes.begin() + static_cast<std::ptrdiff_t>(from),
                                            bytes.begin() + static_cast<std::ptrdiff_t>(end), nullptr, false);
    if (!head.is_object()) return std::nullopt;
    WorldMapFile map;
    map.newer = version > kWorldMapVersion;
    try {
        const int width = head.at("width"), height = head.at("height");
        map.paint = newWorldPaint(width, height, head.at("seed"));
        if (map.paint.width != width || map.paint.height != height) return std::nullopt;
        map.name = head.value("name", "");
        map.paint.look = head.value("look", "") == "ink" ? PaintLook::Ink : PaintLook::Painted;
        const std::string coast = head.value("coast", "");
        map.paint.coast = coast == "ripples" ? CoastStyle::Ripples
                          : coast == "plain" ? CoastStyle::Plain
                          : coast == "lines" ? CoastStyle::Lines
                                             : CoastStyle::Glow;
        map.paint.rough = std::clamp(head.value("rough", 0.5), 0.0, 1.0);
        map.paint.blend = std::clamp(head.value("blend", 0.75), 0.0, 1.0);
        if (const auto it = head.find("scale"); it != head.end())
            map.scale = {it->value("perPixel", 0.0), it->value("unit", "mi")};
        if (const auto it = head.find("city"); it != head.end()) {
            map.paint.above = it->value("view", "") == "above";
            map.paint.townUnit = std::clamp(it->value("unit", 3.0), kLeastTownUnit, kMostTownUnit);
        }
        if (const auto it = head.find("guide"); it != head.end()) {
            map.guide.image = it->value("image", "");
            map.guide.x = it->value("x", 0.0);
            map.guide.y = it->value("y", 0.0);
            map.guide.w = it->value("w", 0.0);
            map.guide.opacity = std::clamp(it->value("opacity", 0.4), 0.0, 1.0);
            map.guide.visible = it->value("visible", true);
        }
        map.image = head.value("image", "");
        map.playersImage = head.value("playersImage", "");
        map.note = head.value("note", "");
        if (const auto it = head.find("lights"); it != head.end())
            map.lights = {readLights(*it), std::clamp(it->value("windows", CityLights::kMostWindows), 0.0, 1.0)};
        if (const auto it = head.find("looks"); it != head.end())
            for (const auto& j : *it)
                if (cityLook(j.value("look", "")))
                    map.looks.push_back({j.value("look", ""), j.value("image", ""), j.value("players", "")});
        map.town = head.value("town", "");
        map.partOf = head.value("partOf", "");
        if (const auto it = head.find("parts"); it != head.end())
            for (const auto& j : *it)
                map.parts.push_back({j.value("x", 0.0), j.value("y", 0.0), j.value("w", 0.0), j.value("h", 0.0),
                                     j.value("map", ""), j.value("note", "")});
        map.townFeet = std::max(0.0, head.value("townFeet", 0.0));
        if (const auto it = head.find("ids"); it != head.end())
            for (const auto& [name, id] : it->items())
                if (id.is_string() && validNoteId(id.get<std::string>())) map.noteIds[name] = id.get<std::string>();
        if (const auto it = head.find("filled"); it != head.end()) {
            map.filled.cell = it->value("cell", 0);
            map.filled.rows = it->value("rows", std::vector<std::string>{});
        }
        if (const auto it = head.find("stamps"); it != head.end())
            for (const auto& j : *it) {
                if (headOnly && !isTownStamp(j.value("id", "")) && !j.contains("note")) continue;
                map.stamps.push_back(readStamp(j));
                if (!knownStamp(map.stamps.back())) map.newer = true;
                if (map.stamps.back().building()) measureBuilding(map.stamps.back(), map.paint.above);
            }
        tidyNumbers(map.stamps, map.paint);
        if (const auto it = head.find("labels"); it != head.end())
            for (const auto& j : *it)
                if (!headOnly || j.contains("note")) map.labels.push_back(readLabel(j));
        if (const auto it = head.find("paths"); it != head.end() && !headOnly)
            for (const auto& j : *it) {
                auto p = readPath(j);
                if (p) map.paint.paths.push_back(std::move(*p));
                if (!p) map.newer = true;
            }
        if (const auto it = head.find("regions"); it != head.end() && !headOnly)
            for (const auto& j : *it) map.paint.regions.push_back(readRegion(j));
        if (const auto it = head.find("placed"); it != head.end())
            for (const auto& j : *it) {
                map.placed.push_back({j.value("name", ""), {}, j.value("note", "")});
                map.placed.back().city = j.value("city", "");
                map.placed.back().battles = j.value("battles", std::vector<std::string>{});
            }
        if (const auto it = head.find("border"); it != head.end())
            map.border = {it->value("style", -1), it->value("color", map.border.color) & 0xffffff};
        if (const auto it = head.find("view"); it != head.end())
            for (const auto& [name, set] : {std::pair{"hidden", &map.view.hidden}, {"locked", &map.view.locked}})
                for (const auto& j : it->value(name, nlohmann::json::array())) {
                    if (j.is_number_integer()) {
                        if (const int n = j; n >= kLowestLayer && n <= kHighestLayer) set->numbers |= 1u << n;
                        continue;
                    }
                    for (int i = 0; i < kMapLayers; ++i)
                        if (j == mapLayer(static_cast<MapLayer>(i)).key) set->layers |= 1u << i;
                }
        for (const std::string key : head.at("layers"))
            if (!knownLayer(key)) map.newer = true; // it's left out
        const auto& shot = head.at("preview");
        const std::size_t shotSize = shot.at(2), dataSize = head.at("data"), start = end + 1;
        if (shotSize > bytes.size() - start || dataSize != bytes.size() - start - shotSize) return std::nullopt;
        if (shotSize > 0) {
            const auto rgb = unsqueeze(bytes.substr(start, shotSize));
            const int w = shot.at(0), h = shot.at(1);
            if (rgb && w > 0 && h > 0 && rgb->size() == static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3)
                map.preview = {w, h, {rgb->begin(), rgb->end()}};
        }
        if (headOnly) {
            map.paint.land.clear();
            return map;
        }
        const auto raw = unsqueeze(bytes.substr(start + shotSize));
        if (!raw) return std::nullopt;
        const std::size_t cells = map.paint.land.size();
        std::size_t at = 0;
        if (!unpackLayer(*raw, at, map.paint.land, cells)) return std::nullopt;
        for (std::string key : head.at("layers")) {
            if (key == kOldAshen) key = "ashen";
            std::vector<std::uint8_t> cover;
            if (!unpackLayer(*raw, at, cover, cells)) return std::nullopt;
            if (key == kSheerKey) map.paint.sheer = cover;
            for (int g = 0; g < kGroundCount; ++g)
                if (groundInfo(static_cast<Ground>(g)).key == key)
                    map.paint.covers[static_cast<std::size_t>(g)] = cover;
        }
    } catch (const nlohmann::json::exception&) {
        return std::nullopt;
    }
    return map;
}

std::pair<int, int> worldMapPixels(MapSize size, MapShape shape) {
    // Exactly 3:2, and in 16s, so that the smaller copies shown when zoomed out divide evenly.
    const int side = size == MapSize::Small ? 2064 : size == MapSize::Medium ? 4080 : 6144, other = side / 3 * 2;
    if (shape == MapShape::Square) return {side, side};
    return shape == MapShape::Wide ? std::pair{side, other} : std::pair{other, side};
}

double townUnit(const MapScale& scale) {
    if (!scale.valid()) return 0;
    return std::clamp(1.5 / (scale.miles(1) * 5280), kLeastTownUnit, kMostTownUnit);
}

Terrain travelTerrain(Ground ground) {
    if (groundInfo(ground).sea) return Terrain::Sea;
    switch (ground) {
    case Ground::Forest:
    case Ground::Jungle:
    case Ground::PineForest:
    case Ground::MixedWoods:
    case Ground::AutumnForest:
    case Ground::EnchantedForest:
    case Ground::DeadForest:
    case Ground::BurntForest:
    case Ground::GiantMushrooms: return Terrain::Forest;
    case Ground::Hills:
    case Ground::LavaField:
    case Ground::BlackRock:
    case Ground::Badlands: return Terrain::Hills;
    case Ground::Rock:
    case Ground::SnowyMountains:
    case Ground::MoltenLava: return Terrain::Mountains;
    case Ground::Swamp:
    case Ground::Mangrove: return Terrain::Swamp;
    case Ground::Desert:
    case Ground::PaleSand:
    case Ground::CopperSand:
    case Ground::SaltFlats: return Terrain::Desert;
    case Ground::Tundra:
    case Ground::Snow:
    case Ground::Ice:
    case Ground::SnowyForest: return Terrain::Arctic;
    default: return Terrain::Open;
    }
}

TerrainGrid travelTerrainGrid(const WorldPaint& map, int cell) {
    TerrainGrid grid;
    grid.cell = std::max(cell, kPaintCell);
    for (int y = grid.cell / 2; y < map.height; y += grid.cell)
        for (int x = grid.cell / 2; x < map.width; x += grid.cell)
            grid.paint(x, y, 0, travelTerrain(groundAt(map, x, y)));
    return grid;
}

TerrainGrid travelTerrainGrid(const WorldMapFile& map, int cell) {
    TerrainGrid grid = travelTerrainGrid(map.paint, cell);
    stampTravelTerrain(grid, map.stamps);
    pathTravelTerrain(grid, map.paint.paths);
    return grid;
}

TerrainGrid mergeTravelTerrain(const TerrainGrid& now, const TerrainGrid& filled, const TerrainGrid& fresh) {
    if (now.empty()) return fresh;
    TerrainGrid out = now;
    const int cell = out.cell;
    std::size_t cols = 0;
    for (const auto& row : fresh.rows) cols = std::max(cols, row.size());
    const double width = static_cast<double>(cols) * fresh.cell,
                 height = static_cast<double>(fresh.rows.size()) * fresh.cell;
    for (double y = cell / 2.0; y < height; y += cell)
        for (double x = cell / 2.0; x < width; x += cell) {
            const auto stands = now.at(x, y);
            if (!stands || stands == filled.at(x, y)) out.paint(x, y, 0, fresh.at(x, y));
        }
    return out;
}

std::string encodeMapPng(const std::vector<std::uint8_t>& rgba, int width, int height) {
    const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (rgba.size() != pixels * 4) return "";
    std::vector<std::uint8_t> rgb(pixels * 3);
    for (std::size_t i = 0; i < pixels; ++i) std::copy_n(&rgba[i * 4], 3, &rgb[i * 3]);
    int length = 0;
    unsigned char* png = stbi_write_png_to_mem(rgb.data(), width * 3, width, height, 3, &length);
    if (!png) return "";
    std::string out(reinterpret_cast<char*>(png), static_cast<std::size_t>(length));
    STBIW_FREE(png);
    return out;
}

stamps::Model::Picture decodePng(const std::string& bytes) {
    stamps::Model::Picture out;
    int w = 0, h = 0, channels = 0;
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.data());
    const int size = static_cast<int>(std::min<std::size_t>(bytes.size(), 256u << 20));
    // Not one that would fill the memory.
    if (!stbi_info_from_memory(data, size, &w, &h, &channels) || w <= 0 || h <= 0 || w > 16384 || h > 16384) return out;
    unsigned char* px = stbi_load_from_memory(data, size, &w, &h, &channels, 4);
    if (!px) return out;
    out.w = w, out.h = h;
    out.rgba.assign(px, px + static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    stbi_image_free(px);
    return out;
}

} // namespace dnd
