#include "core/world_paint.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace dnd {

using paint::fbm;
using paint::Piece;

namespace {

const std::array<GroundInfo, kGroundCount> kGrounds = {{{"grass", "Grassland"},
                                                        {"forest", "Forest"},
                                                        {"jungle", "Jungle"},
                                                        {"savanna", "Savanna"},
                                                        {"farmland", "Farmland"},
                                                        {"swamp", "Swamp"},
                                                        {"hills", "Hills"},
                                                        {"rock", "Rock"},
                                                        {"desert", "Desert"},
                                                        {"badlands", "Badlands"},
                                                        {"tundra", "Tundra"},
                                                        {"snow", "Snow"},
                                                        {"ice", "Ice"},
                                                        {"ashen", "Ashen"},
                                                        {"wasteland", "Wasteland"},
                                                        {"pine-forest", "Pine forest"},
                                                        {"mixed-woods", "Mixed woods"},
                                                        {"snowy-mountains", "Snowy mountains"},
                                                        {"snowy-forest", "Snowy forest"},
                                                        {"autumn-forest", "Autumn forest"},
                                                        {"flower-meadow", "Flower meadow"},
                                                        {"beach", "Beach and dunes"},
                                                        {"mangrove", "Mangrove"},
                                                        {"salt-flats", "Salt flats"},
                                                        {"steppe", "Rocky steppe"},
                                                        {"enchanted-forest", "Enchanted forest"},
                                                        {"dead-forest", "Cursed forest"},
                                                        {"giant-mushrooms", "Giant mushrooms"},
                                                        {"crystal-fields", "Crystal fields"},
                                                        {"open-sea", "Open sea", true},
                                                        {"shallows", "Shallows", true},
                                                        {"deep-ocean", "Deep ocean", true},
                                                        {"coral-reef", "Coral reef", true},
                                                        {"kelp-forest", "Kelp forest", true},
                                                        {"rocky-shoals", "Rocky shoals", true},
                                                        {"pack-ice", "Pack ice", true},
                                                        {"cursed-sea", "Cursed sea", true},
                                                        {"glowing-sea", "Glowing sea", true},
                                                        {"boiling-sea", "Boiling sea", true},
                                                        {"cobbles", "Cobbles"},
                                                        {"beaten-earth", "Beaten earth"},
                                                        {"gardens", "Gardens"},
                                                        {"lava-field", "Lava field"},
                                                        {"molten-lava", "Molten lava"},
                                                        {"burnt-forest", "Burnt forest"},
                                                        {"sulfur-springs", "Sulfur springs"},
                                                        {"olive-grass", "Olive grass"},
                                                        {"dark-moss", "Dark moss"},
                                                        {"jungle-floor", "Jungle floor"},
                                                        {"pale-sand", "Pale sand"},
                                                        {"copper-sand", "Copper sand"},
                                                        {"dry-ochre", "Dry ochre"},
                                                        {"black-rock", "Black rock"},
                                                        {"gray-sea", "Gray-teal sea", true}}};

std::size_t cellAt(const WorldPaint& m, int col, int row) {
    return static_cast<std::size_t>(row) * static_cast<std::size_t>(m.cols) + static_cast<std::size_t>(col);
}

// What to draw again after the cells in a box changed: edges wander, a coast glows and little pictures reach over.
constexpr int kRedraw = 216;
PaintRect redraw(const WorldPaint& m, int c0, int r0, int c1, int r1) {
    if (c1 < c0 || r1 < r0) return {};
    const int x0 = std::max(0, c0 * kPaintCell - kRedraw), y0 = std::max(0, r0 * kPaintCell - kRedraw);
    const int x1 = std::min(m.width, (c1 + 1) * kPaintCell + kRedraw),
              y1 = std::min(m.height, (r1 + 1) * kPaintCell + kRedraw);
    return {x0, y0, x1 - x0, y1 - y0};
}

// Calls `dab` with every cell within `radius` pixels of a spot and how far it is from it (0 to 1).
PaintRect eachCell(WorldPaint& m, double x, double y, double radius, const std::function<void(int, int, double)>& dab) {
    radius = std::max(1.0, radius);
    const auto cell = [](double v) { return static_cast<int>(std::floor(v / kPaintCell)); };
    const int c0 = std::max(0, cell(x - radius)), c1 = std::min(m.cols - 1, cell(x + radius));
    const int r0 = std::max(0, cell(y - radius)), r1 = std::min(m.rows - 1, cell(y + radius));
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
            const double d = std::hypot((c + 0.5) * kPaintCell - x, (r + 0.5) * kPaintCell - y) / radius;
            if (d < 1) dab(c, r, d);
        }
    return redraw(m, c0, r0, c1, r1);
}

