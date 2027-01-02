#include "core/map_stamps.h"

#include "core/map_labels.h"
#include "core/stamp_city.h"
#include "core/stamp_city_lights.h"
#include "core/stamp_decoration.h"
#include "core/town_rows.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <tuple>
#include <unordered_map>

namespace dnd {

namespace {

constexpr double kPi = 3.14159265358979;

const std::vector<const std::vector<stamps::Stamp>*>& lists() {
    static const std::vector<const std::vector<stamps::Stamp>*> all = {
        &stamps::pieces(),     &stamps::places(), &stamps::seaThings(), &stamps::nature(),
        &stamps::decoration(), &stamps::city(),   &stamps::cityLights()};
    return all;
}

bool oneOf(const std::string& id, std::initializer_list<const char*> ids) {
    return std::any_of(ids.begin(), ids.end(), [&](const char* i) { return id == i; });
}

} // namespace

bool MapStamp::operator==(const MapStamp& o) const {
    return id == o.id && variant == o.variant && x == o.x && y == o.y && size == o.size && turn == o.turn &&
           flip == o.flip && color == o.color && layer == o.layer && ownColors == o.ownColors && wide == o.wide &&
           tall == o.tall && midX == o.midX && midY == o.midY && text == o.text && font == o.font &&
           textColor == o.textColor && name == o.name && note == o.note && showName == o.showName &&
           number == o.number && hidden == o.hidden && columns == o.columns && battles == o.battles && city == o.city &&
           windows == o.windows && lantern == o.lantern && opacity == o.opacity && shadow == o.shadow;
}

const stamps::Stamp* findStamp(const std::string& id) {
    static const auto known = [] {
        std::unordered_map<std::string, const stamps::Stamp*> all;
        for (const auto* list : lists())
            for (const auto& s : *list) all.emplace(s.id, &s);
        return all;
    }();
    const auto it = known.find(id);
    return it == known.end() ? nullptr : it->second;
}

const std::vector<StampGroup>& stampGroups() {
    static const auto all = [] {
        const auto named = [](std::initializer_list<const char*> ids) {
            std::vector<const stamps::Stamp*> out;
            for (const char* id : ids)
                if (const auto* s = findStamp(id)) out.push_back(s);
            return out;
        };
        const auto whole = [](const std::vector<stamps::Stamp>& list) {
            std::vector<const stamps::Stamp*> out;
            out.reserve(list.size());
            for (const auto& s : list) out.push_back(&s);
            return out;
        };
        return std::vector<StampGroup>{
            {"Mountains and hills",
             named({"rangepeak", "foothills", "smallhill", "smallrock", "mountain", "peak", "volcano", "hill", "rocks",
                    "crater", "tawnypeak", "crags", "mounds", "cavemouth"})},
            {"Canyon and desert", named({"canyonrocks", "spires", "rockarch", "dunes", "cacti"})},
            {"Cliffs and falls", named({"cliff", "rockwall", "rocklip", "cliffedge", "falls", "cascade"})},
            {"Trees", named({"roundtree", "firtree", "palm", "baretree", "treetops", "greattree", "grove",
                             "ancienttree", "billowtrees", "leafytrees", "autumntrees", "darkpines", "mosstrees",
                             "ovaltrees", "flattrees", "reeds"})},
            {"Houses, walls and piers",
             named({"piecehouse", "piecetower", "piecewall", "piecegate", "bridge", "pier", "dock"})},
            {"Places", whole(stamps::places())},
            {"Sea", whole(stamps::seaThings())},
            {"Creatures",
             named({"hornedserpent", "finnedserpent", "greatserpent", "octopus", "tentacles", "flyingdragon"})},
            {"Decoration", whole(stamps::decoration())}};
    }();
    return all;
}

const std::vector<StampGroup>& buildingGroups() {
    static const auto all = [] {
        const auto named = [](std::initializer_list<const char*> ids) {
            std::vector<const stamps::Stamp*> out;
            for (const char* id : ids) out.push_back(findStamp(id));
            return out;
        };
        return std::vector<StampGroup>{
            {"Homes and trade", named({"citytownhouse", "citycottage", "citymanor", "cityshop", "cityinn", "citysmithy",
                                       "citystall", "citywarehouse", "citygranary", "cityguildhall", "citymill"})},
            {"Faith and rule",
             named({"citytemple", "cityshrine", "citygraveyard", "citytownhall", "citykeep", "citybarracks",
                    "cityprison", "citylibrary", "cityschool", "citypalace", "citybaths"})},
            {"Harbor and walls", named({"citydock", "cityshipyard", "citycrane", "citylighthouse", "citygatehouse",
                                        "citytower", "citybridge", "citywoodbridge", "citydrawbridge", "citycanal"})},
            {"Open spaces", named({"cityfountain", "citystatue", "citywell", "citygarden", "cityfield", "cityfarmland",
                                   "cityarena", "citypit", "citywagon", "citytree"})}};
    }();
    return all;
}

const std::vector<const stamps::Stamp*>& lightKinds() {
    static const auto all = [] {
        std::vector<const stamps::Stamp*> out;
        for (const auto& s : stamps::cityLights()) out.push_back(&s);
        return out;
    }();
    return all;
}

int usualLayer(const std::string& id) {
    if (id == "citycanal") return kUsualLayer - 2;
    return oneOf(id, {"citybridge", "citywoodbridge", "citydrawbridge", "citygarden", "cityfield", "cityfarmland"})
               ? kUsualLayer - 1
               : kUsualLayer;
}

int turnStep(double turn) {
    const int step = static_cast<int>(std::lround(std::remainder(turn, 2 * kPi) / (2 * kPi) * kTurnSteps));
    return (step + kTurnSteps) % kTurnSteps;
}

void measureBuilding(MapStamp& s, bool above) {
    static std::mutex mutex;
    static std::map<std::tuple<std::string, int, bool, int>, stamps::Model::Box> known;
    const auto* kind = findStamp(s.id);
    if (!kind || !kind->build) return;
    const int variant = std::clamp(s.variant, 0, kind->variants - 1), step = turnStep(s.turn);
    stamps::Model::Box b;
    {
        const std::lock_guard lock(mutex);
        const auto [it, added] = known.try_emplace({s.id, variant, above, step});
        if (added) it->second = kind->bounds(variant, above, static_cast<float>(step * 2 * kPi / kTurnSteps));
        b = it->second;
    }
    s.wide = static_cast<double>(b.x1 - b.x0), s.tall = static_cast<double>(b.y1 - b.y0);
    s.midX = static_cast<double>(b.x0 + b.x1) / 2, s.midY = static_cast<double>(b.y0 + b.y1) / 2;
}

void fitPicture(MapStamp& s, double wide, double tall, const PictureCorner& corner) {
    if (s.building() && corner)
        s.midX = corner->first + wide / 2, s.midY = corner->second + tall / 2;
    else if (s.building())
        s.midX += (wide - s.wide) / 2, s.midY += (tall - s.tall) / 2; // its left and top stay
    s.wide = wide, s.tall = tall;
}

StampHome stampHome(const std::string& id) {
    if (oneOf(id, {"ship", "warship", "rowboat", "shipwreck", "whirlpool", "storm", "drowned", "hornedserpent",
                   "finnedserpent", "greatserpent", "octopus", "tentacles", "stripedboat", "ghostship", "rockwreck",
                   "searocks", "iceberg", "palewhirlpool"}))
        return StampHome::Sea;
    if (id.rfind(kOwnStamp, 0) == 0 || (id.size() > 4 && id.rfind("city", 0) == 0) ||
        oneOf(id, {"lighthouse", "bridge",  "pier",      "dock",    "port",         "falls",  "cliff",
                   "rockwall",   "rocklip", "cliffedge", "compass", "banner",       "scroll", "scalebar",
                   "smallrock",  "rocks",   "crags",     "cascade", "flyingdragon", "fogbank"}))
        return StampHome::Anywhere;
    return StampHome::Land;
}

std::vector<std::size_t> stampOrder(const std::vector<MapStamp>& all) {
    std::vector<std::size_t> order(all.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    // What stands in an open crater is in front of it, so that one counts from its far edge. Fog lies over everything.
    const auto front = [](const MapStamp& s) {
        if (s.id == "fogbank") return std::numeric_limits<double>::infinity();
        return s.id == "opencrater" ? s.y - s.tall / 2 * s.size : s.foot();
    };
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return all[a].layer != all[b].layer ? all[a].layer < all[b].layer : front(all[a]) < front(all[b]);
    });
    return order;
}

