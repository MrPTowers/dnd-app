#include "core/town_rows.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>

namespace dnd {

namespace {

constexpr double kPi = 3.14159265358979;
constexpr double kTurn = 0.70710678, kUp = 0.5736; // as the stamps are seen (stamp_model.cpp)

struct P {
    double x = 0, y = 0;
};
P operator+(P a, P b) { return {a.x + b.x, a.y + b.y}; }
P operator-(P a, P b) { return {a.x - b.x, a.y - b.y}; }
P operator*(P a, double f) { return {a.x * f, a.y * f}; }
double dot(P a, P b) { return a.x * b.x + a.y * b.y; }
double length(P a) { return std::hypot(a.x, a.y); }
P normal(P a) {
    const double l = length(a);
    return l > 1e-9 ? a * (1 / l) : P{1, 0};
}
P left(P d) { return {d.y, -d.x}; } // of a direction, as the map shows it

stamps::Model::Box planOf(const std::string& id, int variant) {
    static std::mutex mutex;
    static std::map<std::pair<std::string, int>, stamps::Model::Box> known;
    const std::lock_guard lock(mutex);
    const auto [it, added] = known.try_emplace({id, variant});
    if (added)
        if (const auto* kind = findStamp(id)) it->second = kind->plan(variant);
    return it->second;
}

using Quad = std::array<P, 4>;
Quad quadOf(P at, double turn, const stamps::Model::Box& b, double more = 0) {
    const P u{std::cos(turn), std::sin(turn)}, v{-u.y, u.x};
    const auto corner = [&](float x, float y, double sx, double sy) {
        return at + u * (static_cast<double>(x) + sx * more) + v * (static_cast<double>(y) + sy * more);
    };
    return {corner(b.x0, b.y0, -1, -1), corner(b.x1, b.y0, 1, -1), corner(b.x1, b.y1, 1, 1), corner(b.x0, b.y1, -1, 1)};
}
bool overlap(const Quad& a, const Quad& b) { // of two rectangles: no line between them
    for (const Quad* q : {&a, &b})
        for (std::size_t i = 0; i < 2; ++i) {
            const P n = normal((*q)[i + 1] - (*q)[i]);
            double a0 = 1e18, a1 = -1e18, b0 = 1e18, b1 = -1e18;
            for (const P& p : a) a0 = std::min(a0, dot(p, n)), a1 = std::max(a1, dot(p, n));
            for (const P& p : b) b0 = std::min(b0, dot(p, n)), b1 = std::max(b1, dot(p, n));
            if (a1 <= b0 || b1 <= a0) return false;
        }
    return true;
}

// How far a place is inside an outline; less than 0 outside.
double inside(const std::vector<P>& around, P p) {
    bool in = false;
    double near = 1e18;
    for (std::size_t i = 0; i < around.size(); ++i) {
        const P a = around[i], b = around[(i + 1) % around.size()], d = b - a;
        if ((a.y <= p.y) != (b.y <= p.y) && p.x < a.x + (p.y - a.y) / (b.y - a.y) * d.x) in = !in;
        const double t = std::clamp(dot(p - a, d) / std::max(1e-9, dot(d, d)), 0.0, 1.0);
        near = std::min(near, length(p - (a + d * t)));
    }
    return in ? near : -near;
}

struct House {
    std::string id;
    int variant = 0;
    P at;
    double turn = 0;
    Quad ground; // a little less than it stands on, so that neighbors may touch
};

class Builder {
public:
    Builder(const HouseMix& mix, const TownView& view, std::uint32_t seed) : mix_(mix), view_(view), seed_(seed) {
        for (const auto& [id, often] : mix.kinds) {
            const auto* kind = findStamp(id);
            if (!kind || often <= 0) continue;
            all_ += often;
            for (int v = 0; v < kind->variants; ++v) {
                const auto b = planOf(id, v);
                deepest_ = std::max(deepest_, static_cast<double>(b.y1 - b.y0));
                narrowest_ = std::min(narrowest_, static_cast<double>(b.x1 - b.x0));
            }
        }
    }
    bool empty() const { return all_ <= 0; }
    double deepest() const { return deepest_; }