// The terrains a varied brush mixes in, from two noises (0..1): patches of the first, fewer of the second.
Ground companion(Ground ground, float first, float second) {
    static constexpr std::array<std::pair<Ground, Ground>, kGroundCount> kWith = {{
        {Ground::Forest, Ground::Hills},           // grass
        {Ground::Grass, Ground::Hills},            // forest
        {Ground::Swamp, Ground::Grass},            // jungle
        {Ground::Grass, Ground::Hills},            // savanna
        {Ground::Grass, Ground::Forest},           // farmland
        {Ground::Grass, Ground::Forest},           // swamp
        {Ground::Grass, Ground::Rock},             // hills
        {Ground::Hills, Ground::Snow},             // rock
        {Ground::Badlands, Ground::Savanna},       // desert
        {Ground::Desert, Ground::Rock},            // badlands
        {Ground::Snow, Ground::Rock},              // tundra
        {Ground::Tundra, Ground::Ice},             // snow
        {Ground::Snow, Ground::Snow},              // ice
        {Ground::Wasteland, Ground::LavaField},    // ashen
        {Ground::Badlands, Ground::Rock},          // wasteland
        {Ground::Grass, Ground::Rock},             // pine forest
        {Ground::Grass, Ground::Hills},            // mixed woods
        {Ground::Snow, Ground::Rock},              // snowy mountains
        {Ground::Snow, Ground::PineForest},        // snowy forest
        {Ground::Grass, Ground::MixedWoods},       // autumn forest
        {Ground::Grass, Ground::Forest},           // flower meadow
        {Ground::Grass, Ground::Desert},           // beach and dunes
        {Ground::Swamp, Ground::Jungle},           // mangrove
        {Ground::Desert, Ground::Steppe},          // salt flats
        {Ground::Grass, Ground::Hills},            // rocky steppe
        {Ground::Forest, Ground::FlowerMeadow},    // enchanted forest
        {Ground::Wasteland, Ground::Swamp},        // cursed forest
        {Ground::EnchantedForest, Ground::Swamp},  // giant mushrooms
        {Ground::Rock, Ground::Wasteland},         // crystal fields
        {Ground::DeepOcean, Ground::Shallows},     // open sea
        {Ground::OpenSea, Ground::CoralReef},      // shallows
        {Ground::OpenSea, Ground::OpenSea},        // deep ocean
        {Ground::Shallows, Ground::KelpForest},    // coral reef
        {Ground::Shallows, Ground::OpenSea},       // kelp forest
        {Ground::OpenSea, Ground::Shallows},       // rocky shoals
        {Ground::OpenSea, Ground::DeepOcean},      // pack ice
        {Ground::DeepOcean, Ground::OpenSea},      // cursed sea
        {Ground::DeepOcean, Ground::OpenSea},      // glowing sea
        {Ground::OpenSea, Ground::RockyShoals},    // boiling sea
        {Ground::Grass, Ground::Grass},            // cobbles
        {Ground::Grass, Ground::Grass},            // beaten earth
        {Ground::Grass, Ground::Grass},            // gardens
        {Ground::Ashen, Ground::MoltenLava},       // lava field
        {Ground::LavaField, Ground::LavaField},    // molten lava
        {Ground::Ashen, Ground::Wasteland},        // burnt forest
        {Ground::Wasteland, Ground::Ashen},        // sulfur springs
        {Ground::DarkMoss, Ground::DryOchre},      // olive grass
        {Ground::OliveGrass, Ground::JungleFloor}, // dark moss
        {Ground::DarkMoss, Ground::OliveGrass},    // jungle floor
        {Ground::DryOchre, Ground::CopperSand},    // pale sand
        {Ground::PaleSand, Ground::DryOchre},      // copper sand
        {Ground::OliveGrass, Ground::PaleSand},    // dry ochre
        {Ground::Ashen, Ground::Ashen},            // black rock
        {Ground::GraySea, Ground::GraySea},        // gray-teal sea
    }};
    const auto& with = kWith[static_cast<std::size_t>(ground)];
    return first < 0.33f ? with.first : second < 0.22f ? with.second : ground;
}