std::pair<double, double> toDrawing(const MapStamp& s, double x, double y) {
    if (s.building()) return {s.wide / 2 - s.midX + (x - s.x) / s.size, s.tall / 2 - s.midY + (y - s.y) / s.size};
    const double dx = x - s.x, dy = y - s.y, c = std::cos(s.turn), n = std::sin(s.turn);
    const double u = (dx * c + dy * n) / s.size, v = (dy * c - dx * n) / s.size;
    return {s.wide / 2 + (s.flip ? -u : u), s.tall / 2 + v};
}

std::pair<double, double> toMap(const MapStamp& s, double u, double v) {
    if (s.building()) return {s.x + (u - s.wide / 2 + s.midX) * s.size, s.y + (v - s.tall / 2 + s.midY) * s.size};
    const double a = (s.flip ? s.wide / 2 - u : u - s.wide / 2) * s.size, b = (v - s.tall / 2) * s.size;
    const double c = std::cos(s.turn), n = std::sin(s.turn);
    return {s.x + a * c - b * n, s.y + a * n + b * c};
}

std::array<std::pair<double, double>, 4> shadowCorners(const MapStamp& s, double room, bool above) {
    std::array<std::pair<double, double>, 4> out = {toMap(s, -room, -room), toMap(s, s.wide + room, -room),
                                                    toMap(s, s.wide + room, s.tall + room),
                                                    toMap(s, -room, s.tall + room)};
    const double unit = s.size;
    if (s.shadow == MapStamp::Shadow::Soft) { // all around, a little to the lower right
        for (auto& [x, y] : out) x += 5 * unit, y += 5 * unit;
        return out;
    }
    if (above) {
        const double far = std::min(14.0, std::min(s.wide, s.tall) * 0.2) * unit;
        for (auto& [x, y] : out) x += far, y += far * 0.8;
        return out;
    }
    // Laid down on the ground from its foot, away from the light: to the right, and a little up.
    const StampBox box = solidBox(s);
    const double foot = s.building() ? s.y : box.y1 - shadeRoom(s.id) * 0.9 * unit - (box.y1 - box.y0) * 0.12;
    for (auto& [x, y] : out) {
        const double high = foot - y;
        x += high * 1.2, y = foot - high * 0.53;
    }
    return out;
}