    void around(std::vector<P> outline) { outline_ = std::move(outline); }
    double chance() { return static_cast<double>(paint::unitOf(paint::hashOf(seed_, ++count_, 263))); }

    // Puts one there if there's room. In a row nothing keeps it from standing in what was there before.
    bool put(const std::string& id, int variant, P at, double turn, double room = 0) {
        const auto b = planOf(id, variant);
        const Quad q = quadOf(at, turn, b, -0.4), wide = quadOf(at, turn, b, room - 0.4);
        if (!outline_.empty())
            for (std::size_t i = 0; i < 4; ++i)
                for (const double t : {0.0, 0.5}) // the corners, and the middles of its sides
                    if (inside(outline_, q[i] + (q[(i + 1) % 4] - q[i]) * t) < -0.1) return false;
        const double far = length(wide[2] - wide[0]) / 2;
        for (const House& h : houses_) {
            const P apart = (h.ground[0] + h.ground[2] - wide[0] - wide[2]) * 0.5;
            if (length(apart) < far + length(h.ground[2] - h.ground[0]) / 2 && overlap(wide, h.ground)) return false;
        }
        houses_.push_back({id, variant, at, turn, q});
        return true;
    }

    std::pair<std::string, int> pick(double narrowerThan = 1e9) {
        for (int tries = 0; tries < 24; ++tries) {
            double r = chance() * all_;
            for (const auto& [id, often] : mix_.kinds) {
                const auto* kind = findStamp(id);
                if (!kind || often <= 0) continue;
                r -= often;
                if (r > 0) continue;
                int v = std::min(kind->variants - 1, static_cast<int>(chance() * kind->variants));
                if (last_ == std::pair(id, v)) v = (v + 1) % kind->variants; // no twins side by side
                const auto b = planOf(id, v);
                if (static_cast<double>(b.x1 - b.x0) > narrowerThan) break;
                return {id, v};
            }
        }
        return {"", 0};
    }

    // Along a line on the ground, looking to its left; returns how deep the deepest is. `centered`: what's left over
    // is shared between both ends.
    double row(const std::vector<P>& line, bool centered) {
        std::vector<double> along{0};
        for (std::size_t i = 1; i < line.size(); ++i) along.push_back(along.back() + length(line[i] - line[i - 1]));
        const double whole = along.back();
        const auto at = [&](double s) {
            const auto i = static_cast<std::size_t>(
                std::clamp<std::ptrdiff_t>(std::upper_bound(along.begin(), along.end(), s) - along.begin(), 1,
                                           static_cast<std::ptrdiff_t>(line.size()) - 1));
            const double t = (s - along[i - 1]) / std::max(1e-9, along[i] - along[i - 1]);
            return line[i - 1] + (line[i] - line[i - 1]) * t;
        };
        const Mark before = mark();
        double deep = 0;
        const auto fill = [&](double s) {
            double end = 0;
            while (s + narrowest_ <= whole + 0.01) {
                const auto [id, v] = pick(whole - s + 0.01);
                if (id.empty()) break;
                const auto b = planOf(id, v);
                const double w = static_cast<double>(b.x1 - b.x0);
                const P from = at(s), to = at(s + w), d = normal(to - from), n = left(d);
                double bent = 0; // where the line bends towards the houses
                for (std::size_t i = 0; i < line.size(); ++i)
                    if (along[i] > s && along[i] < s + w) bent = std::max(bent, -dot(line[i] - from, n));
                const double turn = std::atan2(-n.x, n.y);
                const P x{std::cos(turn), std::sin(turn)};
                const P place = (from + to) * 0.5 - x * (static_cast<double>(b.x0 + b.x1) / 2) -
                                n * (static_cast<double>(b.y1) + bent);
                if (!put(id, v, place, turn)) {
                    s += 1.5;
                    continue;
                }
                last_ = {id, v};
                deep = std::max(deep, static_cast<double>(b.y1 - b.y0) + bent);
                end = s + w;
                s = end + mix_.gap * (0.6 + 0.8 * chance());
            }
            return end;
        };
        const double end = fill(0);
        if (centered && end > 0 && whole - end > 1) { // the same ones again, from a little further on
            back(before);
            fill((whole - end) / 2);
        }
        return deep;
    }