constexpr int kBlock = 32; // cells a side of an undo block

} // namespace

const GroundInfo& groundInfo(Ground ground) { return kGrounds[static_cast<std::size_t>(ground)]; }

PaintRect PaintRect::joined(const PaintRect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    const int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
    return {x0, y0, std::max(x + w, o.x + o.w) - x0, std::max(y + h, o.y + o.h) - y0};
}

WorldPaint newWorldPaint(int width, int height, std::uint32_t seed) {
    WorldPaint m;
    m.width = std::clamp(width, 64, 8192);
    m.height = std::clamp(height, 64, 8192);
    m.seed = seed;
    m.cols = (m.width + kPaintCell - 1) / kPaintCell;
    m.rows = (m.height + kPaintCell - 1) / kPaintCell;
    m.land.assign(static_cast<std::size_t>(m.cols) * static_cast<std::size_t>(m.rows), 0);
    return m;
}

PaintRect paintLand(WorldPaint& map, double x, double y, double radius, bool sea) {
    return eachCell(map, x, y, radius, [&](int c, int r, double d) {
        // 128, the coast, is near the brush's edge; the rest of the fade lets a rough coast wander.
        const auto v = static_cast<std::uint8_t>(std::clamp((1 - d) * 1280.0, 0.0, 255.0));
        std::uint8_t& at = map.land[cellAt(map, c, r)];
        at = sea ? std::min(at, static_cast<std::uint8_t>(255 - v)) : std::max(at, v);
    });
}

PaintRect fillLand(WorldPaint& map, const std::vector<std::pair<double, double>>& outline, bool sea) {
    if (outline.size() < 3) return {};
    int c0 = map.cols, c1 = -1, r0 = map.rows, r1 = -1;
    std::vector<double> cuts;
    for (int r = 0; r < map.rows; ++r) {
        const double y = (r + 0.5) * kPaintCell;
        cuts.clear();
        for (std::size_t i = 0; i < outline.size(); ++i) {
            const auto& a = outline[i];
            const auto& b = outline[(i + 1) % outline.size()];
            if ((a.second <= y) != (b.second <= y))
                cuts.push_back(a.first + (y - a.second) / (b.second - a.second) * (b.first - a.first));
        }
        std::sort(cuts.begin(), cuts.end());
        for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const double from = std::clamp(cuts[i] / kPaintCell - 0.5, 0.0, static_cast<double>(map.cols));
            const double to = std::clamp(cuts[i + 1] / kPaintCell - 0.5, -1.0, static_cast<double>(map.cols - 1));
            for (int c = static_cast<int>(std::ceil(from)); c <= static_cast<int>(std::floor(to)); ++c) {
                map.land[cellAt(map, c, r)] = sea ? 0 : 255;
                c0 = std::min(c0, c);
                c1 = std::max(c1, c);
                r0 = std::min(r0, r);
                r1 = std::max(r1, r);
            }
        }
    }
    return redraw(map, c0, r0, c1, r1);
}