StampBox stampBox(const MapStamp& s) {
    if (s.building()) {
        const double x = s.x + s.midX * s.size, y = s.y + s.midY * s.size, w = s.wide / 2 * s.size,
                     h = s.tall / 2 * s.size;
        return {x - w, y - h, x + w, y + h};
    }
    const double c = std::fabs(std::cos(s.turn)), n = std::fabs(std::sin(s.turn));
    const double w = (s.wide * c + s.tall * n) / 2 * s.size, h = (s.wide * n + s.tall * c) / 2 * s.size;
    return {s.x - w, s.y - h, s.x + w, s.y + h};
}

double shadeRoom(const std::string& id) {
    const auto* kind = findStamp(id);
    return kind && kind->build ? static_cast<double>(kind->finish.margin) : 0;
}

StampBox solidBox(const MapStamp& s) {
    StampBox b = stampBox(s);
    if (!s.building()) return b;
    const double in = shadeRoom(s.id) * 0.9 * s.size;
    return {b.x0 + in, b.y0 + in, b.x1 - in, b.y1 - in};
}

StampBox solidBox(const std::vector<MapStamp>& all, const std::vector<std::size_t>& which) {
    StampBox out;
    bool first = true;
    for (const std::size_t i : which) {
        if (i >= all.size()) continue;
        const StampBox b = solidBox(all[i]);
        out = first ? b
                    : StampBox{std::min(out.x0, b.x0), std::min(out.y0, b.y0), std::max(out.x1, b.x1),
                               std::max(out.y1, b.y1)};
        first = false;
    }
    return out;
}