    struct Mark {
        std::size_t houses;
        int count;
    };
    Mark mark() const { return {houses_.size(), count_}; }
    void back(const Mark& m) { houses_.resize(m.houses), count_ = m.count; }

    std::vector<MapStamp> done() const {
        std::vector<MapStamp> out;
        out.reserve(houses_.size());
        for (const House& h : houses_) {
            MapStamp s;
            s.id = h.id;
            s.variant = h.variant;
            s.color = findStamp(h.id)->color;
            s.size = std::clamp(view_.unit, kSmallestStamp, kLargestStamp);
            s.layer = usualLayer(h.id);
            const auto [x, y] = toPicture(h.at.x * view_.unit, h.at.y * view_.unit, view_.above);
            s.x = x, s.y = y;
            s.turn = h.turn;
            measureBuilding(s, view_.above);
            out.push_back(std::move(s));
        }
        return out;
    }

private:
    const HouseMix& mix_;
    const TownView& view_;
    std::uint32_t seed_;
    int count_ = 0;
    double all_ = 0, deepest_ = 0, narrowest_ = 1e9;
    std::pair<std::string, int> last_;
    std::vector<P> outline_;
    std::vector<House> houses_;
};

std::vector<P> onGround(const MapPoints& points, const TownView& view) {
    std::vector<P> out;
    for (const auto& p : points) {
        const auto [x, y] = toGround(p.first / view.unit, p.second / view.unit, view.above);
        if (out.empty() || length(P{x, y} - out.back()) > 0.05) out.push_back({x, y});
    }
    return out;
}

int outsideOf(const std::vector<PathSpot>& line) { // the side of a closed line that isn't in it
    double area = 0;
    for (std::size_t i = 0; i + 1 < line.size(); ++i)
        area += static_cast<double>(line[i].x) * static_cast<double>(line[i + 1].y) -
                static_cast<double>(line[i + 1].x) * static_cast<double>(line[i].y);
    return area > 0 ? -1 : 1;
}

void rowsAcross(Builder& b, const std::vector<P>& around) {
    P d{1, 0};
    double longest = 0;
    for (std::size_t i = 0; i < around.size(); ++i) {
        const P side = around[(i + 1) % around.size()] - around[i];
        if (length(side) > longest) longest = length(side), d = normal(side);
    }
    const P n = left(d); // rows lie across it
    double u0 = 1e18, u1 = -1e18, v0 = 1e18, v1 = -1e18;
    for (const P& p : around)
        u0 = std::min(u0, dot(p, d)), u1 = std::max(u1, dot(p, d)), v0 = std::min(v0, dot(p, n)),
        v1 = std::max(v1, dot(p, n));
    constexpr double kAlley = 5;
    // Two rows with their backs to each other, then an alley.
    for (double v = v1; v > v0;) {
        const double first = b.row({d * u0 + n * v, d * u1 + n * v}, false);
        if (first <= 0) {
            v -= 3;
            continue;
        }
        const double back = v - first - 0.5;
        double front = std::max(back - b.deepest(), v0 + 0.01), second = 0;
        // Laid once to see how deep it gets, then again with its backs against the others'.
        for (int again = 0; again < 2 && back - v0 > 4; ++again) {
            const Builder::Mark before = b.mark();
            second = b.row({d * u1 + n * front, d * u0 + n * front}, false);
            const double close = std::max(back - second, v0 + 0.01);
            if (again == 0 && second > 0 && close > front + 0.5) {
                b.back(before);
                front = close;
            } else
                break;
        }
        v = (second > 0 ? front : back) - kAlley;
    }
}

void looselyIn(Builder& b, const std::vector<P>& around, double gap) {
    P lo{1e18, 1e18}, hi{-1e18, -1e18};
    double area = 0;
    for (std::size_t i = 0; i < around.size(); ++i) {
        const P p = around[i], q = around[(i + 1) % around.size()];
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
        area += (p.x * q.y - q.x * p.y) / 2;
    }
    const auto somewhere = [&] { return P{lo.x + (hi.x - lo.x) * b.chance(), lo.y + (hi.y - lo.y) * b.chance()}; };
    // Each looks at the side of the block that's nearest, more or less.
    const auto look = [&](P p) {
        double near = 1e18, turn = 0;
        for (std::size_t i = 0; i < around.size(); ++i) {
            const P a = around[i], d = around[(i + 1) % around.size()] - a;
            const double t = std::clamp(dot(p - a, d) / std::max(1e-9, dot(d, d)), 0.0, 1.0);
            const P way = a + d * t - p;
            if (const double far = length(way); far < near) near = far, turn = std::atan2(-way.x, way.y);
        }
        return turn + (b.chance() - 0.5) * 0.35;
    };
    const int tries = std::clamp(static_cast<int>(std::fabs(area) / 60), 60, 4000);
    for (int i = 0; i < tries; ++i) {
        const auto [id, v] = b.pick();
        const P p = somewhere();
        if (!id.empty()) b.put(id, v, p, look(p), 7 + gap);
    }
    for (int i = 0; i < tries / 6; ++i) {
        const P p = somewhere();
        const int v = static_cast<int>(b.chance() * 2.99);
        b.put("citygarden", v, p, look(p), 1.5);
    }
    for (int i = 0; i < tries / 4; ++i) {
        const int v = static_cast<int>(b.chance() * 2.99);
        b.put("citytree", v, somewhere(), b.chance() * 2 * kPi, 1);
    }
}

} // namespace

std::pair<double, double> toGround(double dx, double dy, bool above) {
    if (above) return {dx, dy};
    return {(dx + dy / kUp) * kTurn, (dy / kUp - dx) * kTurn};
}

std::pair<double, double> toPicture(double gx, double gy, bool above) {
    if (above) return {gx, gy};
    return {(gx - gy) * kTurn, (gx + gy) * kTurn * kUp};
}

double facing(double dx, double dy, bool above) {
    const auto [x, y] = toGround(dx, dy, above);
    return std::atan2(-x, y);
}

const std::vector<Neighborhood>& neighborhoods() {
    static const std::vector<Neighborhood> all = {
        {"Poor", 3, {{"citycottage", 6}, {"citytownhouse", 1.5}}},
        {"Common",
         0.6,
         {{"citytownhouse", 7}, {"citycottage", 1.5}, {"cityshop", 2}, {"citysmithy", 0.4}, {"cityinn", 0.4}}},
        {"Rich", 7, {{"citymanor", 5}, {"citytownhouse", 2}}},
        {"Market",
         1.5,
         {{"cityshop", 6}, {"citytownhouse", 2}, {"cityinn", 1}, {"cityguildhall", 0.7}, {"citystall", 1.5}}},
        {"Harbor",
         2,
         {{"citywarehouse", 4}, {"citycottage", 2}, {"cityshop", 1.5}, {"cityinn", 1}, {"citysmithy", 0.7}}}};
    return all;
}

const std::vector<std::pair<std::string, double>>& rowKinds() {
    static const std::vector<std::pair<std::string, double>> all = {
        {"citytownhouse", 4}, {"citycottage", 4},  {"citymanor", 2},      {"cityshop", 3},        {"cityinn", 1},
        {"citysmithy", 0.7},  {"citystall", 1.5},  {"citywarehouse", 2},  {"cityguildhall", 0.7}, {"citymill", 0.4},
        {"citytemple", 0.4},  {"cityshrine", 0.7}, {"citytownhall", 0.4}, {"citybarracks", 0.4},  {"cityprison", 0.4},
        {"citylibrary", 0.4}, {"cityschool", 0.4}, {"citytree", 1}};
    return all;
}

MapPoints rowBeside(const MapPath& street, int side, double from, double to, const TownView& view) {
    const auto line = pathLine(street);
    if (line.size() < 2) return {};
    const bool square = isSquare(street.kind);
    const float whole = line.back().along;
    if (from > to) std::swap(from, to);
    MapPoints out;
    P way{};
    const auto add = [&](std::size_t i, double x, double y, double along) { // beside a place on the piece after i
        const P d =
            normal({static_cast<double>(line[i + 1].x - line[i].x), static_cast<double>(line[i + 1].y - line[i].y)});
        const double half = square ? 0 : static_cast<double>(pathHalf(street, static_cast<float>(along), whole));
        const double near = view.above ? 0 : std::max(0.0, -side * left(d).y); // 1: right below it on the picture
        const double off = -side * (half + view.unit * ((street.kind == PathKind::Canal ? 4 : 1.5) + 9 * near));
        const P p = P{x, y} + left(d) * off;
        // On the inside of a narrow bend the line would run back.
        if (!out.empty() && dot(p - P{out.back().first, out.back().second}, d) <= 0) return;
        out.emplace_back(p.x, p.y);
        way = d;
    };
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const double a = static_cast<double>(line[i].along), b = static_cast<double>(line[i + 1].along);
        if (b <= from || a >= to || b <= a) continue;
        for (const double at : {std::max(a, from), std::min(b, to)}) {
            const double t = (at - a) / (b - a);
            add(i, static_cast<double>(line[i].x) + static_cast<double>(line[i + 1].x - line[i].x) * t,
                static_cast<double>(line[i].y) + static_cast<double>(line[i + 1].y - line[i].y) * t, at);
        }
    }
    return out;
}