const std::vector<std::uint8_t>& paintLayer(const WorldPaint& map, int layer) {
    if (layer < 0) return map.land;
    return layer == kSheerLayer ? map.sheer : map.covers[static_cast<std::size_t>(layer)];
}
std::vector<std::uint8_t>& paintLayer(WorldPaint& map, int layer) {
    return const_cast<std::vector<std::uint8_t>&>(paintLayer(std::as_const(map), layer));
}

PaintRect paintGround(WorldPaint& map, double x, double y, Ground ground, const PaintBrush& brush) {
    const double soft = std::clamp(brush.softness, 0.0, 1.0), most = std::clamp(brush.opacity, 0.0, 1.0);
    const bool sea = groundInfo(ground).sea;
    // Grass and open sea are what's left, so they have no layers of their own.
    const auto isRest = [](int g) {
        return g == static_cast<int>(Ground::Grass) || g == static_cast<int>(Ground::OpenSea);
    };
    return eachCell(map, x, y, brush.radius, [&](int c, int r, double d) {
        double a = std::clamp(brush.strength, 0.0, 1.0);
        if (soft > 0 && d > 1 - soft) a *= 1 - (d - (1 - soft)) / soft;
        Ground lay = ground;
        if (brush.vary) {
            const auto cx = static_cast<float>(c), cy = static_cast<float>(r);
            const auto roll = [&](std::uint32_t salt) {
                return std::clamp((fbm(map.seed + salt, cx / 20, cy / 20) - 0.2f) / 0.6f, 0.0f, 1.0f);
            };
            lay = companion(ground, roll(101), roll(111));
        }
        const std::size_t i = cellAt(map, c, r);
        const auto others = [&](const auto& edit) {
            for (int g = 0; g < kGroundCount; ++g) {
                auto& cover = map.covers[static_cast<std::size_t>(g)];
                if (!isRest(g) && groundInfo(static_cast<Ground>(g)).sea == sea && static_cast<Ground>(g) != lay &&
                    !cover.empty())
                    edit(cover[i]);
            }
        };
        const bool rest = isRest(static_cast<int>(lay));
        auto& own = map.covers[static_cast<std::size_t>(lay)];
        if (!rest && own.empty()) own.assign(map.land.size(), 0);
        if (most >= 1) {
            if (!rest) own[i] = static_cast<std::uint8_t>(std::min(255.0, std::ceil(own[i] + (255 - own[i]) * a)));
            others([&](std::uint8_t& v) { v = static_cast<std::uint8_t>(v * (1 - a)); });
            if (!map.sheer.empty() && (map.land[i] < 128) == sea)
                map.sheer[i] = static_cast<std::uint8_t>(map.sheer[i] * (1 - a));
            return;
        }
        // Up to its opacity, and what's below keeps its shares of the rest.
        int there = own.empty() ? 0 : own[i];
        if (rest) {
            there = 255;
            others([&](const std::uint8_t& v) { there -= v; });
        }
        const int top = static_cast<int>(std::lround(255 * most));
        if (a <= 0 || there >= top) return;
        const int now = std::min(top, static_cast<int>(std::ceil(there + (255 - there) * a)));
        if (!rest) own[i] = static_cast<std::uint8_t>(now);
        const double keep = static_cast<double>(255 - now) / (255 - std::max(0, there));
        others([&](std::uint8_t& v) { v = static_cast<std::uint8_t>(std::lround(v * keep)); });
        if ((map.land[i] < 128) != sea) return;
        if (map.sheer.empty()) map.sheer.assign(map.land.size(), 0);
        map.sheer[i] = std::max(map.sheer[i], static_cast<std::uint8_t>(255 * now / top));
    });
}