int layerPast(const std::vector<MapStamp>& all, const std::vector<std::size_t>& which, bool over) {
    int now = 0, past = 0;
    for (const std::size_t i : which) {
        const int layer = all[i].layer;
        now = now == 0 ? layer : over ? std::max(now, layer) : std::min(now, layer);
    }
    past = now;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (std::find(which.begin(), which.end(), i) != which.end()) continue;
        const StampBox box = solidBox(all[i]);
        if (std::none_of(which.begin(), which.end(), [&](std::size_t w) { return solidBox(all[w]).touches(box); }))
            continue;
        past = over ? std::max(past, all[i].layer + 1) : std::min(past, all[i].layer - 1);
    }
    return std::clamp(past, kLowestLayer, kHighestLayer);
}

void growStamp(MapStamp& s, double by, double aroundX, double aroundY) {
    s.x = aroundX + (s.x - aroundX) * by;
    s.y = aroundY + (s.y - aroundY) * by;
    s.size = std::clamp(s.size * by, kSmallestStamp, kLargestStamp);
}

void turnStamp(MapStamp& s, double by, double aroundX, double aroundY, bool corner) {
    const auto [dx, dy] = toGround(s.x - aroundX, s.y - aroundY, !corner);
    const double c = std::cos(by), n = std::sin(by);
    const auto [x, y] = toPicture(dx * c - dy * n, dx * n + dy * c, !corner);
    s.x = aroundX + x;
    s.y = aroundY + y;
    s.turn = std::remainder(s.turn + by, 2 * kPi);
    if (s.building()) measureBuilding(s, !corner);
}

void flipStamp(MapStamp& s, double aroundX) {
    s.x = 2 * aroundX - s.x;
    if (s.building()) return; // its light comes from one side
    s.turn = -s.turn;
    s.flip = !s.flip;
}

std::vector<MapStamp> scatterStamps(const WorldPaint& map, const std::vector<MapStamp>& there,
                                    const std::vector<std::vector<MapStamp>>& mix, const ScatterBrush& brush, double x,
                                    double y, std::uint32_t& seed) {
    std::vector<MapStamp> out;
    if (mix.empty()) return out;
    const auto chance = [&](int salt) { return static_cast<double>(paint::unitOf(paint::hashOf(seed, salt, 261))); };
    double widest = 0;
    for (const auto& kind : mix)
        for (const MapStamp& m : kind) widest = std::max(widest, m.wide * m.size);
    // The ones that could be in the way: of the same kinds, close by.
    std::vector<MapStamp> near;
    const double reach = brush.radius + widest * 3;
    for (const MapStamp& s : there)
        if (std::hypot(s.x - x, s.foot() - y) < reach + s.wide * s.size &&
            std::any_of(mix.begin(), mix.end(),
                        [&](const auto& kind) { return !kind.empty() && kind.front().id == s.id; }))
            near.push_back(s);
    const auto clear = [&](const MapStamp& n, const std::vector<MapStamp>& others) {
        return std::none_of(others.begin(), others.end(), [&](const MapStamp& s) {
            // Seen from above at a corner, so rows stand closer together than neighbors.
            const double dx = s.x - n.x, dy = (s.foot() - n.foot()) * 1.5;
            return std::hypot(dx, dy) < brush.spacing * (s.wide * s.size + n.wide * n.size) / 2;
        });
    };
    for (int tries = 0; tries < 40; ++tries) {
        ++seed;
        const double a = 2 * kPi * chance(1), r = brush.radius * std::sqrt(chance(2));
        const auto pick = [&](const auto& list, int salt) -> const auto& {
            return list[std::min(list.size() - 1,
                                 static_cast<std::size_t>(chance(salt) * static_cast<double>(list.size())))];
        };
        const auto& kind = pick(mix, 3);
        if (kind.empty()) continue;
        MapStamp n = pick(kind, 5);
        const double footX = x + r * std::cos(a), footY = y + r * std::sin(a);
        if (footX < 0 || footY < 0 || footX >= map.width || footY >= map.height) continue;
        if (const StampHome home = stampHome(n.id); brush.keepHome && home != StampHome::Anywhere)
            if (groundInfo(groundAt(map, footX, footY)).sea != (home == StampHome::Sea)) continue;
        n.size = std::clamp(n.size * (1 + brush.sizeVary * (2 * chance(4) - 1)), kSmallestStamp, kLargestStamp);
        if (brush.flips && chance(6) < 0.5) n.flip = !n.flip;
        n.x = footX;
        n.y = footY - n.tall / 2 * n.size;
        if (clear(n, near) && clear(n, out)) out.push_back(n);
    }
    return out;
}