std::optional<StreetSide> streetSide(const std::vector<MapPath>& paths, double x, double y, double reach) {
    std::optional<StreetSide> out;
    double least = reach;
    for (std::size_t i = 0; i < paths.size(); ++i) {
        const MapPath& p = paths[i];
        const bool square = isSquare(p.kind);
        if (!square && !isWay(p.kind) && p.kind != PathKind::Canal) continue;
        const NearPath at = nearPath(p, x, y);
        const double off = std::max(0.0, square && besidePath(p, x, y) <= 0 ? at.dist : besidePath(p, x, y));
        if (at.dist > 1e8 || off >= least) continue;
        least = off;
        const auto line = pathLine(p);
        StreetSide s{i, 1, static_cast<double>(at.along), 0, static_cast<double>(line.back().along)};
        for (std::size_t k = 0; k + 1 < line.size(); ++k) {
            const double a = static_cast<double>(line[k].along), b = static_cast<double>(line[k + 1].along);
            if (s.along < a - 0.01 || s.along > b + 0.01) continue;
            const P d{static_cast<double>(line[k + 1].x - line[k].x), static_cast<double>(line[k + 1].y - line[k].y)};
            s.side =
                dot(left(d), {x - static_cast<double>(line[k].x), y - static_cast<double>(line[k].y)}) > 0 ? -1 : 1;
            if (square) { // the edge from one corner to the next
                s.side = outsideOf(line);
                double corner = 0;
                for (std::size_t c = 0; c < p.points.size(); ++c) {
                    const auto &from = p.points[c], &to = p.points[(c + 1) % p.points.size()];
                    const double next = corner + std::hypot(to.first - from.first, to.second - from.second);
                    if ((a + b) / 2 < next) {
                        s.from = corner, s.to = next;
                        break;
                    }
                    corner = next;
                }
            }
            break;
        }
        out = s;
    }
    return out;
}