std::vector<PaintRect> pathsRedraw(const WorldPaint& map, const std::vector<MapPath>& was,
                                   const std::vector<MapRegion>& regionsWere) {
    std::vector<PaintRect> out;
    const auto add = [&](double x0, double y0, double x1, double y1) {
        const int left = std::clamp(static_cast<int>(std::floor(x0)), 0, map.width),
                  top = std::clamp(static_cast<int>(std::floor(y0)), 0, map.height);
        const PaintRect r{left, top, std::clamp(static_cast<int>(std::ceil(x1)), left, map.width) - left,
                          std::clamp(static_cast<int>(std::ceil(y1)), top, map.height) - top};
        if (!r.empty()) out.push_back(r);
    };
    // Trees make way, and those that do reach over from beside it; walls and towers stand up from their line.
    const auto path = [&](const MapPath& p) {
        const double more = std::max(p.width, p.widthEnd) * 5 + 100;
        const auto line = pathLine(p);
        for (std::size_t from = 0; from + 1 < line.size(); from += 40) {
            double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
            for (std::size_t i = from; i <= std::min(from + 40, line.size() - 1); ++i) {
                x0 = std::min(x0, static_cast<double>(line[i].x)), x1 = std::max(x1, static_cast<double>(line[i].x));
                y0 = std::min(y0, static_cast<double>(line[i].y)), y1 = std::max(y1, static_cast<double>(line[i].y));
            }
            add(x0 - more, y0 - more, x1 + more, y1 + more);
        }
    };
    const auto region = [&](const MapRegion& g) {
        double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        for (const auto& s : pathCurve(g.points, true)) {
            x0 = std::min(x0, static_cast<double>(s.x)), x1 = std::max(x1, static_cast<double>(s.x));
            y0 = std::min(y0, static_cast<double>(s.y)), y1 = std::max(y1, static_cast<double>(s.y));
        }
        add(x0 - 3, y0 - 3, x1 + 3, y1 + 3);
    };
    const auto differ = [](const auto& a, const auto& b, const auto& each) {
        for (const auto& one : a)
            if (std::find(b.begin(), b.end(), one) == b.end()) each(one);
    };
    differ(was, map.paths, path);
    differ(map.paths, was, path);
    // Their names and notes don't show.
    const auto same = [](const MapRegion& a, const MapRegion& b) {
        MapRegion c = a;
        c.name = b.name, c.note = b.note;
        return c == b;
    };
    const std::size_t both = std::min(regionsWere.size(), map.regions.size());
    for (std::size_t i = 0; i < std::max(regionsWere.size(), map.regions.size()); ++i) { // their order matters
        if (i < both && same(regionsWere[i], map.regions[i])) continue;
        if (i < regionsWere.size()) region(regionsWere[i]);
        if (i < map.regions.size()) region(map.regions[i]);
    }
    return out;
}

std::optional<std::pair<double, double>> seaNear(const WorldPaint& map, double x, double y, double reach) {
    const int r = static_cast<int>(std::ceil(reach)), cx = static_cast<int>(x), cy = static_cast<int>(y);
    const int x0 = std::clamp(cx - r, 0, map.width - 1), x1 = std::clamp(cx + r, 0, map.width - 1),
              y0 = std::clamp(cy - r, 0, map.height - 1), y1 = std::clamp(cy + r, 0, map.height - 1);
    WorldPaint bare; // only the coast counts
    bare.width = map.width, bare.height = map.height;
    bare.cols = map.cols, bare.rows = map.rows;
    bare.seed = map.seed, bare.rough = map.rough;
    bare.land = map.land;
    const Piece piece(bare, {x0, y0, x1 - x0 + 1, y1 - y0 + 1});
    std::optional<std::pair<double, double>> best;
    double least = reach;
    const auto look = [&](double px, double py) {
        const double d = std::hypot(px - x, py - y);
        if (d >= least || piece.shoreAt(static_cast<float>(px), static_cast<float>(py)) > -8) return;
        least = d;
        best = {px, py};
    };
    if (x >= x0 && y >= y0 && x <= x1 && y <= y1) look(x, y);
    for (int py = y0; py <= y1; py += 2)
        for (int px = x0; px <= x1; px += 2) look(px + 0.5, py + 0.5);
    return best;
}