void pathTravelTerrain(TerrainGrid& grid, const std::vector<MapPath>& paths) {
    if (grid.cell <= 0) return;
    // Roads last: they go over rivers, and the better one counts where two meet.
    for (const auto& [kind, terrain] : {std::pair{PathKind::River, Terrain::River},
                                        {PathKind::Trail, Terrain::Trail},
                                        {PathKind::DirtRoad, Terrain::Road},
                                        {PathKind::MainRoad, Terrain::Road},
                                        {PathKind::Canal, Terrain::River},
                                        {PathKind::DirtStreet, Terrain::Road},
                                        {PathKind::PavedStreet, Terrain::Road}})
        for (const MapPath& p : paths) {
            if (p.kind != kind) continue;
            for (const PathSpot& s : pathCurve(p.points)) {
                const auto x = static_cast<double>(s.x), y = static_cast<double>(s.y);
                if (const auto now = grid.at(x, y); now && *now != Terrain::Sea) grid.paint(x, y, 0, terrain);
            }
        }
}

void stampTravelTerrain(TerrainGrid& grid, const std::vector<MapStamp>& all) {
    if (grid.cell <= 0) return;
    for (const std::size_t i : stampOrder(all)) {
        const MapStamp& s = all[i];
        Terrain ground;
        if (oneOf(s.id, {"rangepeak", "mountain", "peak", "volcano", "crater", "tawnypeak", "crags"}))
            ground = Terrain::Mountains;
        else if (oneOf(s.id, {"foothills", "hill", "smallhill", "canyonrocks"}))
            ground = Terrain::Hills;
        else if (oneOf(s.id, {"roundtree", "firtree", "palm", "treetops", "greattree", "grove", "ancienttree",
                              "billowtrees", "leafytrees", "autumntrees", "darkpines", "mosstrees"}))
            ground = Terrain::Forest;
        else
            continue;
        // What it stands on: a flat oval around its foot. The cell under a small one always counts.
        const double rx = s.wide * s.size * 0.42, ry = std::min(rx * 0.6, s.tall * s.size * 0.42),
                     cy = s.foot() - s.tall * s.size * 0.06 - ry;
        const auto put = [&](double x, double y) {
            if (const auto now = grid.at(x, y); now && *now != Terrain::Sea) grid.paint(x, y, 0, ground);
        };
        put(s.x, cy);
        const double cell = grid.cell;
        for (double y = (std::floor((cy - ry) / cell) + 0.5) * cell; y < cy + ry; y += cell)
            for (double x = (std::floor((s.x - rx) / cell) + 0.5) * cell; x < s.x + rx; x += cell)
                if (std::hypot((x - s.x) / rx, (y - cy) / ry) < 1) put(x, y);
    }
}