std::vector<MapStamp> houseRow(const MapPoints& front, int side, const HouseMix& mix, const TownView& view,
                               std::uint32_t seed) {
    Builder b(mix, view, seed);
    std::vector<P> line = onGround(front, view);
    if (b.empty() || line.size() < 2) return {};
    if (side < 0) std::reverse(line.begin(), line.end());
    b.row(line, true);
    return b.done();
}

std::vector<MapStamp> houseBlock(const MapPoints& outline, BlockFill fill, const HouseMix& mix, const TownView& view,
                                 std::uint32_t seed) {
    Builder b(mix, view, seed);
    std::vector<P> around = onGround(outline, view);
    if (around.size() > 1 && length(around.front() - around.back()) < 0.05) around.pop_back();
    if (b.empty() || around.size() < 3) return {};
    double area = 0;
    for (std::size_t i = 0; i < around.size(); ++i) {
        const P p = around[i], q = around[(i + 1) % around.size()];
        area += p.x * q.y - q.x * p.y;
    }
    if (area < 0) std::reverse(around.begin(), around.end()); // so that outside is on the left of every side
    b.around(around);
    if (fill == BlockFill::Edge)
        for (std::size_t i = 0; i < around.size(); ++i) b.row({around[i], around[(i + 1) % around.size()]}, false);
    else if (fill == BlockFill::Rows)
        rowsAcross(b, around);
    else
        looselyIn(b, around, mix.gap);
    return b.done();
}