Ground groundAt(const WorldPaint& map, double x, double y) {
    const int c = std::clamp(static_cast<int>(x) / kPaintCell, 0, map.cols - 1),
              r = std::clamp(static_cast<int>(y) / kPaintCell, 0, map.rows - 1);
    const std::size_t i = cellAt(map, c, r);
    const bool sea = map.land[i] < 128;
    Ground most = sea ? Ground::OpenSea : Ground::Grass;
    int best = 127;
    for (int g = 0; g < kGroundCount; ++g) {
        const auto& cover = map.covers[static_cast<std::size_t>(g)];
        if (cover.empty() || cover[i] <= best || kGrounds[static_cast<std::size_t>(g)].sea != sea) continue;
        best = cover[i];
        most = static_cast<Ground>(g);
    }
    return most;
}

namespace {
struct MeanColor {
    std::array<double, 3> c{};
};
// A terrain's own color, from a small piece of it painted once.
const MeanColor& meanColor(Ground ground) {
    static std::array<std::once_flag, static_cast<std::size_t>(kGroundCount)> made;
    static std::array<MeanColor, static_cast<std::size_t>(kGroundCount)> all;
    const auto n = static_cast<std::size_t>(ground);
    std::call_once(made[n], [&] {
        const auto px = groundSample(ground, PaintLook::Painted, 64, 64, false);
        for (std::size_t i = 0; i + 3 < px.size(); i += 4)
            for (std::size_t q = 0; q < 3; ++q) all[n].c[q] += px[i + q];
        for (double& q : all[n].c) q /= std::max<double>(1, static_cast<double>(px.size()) / 4);
    });
    return all[n];
}
} // namespace

std::uint32_t landColor(const WorldPaint& map, double x, double y) {
    if (x < 0 || y < 0 || x >= map.width || y >= map.height) return 0;
    const std::size_t i = cellAt(map, std::min(static_cast<int>(x) / kPaintCell, map.cols - 1),
                                 std::min(static_cast<int>(y) / kPaintCell, map.rows - 1));
    if (map.land[i] < 128) return 0;
    std::array<double, 3> sum{};
    double whole = 0;
    const auto add = [&](Ground g, double much) {
        const MeanColor& m = meanColor(g);
        for (std::size_t q = 0; q < 3; ++q) sum[q] += m.c[q] * much;
        whole += much;
    };
    for (int g = 0; g < kGroundCount; ++g) {
        const auto& cover = map.covers[static_cast<std::size_t>(g)];
        if (!cover.empty() && cover[i] > 0 && !kGrounds[static_cast<std::size_t>(g)].sea)
            add(static_cast<Ground>(g), cover[i] / 255.0);
    }
    if (whole < 1) add(Ground::Grass, 1 - whole); // bare land is grass
    std::uint32_t out = 0;
    for (const double q : sum) out = out << 8 | static_cast<std::uint32_t>(std::clamp(q / whole, 1.0, 255.0));
    return out;
}

std::vector<std::uint8_t> groundSample(Ground ground, PaintLook look, int width, int height, bool above) {
    constexpr int kAround = 64; // so that no border shows
    WorldPaint m = newWorldPaint(width + 2 * kAround, height + 2 * kAround, 7);
    m.look = look;
    m.above = above;
    if (!groundInfo(ground).sea) m.land.assign(m.land.size(), 255);
    PaintBrush b;
    b.radius = m.width + m.height;
    b.softness = 0;
    paintGround(m, m.width / 2.0, m.height / 2.0, ground, b);
    return drawWorldPaint(m, {kAround, kAround, width, height}, 1);
}

void PaintUndo::begin(const WorldPaint& map) { start_ = map; }