std::uint32_t borderColor(int style) {
    constexpr std::array<std::uint32_t, stamps::kBorders> kColors = {0x4a3426, 0x9c3a2b, 0xb8935a};
    return style >= 0 && style < stamps::kBorders ? kColors[static_cast<std::size_t>(style)] : kColors[0];
}

struct MapUndo::Step {
    enum class Kind { Painting, Stamps, Labels, Paths, StampsAndPaths } kind = Kind::Painting;
    std::vector<MapStamp> stamps; // those on the other side of this step
    std::vector<MapLabel> labels;
    std::vector<MapPath> paths;
    std::vector<MapRegion> regions;
    std::size_t size() const { // about, in stamps
        std::size_t n = stamps.size() + labels.size();
        for (const MapPath& p : paths) n += 1 + p.points.size() / 8;
        for (const MapRegion& g : regions) n += 1 + g.points.size() / 8;
        return n;
    }
};
MapUndo::MapUndo() = default;
MapUndo::~MapUndo() = default;
MapUndo::MapUndo(MapUndo&&) noexcept = default;
MapUndo& MapUndo::operator=(MapUndo&&) noexcept = default;

void MapUndo::add(Step step) {
    done_.push_back(std::move(step));
    undone_.clear();
    std::size_t kept = 0;
    for (const Step& s : done_) kept += s.size();
    while (done_.size() > 1 && (kept > kMaxStamps || done_.size() > 1000)) {
        kept -= done_.front().size();
        done_.erase(done_.begin());
    }
}

bool MapUndo::end(const WorldPaint& map) {
    if (!paint_.end(map)) return false;
    add({Step::Kind::Painting, {}, {}, {}, {}});
    return true;
}

void MapUndo::stamps(std::vector<MapStamp> before) { add({Step::Kind::Stamps, std::move(before), {}, {}, {}}); }
void MapUndo::labels(std::vector<MapLabel> before) { add({Step::Kind::Labels, {}, std::move(before), {}, {}}); }
void MapUndo::paths(std::vector<MapPath> before, std::vector<MapRegion> regions) {
    add({Step::Kind::Paths, {}, {}, std::move(before), std::move(regions)});
}

void MapUndo::together(std::vector<MapStamp> stamps, std::vector<MapPath> paths, std::vector<MapRegion> regions) {
    add({Step::Kind::StampsAndPaths, std::move(stamps), {}, std::move(paths), std::move(regions)});
}

PaintRect MapUndo::go(WorldPaint& map, std::vector<MapStamp>& all, std::vector<MapLabel>& labels, bool back) {
    auto& from = back ? done_ : undone_;
    if (from.empty()) return {};
    Step step = std::move(from.back());
    from.pop_back();
    PaintRect changed;
    if (step.kind == Step::Kind::Stamps)
        std::swap(step.stamps, all);
    else if (step.kind == Step::Kind::Labels)
        std::swap(step.labels, labels);
    else if (step.kind == Step::Kind::Paths || step.kind == Step::Kind::StampsAndPaths) {
        if (step.kind == Step::Kind::StampsAndPaths) std::swap(step.stamps, all);
        std::swap(step.paths, map.paths);
        std::swap(step.regions, map.regions);
    } else if (back && !paint_.canUndo()) { // too long ago: the oldest strokes aren't kept
        done_.clear();
        return {};
    } else
        changed = back ? paint_.undo(map) : paint_.redo(map);
    (back ? undone_ : done_).push_back(std::move(step));
    return changed;
}

PaintRect MapUndo::undo(WorldPaint& map, std::vector<MapStamp>& all, std::vector<MapLabel>& labels) {
    return go(map, all, labels, true);
}
PaintRect MapUndo::redo(WorldPaint& map, std::vector<MapStamp>& all, std::vector<MapLabel>& labels) {
    return go(map, all, labels, false);
}

} // namespace dnd