std::vector<std::pair<double, double>> groundOf(const MapStamp& s, bool above) {
    std::vector<std::pair<double, double>> out;
    for (const P& p : quadOf({}, s.turn, planOf(s.id, s.variant))) {
        const auto [x, y] = toPicture(p.x * s.size, p.y * s.size, above);
        out.emplace_back(s.x + x, s.y + y);
    }
    return out;
}

bool snapToCanal(MapStamp& piece, const std::vector<MapPath>& paths, bool above, double reach) {
    constexpr int kBend = 1, kBasin = 2;
    if (piece.id != "citycanal" || piece.variant == kBend) return false;
    double least = reach;
    P at, way;
    double width = 0;
    for (const MapPath& p : paths) {
        if (p.kind != PathKind::Canal || p.points.size() < 2) continue;
        const auto line = pathLine(p);
        const auto spot = [&](std::size_t i) {
            return P{static_cast<double>(line[i].x), static_cast<double>(line[i].y)};
        };
        if (piece.variant == kBasin) { // its open side to the canal
            for (const bool last : {false, true}) {
                const std::size_t end = last ? line.size() - 1 : 0, next = last ? end - 1 : 1;
                const double off = length(spot(end) - P{piece.x, piece.y}) - p.width;
                if (off < least) least = off, at = spot(end), way = normal(spot(next) - spot(end)), width = p.width;
            }
            continue;
        }
        const NearPath near = nearPath(p, piece.x, piece.y);
        if (near.dist - p.width / 2 >= least) continue;
        least = near.dist - p.width / 2;
        // Its middle stays far enough from the ends that it doesn't stick out.
        const float room = std::min(static_cast<float>(p.width) * 22 / 19, line.back().along / 2),
                    along = std::clamp(near.along, room, line.back().along - room);
        for (std::size_t i = 0; i + 1 < line.size(); ++i)
            if (along <= line[i + 1].along) {
                const double t = static_cast<double>(along - line[i].along) /
                                 std::max(1e-6, static_cast<double>(line[i + 1].along - line[i].along));
                at = spot(i) + (spot(i + 1) - spot(i)) * t, way = normal(spot(i + 1) - spot(i)), width = p.width;
                break;
            }
    }
    if (width <= 0) return false;
    piece.turn = facing(way.x, way.y, above);
    // A piece is 19 units wide on the ground with its edges, and looks narrower where the ground is seen at a slant.
    const auto [gx, gy] = toGround(way.x, way.y, above);
    const double narrow = above ? 1 : kUp * std::hypot(gx, gy);
    piece.size = std::clamp(width / (19 * narrow), kSmallestStamp, kLargestStamp);
    if (piece.variant == kBasin) {
        const P g = normal({gx, gy});
        const auto [dx, dy] = toPicture(g.x * 20 * piece.size, g.y * 20 * piece.size, above);
        at = at - P{dx, dy};
    }
    piece.x = at.x, piece.y = at.y;
    measureBuilding(piece, above);
    return true;
}

} // namespace dnd