bool PaintUndo::end(const WorldPaint& map) {
    Stroke stroke;
    const std::vector<std::uint8_t> none(map.land.size(), 0);
    for (int layer = -1; layer <= kSheerLayer; ++layer) {
        const auto& was = paintLayer(std::as_const(start_), layer);
        const auto& is = paintLayer(map, layer);
        if (was == is || start_.land.size() != map.land.size()) continue;
        const auto& before = was.empty() ? none : was;
        const auto& after = is.empty() ? none : is;
        for (int r = 0; r < map.rows; r += kBlock)
            for (int c = 0; c < map.cols; c += kBlock) {
                Block b{layer, c, r, {}, {}};
                const int w = std::min(kBlock, map.cols - c), h = std::min(kBlock, map.rows - r);
                for (int y = r; y < r + h; ++y) {
                    const auto from = static_cast<std::ptrdiff_t>(cellAt(map, c, y));
                    b.before.insert(b.before.end(), before.begin() + from, before.begin() + from + w);
                    b.after.insert(b.after.end(), after.begin() + from, after.begin() + from + w);
                }
                if (b.before != b.after) stroke.push_back(std::move(b));
            }
    }
    start_ = {};
    if (stroke.empty()) return false;
    for (const auto& s : undone_) bytes_ -= sizeOf(s);
    undone_.clear();
    bytes_ += sizeOf(stroke);
    done_.push_back(std::move(stroke));
    while (bytes_ > kMaxBytes && done_.size() > 1) {
        bytes_ -= sizeOf(done_.front());
        done_.erase(done_.begin());
    }
    return true;
}

std::size_t PaintUndo::sizeOf(const Stroke& stroke) {
    std::size_t n = 0;
    for (const auto& b : stroke) n += b.before.size() + b.after.size() + sizeof(Block);
    return n;
}

PaintRect PaintUndo::apply(WorldPaint& map, const Stroke& stroke, bool after) {
    PaintRect out;
    for (const auto& b : stroke) {
        auto& data = paintLayer(map, b.layer);
        if (data.empty()) data.assign(map.land.size(), 0);
        const auto& from = after ? b.after : b.before;
        const int w = std::min(kBlock, map.cols - b.col), h = std::min(kBlock, map.rows - b.row);
        for (int y = 0; y < h; ++y)
            std::copy_n(from.begin() + static_cast<std::ptrdiff_t>(y) * w, w,
                        data.begin() + static_cast<std::ptrdiff_t>(cellAt(map, b.col, b.row + y)));
        out = out.joined(redraw(map, b.col, b.row, b.col + w - 1, b.row + h - 1));
    }
    return out;
}

PaintRect PaintUndo::undo(WorldPaint& map) {
    if (done_.empty()) return {};
    const PaintRect out = apply(map, done_.back(), false);
    undone_.push_back(std::move(done_.back()));
    done_.pop_back();
    return out;
}

PaintRect PaintUndo::redo(WorldPaint& map) {
    if (undone_.empty()) return {};
    const PaintRect out = apply(map, undone_.back(), true);
    done_.push_back(std::move(undone_.back()));
    undone_.pop_back();
    return out;
}

std::vector<std::uint8_t> drawWorldPaint(const WorldPaint& map, PaintRect piece, int threads) {
    const int x0 = std::clamp(piece.x, 0, map.width), y0 = std::clamp(piece.y, 0, map.height);
    piece = {x0, y0, std::clamp(piece.x + piece.w, x0, map.width) - x0,
             std::clamp(piece.y + piece.h, y0, map.height) - y0};
    if (piece.empty()) return {};
    if (threads <= 0) threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
    // Bands of whole cells, so each thread draws its own rows.
    const int bands = std::clamp(piece.h / 64, 1, threads);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(piece.w) * static_cast<std::size_t>(piece.h) * 4);
    const auto band = [&](int i) {
        const int from = piece.h * i / bands, to = piece.h * (i + 1) / bands;
        const Canvas c = Piece(map, {piece.x, piece.y + from, piece.w, to - from}).draw();
        std::copy(c.px.begin(), c.px.end(),
                  out.begin() + static_cast<std::ptrdiff_t>(from) * static_cast<std::ptrdiff_t>(piece.w) * 4);
    };
    std::vector<std::thread> workers;
    for (int i = 1; i < bands; ++i) workers.emplace_back(band, i);
    band(0);
    for (auto& w : workers) w.join();
    return out;
}

} // namespace dnd
