#include "core/stamp_model.h"

#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kFine = 2; // samples across a pixel

// Seen at a corner, from about 35 degrees above.
constexpr float kTurn = 0.70710678f, kSinUp = 0.5736f, kCosUp = 0.8192f;

const V kLight = unit({-0.10f, 0.78f, 0.95f});      // from the left, above
const V kLightAbove = unit({-0.62f, -0.5f, 0.98f}); // from the top left of the picture

// Right, down and towards the viewer.
struct Seen {
    bool above;
    V operator()(V a) const {
        if (above) return a;
        const float d = (a.x + a.y) * kTurn;
        return {(a.x - a.y) * kTurn, d * kSinUp - a.z * kCosUp, d * kCosUp + a.z * kSinUp};
    }
};

struct C {
    float r, g, b;
};
C rgb(std::uint32_t c) {
    return {static_cast<float>(c >> 16 & 255) / 255, static_cast<float>(c >> 8 & 255) / 255,
            static_cast<float>(c & 255) / 255};
}
C mix(C a, C b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
C times(C a, C b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
C times(C a, float f) { return {a.r * f, a.g * f, a.b * f}; }
float gray(C c) { return c.r * 0.3f + c.g * 0.59f + c.b * 0.11f; }
float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

struct Dot { // what a pixel shows
    float depth = -1e9f;
    V n{0, 0, 0};
    float u = 0, v = 0, z = 0;
    float x = 0, y = 0;
    int tri = -1;
};

// Fills a triangle whose corners are on the picture (x, y) with a depth (z).
template <class F>
void fill(V a, V b, V c, int w, int h, F&& each) {
    const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::fabs(area) < 1e-6f) return;
    const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x})))),
              x1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x})))),
              y0 = std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y})))),
              y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            const float p = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area,
                        q = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, r = 1 - p - q;
            if (p < -1e-4f || q < -1e-4f || r < -1e-4f) continue;
            each(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x), p, q, r,
                 p * a.z + q * b.z + r * c.z);
        }
}

} // namespace

float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V unit(V a) {
    const float l = std::sqrt(dot(a, a));
    return l > 1e-9f ? a * (1 / l) : V{0, 0, 1};
}

Line bend(const Line& t, int steps) {
    const int n = static_cast<int>(t.size());
    if (n < 3) return t;
    Line out;
    const auto at = [&](int i) { return t[static_cast<std::size_t>(std::clamp(i, 0, n - 1))]; };
    for (int i = 0; i + 1 < n; ++i) {
        const V a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        for (int s = 0; s < steps; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(steps), u2 = u * u, u3 = u2 * u;
            out.push_back((b * 2 + (c - a) * u + (a * 2 - b * 5 + c * 4 - d) * u2 + (b * 3 - a - c * 3 + d) * u3) *
                          0.5f);
        }
    }
    out.push_back(t.back());
    return out;
}

float Model::chance(int n) const { return paint::unitOf(paint::hashOf(seed_, n, 77)); }

void Model::at(V where, float turn, float scale) {
    at_ = where;
    cos_ = std::cos(turn);
    sin_ = std::sin(turn);
    scale_ = scale;
}

V Model::place(V a) const {
    return {at_.x + (a.x * cos_ - a.y * sin_) * scale_, at_.y + (a.x * sin_ + a.y * cos_) * scale_,
            at_.z + a.z * scale_};
}

void Model::tri(Corner a, Corner b, Corner c, Paint p, bool smooth) {
    Tri t{{a, b, c}, p, part_};
    for (Corner& k : t.c) {
        k.at = place(k.at);
        if (smooth) k.n = {k.n.x * cos_ - k.n.y * sin_, k.n.x * sin_ + k.n.y * cos_, k.n.z};
        k.u *= scale_;
        k.v *= scale_;
    }
    if (!smooth) {
        const V n = unit(cross(t.c[1].at - t.c[0].at, t.c[2].at - t.c[0].at));
        for (Corner& k : t.c) k.n = n;
    }
    tris_.push_back(t);
}

void Model::face(const Line& f, Paint p) {
    const V along = unit(f[1] - f[0]);
    const V n = unit(cross(f[1] - f[0], f[2] - f[0])), down = cross(n, along);
    const auto corner = [&](V a) { return Corner{a, n, dot(a - f[0], along), dot(a - f[0], down)}; };
    for (std::size_t i = 1; i + 1 < f.size(); ++i) tri(corner(f[0]), corner(f[i]), corner(f[i + 1]), p, false);
}

void Model::box(V c, V s, Paint p) { block(c, s, 0, p); }

void Model::block(V c, V s, float in, Paint p) {
    const V a[4] = {c, {c.x + s.x, c.y, c.z}, {c.x + s.x, c.y + s.y, c.z}, {c.x, c.y + s.y, c.z}};
    V t[4];
    for (int i = 0; i < 4; ++i) t[i] = {a[i].x + (i == 0 || i == 3 ? in : -in), a[i].y + (i < 2 ? in : -in), c.z + s.z};
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        face({t[i], t[j], a[j], a[i]}, p);
    }
    face({t[3], t[2], t[1], t[0]}, p);
}

void Model::gable(V c, V s, float roof, float over, Paint wall, Paint top) {
    part();
    const float mid = c.y + s.y / 2, eave = c.z + s.z, peak = eave + roof;
    face({{c.x, c.y, eave}, {c.x + s.x, c.y, eave}, {c.x + s.x, c.y, c.z}, {c.x, c.y, c.z}}, wall);
    face({{c.x, c.y + s.y, eave}, {c.x + s.x, c.y + s.y, eave}, {c.x + s.x, c.y + s.y, c.z}, {c.x, c.y + s.y, c.z}},
         wall);
    for (const float x : {c.x, c.x + s.x})
        face({{x, c.y, c.z}, {x, c.y + s.y, c.z}, {x, c.y + s.y, eave}, {x, mid, peak}, {x, c.y, eave}}, wall);
    // The roof: two slabs that hang over the walls, a little sagged along the ridge.
    part();
    const float drop = roof / (s.y / 2) * over, thick = std::min(0.9f, s.z * 0.12f);
    const float x0 = c.x - over, x1 = c.x + s.x + over, sag = roof * 0.07f;
    for (const float side : {-1.0f, 1.0f}) {
        const float y = mid + side * (s.y / 2 + over);
        const V r0{x0, mid, peak + thick}, r1{(x0 + x1) / 2, mid, peak + thick - sag}, r2{x1, mid, peak + thick};
        const V e0{x0, y, eave - drop + thick}, e1{(x0 + x1) / 2, y, eave - drop + thick - sag / 2},
            e2{x1, y, eave - drop + thick};
        sheet({{r0, r1, r2}, {e0, e1, e2}}, top, true);
        const V d{0, 0, -thick * 1.5f};
        face({e0, e1, e1 + d, e0 + d}, top);
        face({e1, e2, e2 + d, e1 + d}, top);
        face({r0, e0, e0 + d, r0 + d}, {Stuff::Wood, 0x5a3c26});
        face({r2, e2, e2 + d, r2 + d}, {Stuff::Wood, 0x5a3c26});
    }
}

void Model::drum(V f, float r0, float r1, float h, Paint p, int sides, bool lid) {
    const bool smooth = sides > 11;
    const float lean = (r0 - r1) / std::max(0.01f, h);
    Line top;
    for (int i = 0; i < sides; ++i) {
        const float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(sides),
                    b = 2 * kPi * static_cast<float>(i + 1) / static_cast<float>(sides);
        const auto corner = [&](float t, bool up) {
            const float r = up ? r1 : r0;
            return Corner{{f.x + r * std::cos(t), f.y + r * std::sin(t), f.z + (up ? h : 0)},
                          unit({std::cos(t), std::sin(t), lean}),
                          t * std::max(r0, r1),
                          up ? 0 : std::hypot(h, r0 - r1)};
        };
        tri(corner(a, true), corner(b, true), corner(b, false), p, smooth);
        tri(corner(a, true), corner(b, false), corner(a, false), p, smooth);
        top.push_back(corner(a, true).at);
    }
    if (lid) face(top, p);
}

void Model::teeth(V c, V s, float w, float h, Paint p) {
    const float z = c.z + s.z;
    const auto run = [&](float len) { return std::max(2, static_cast<int>(std::lround(len / (w * 2)))); };
    for (const bool alongX : {true, false}) {
        const float len = alongX ? s.x : s.y;
        const int n = run(len);
        const float step = (len - w) / static_cast<float>(n);
        for (int i = 0; i <= n; ++i)
            for (const float far : {0.0f, 1.0f}) {
                const float d = step * static_cast<float>(i);
                const V k =
                    alongX ? V{c.x + d, c.y + far * (s.y - w * 0.7f), z} : V{c.x + far * (s.x - w * 0.7f), c.y + d, z};
                box(k, alongX ? V{w, w * 0.7f, h} : V{w * 0.7f, w, h}, p);
            }
    }
}

void Model::ringTeeth(V f, float r, int n, float h, Paint p) {
    const float w = kPi * r / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        const float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(n), t = w * 0.35f;
        const V out{std::cos(a), std::sin(a), 0}, side{-out.y, out.x, 0};
        const V m = f + out * (r - t), up{0, 0, h};
        const V k[4] = {m + side * (w / 2) + out * t, m - side * (w / 2) + out * t, m - side * (w / 2) - out * t,
                        m + side * (w / 2) - out * t};
        for (int j = 0; j < 4; ++j) face({k[j] + up, k[(j + 1) % 4] + up, k[(j + 1) % 4], k[j]}, p);
        face({k[0] + up, k[1] + up, k[2] + up, k[3] + up}, p);
    }
}

void Model::tube(const Line& along, const std::vector<float>& radius, Paint p, float flat) {
    constexpr int kSides = 16;
    std::vector<Line> rows;
    V side{0, 0, 0};
    for (std::size_t i = 0; i < along.size(); ++i) {
        const V d = unit(along[std::min(i + 1, along.size() - 1)] - along[i ? i - 1 : 0]);
        V s = cross(d, {0, 0, 1});
        if (dot(s, s) < 0.02f) s = i ? side : V{1, 0, 0};
        side = s = unit(s);
        const V up = cross(s, d);
        const float t =
            static_cast<float>(i) / static_cast<float>(along.size() - 1) * static_cast<float>(radius.size() - 1);
        const std::size_t k = std::min(static_cast<std::size_t>(t), radius.size() - 1),
                          l = std::min(k + 1, radius.size() - 1);
        const float r = radius[k] + (radius[l] - radius[k]) * (t - static_cast<float>(k));
        Line ring;
        for (int j = 0; j <= kSides; ++j) {
            const float a = 2 * kPi * static_cast<float>(j) / kSides;
            ring.push_back(along[i] + s * (r * std::cos(a)) + up * (r * flat * std::sin(a)));
        }
        rows.push_back(std::move(ring));
    }
    sheet(rows, p);
}

void Model::ball(V c, V r, Paint p, float rough) {
    std::vector<Line> rows;
    for (int i = 0; i <= 14; ++i) {
        const float a = kPi * static_cast<float>(i) / 14;
        Line row;
        for (int j = 0; j <= 20; ++j) {
            const float b = 2 * kPi * static_cast<float>(j % 20) / 20;
            const V d{std::sin(a) * std::cos(b), std::sin(a) * std::sin(b), std::cos(a)};
            const float k =
                1 + rough * (paint::noise(seed_ + 31, d.x * 2.2f + c.x + d.z * 1.7f, d.y * 2.2f + c.y - d.z) * 2 - 1);
            row.push_back({c.x + d.x * r.x * k, c.y + d.y * r.y * k, c.z + d.z * r.z * k});
        }
        rows.push_back(std::move(row));
    }
    sheet(rows, p);
}

void Model::sheet(const std::vector<Line>& rows, Paint p, bool sharp) {
    const std::size_t n = rows.size(), m = rows[0].size();
    std::vector<Corner> k(n * m);
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t j = 0; j < m; ++j) {
            const V a = rows[i][std::min(j + 1, m - 1)] - rows[i][j ? j - 1 : 0],
                    b = rows[std::min(i + 1, n - 1)][j] - rows[i ? i - 1 : 0][j];
            V d = cross(a, b);
            if (dot(d, d) < 1e-8f) // a closed end
                d = cross(rows[i][std::min(j + 1, m - 1)] - rows[i][j ? j - 1 : 0],
                          rows[i + 1 < n ? i + 1 : i - 1][j] - rows[i][j]);
            if (dot(d, d) < 1e-8f) // all of the row in one point, such as the top of a ball
                for (std::size_t q = 0; q + 1 < m; ++q)
                    d = d + (i ? cross(rows[i - 1][q + 1] - rows[i - 1][q], rows[i][j] - rows[i - 1][q])
                               : cross(rows[1][q + 1] - rows[1][q], rows[1][q] - rows[0][j]));
            const float u =
                j ? k[i * m + j - 1].u + std::sqrt(dot(rows[i][j] - rows[i][j - 1], rows[i][j] - rows[i][j - 1])) : 0;
            const float v =
                i ? k[(i - 1) * m + j].v + std::sqrt(dot(rows[i][j] - rows[i - 1][j], rows[i][j] - rows[i - 1][j])) : 0;
            k[i * m + j] = {rows[i][j], unit(d), u, v};
        }
    for (std::size_t i = 0; i + 1 < n; ++i)
        for (std::size_t j = 0; j + 1 < m; ++j) {
            const Corner &a = k[i * m + j], &b = k[i * m + j + 1], &c = k[(i + 1) * m + j + 1], &d = k[(i + 1) * m + j];
            tri(a, b, c, p, !sharp);
            tri(a, c, d, p, !sharp);
        }
}

void Model::ink(const Line& along, float width, float taper, std::uint32_t color) {
    Stroke s{{}, width * scale_, taper, color};
    for (const V a : along) s.at.push_back(place(a));
    strokes_.push_back(std::move(s));
}

namespace {

// How brightly something shines at night, and in which color. Of the windows always the same ones are lit.
float shines(const Paint& p, std::uint32_t seed, int part, float windows) {
    if (p.stuff == Stuff::Dark && (p.color == kPane || p.color == 0x3a2a1c))
        return paint::unitOf(paint::hashOf(seed + 80, part, 9)) < windows ? 1.0f : 0.0f;
    return p.glow;
}
C lightOf(const Paint& p) { return rgb(p.glow > 0 ? p.color : 0xffc866); }
// What stays green in winter is darker than other leaves.
bool evergreen(const Paint& p) { return (p.color >> 16 & 255) < 0x48; }
std::uint32_t colorIn(const Paint& p, Weather weather, std::uint32_t salt) {
    if (p.stuff != Stuff::Leaf || evergreen(p)) return p.color;
    if (weather == Weather::Winter) return 0x6e5d4a; // bare twigs
    static constexpr std::uint32_t kTurned[] = {0xb8602a, 0xcf9630, 0xa8452a, 0xd2ad3e, 0x9a7a32};
    return weather == Weather::Autumn ? kTurned[salt % 5] : p.color;
}

// Rock with heat in it: lit by what glows nearby, then deep red, the main color, and nearly white.
C heated(C rock, float heat, C hot, bool parchment) {
    if (parchment) {
        if (heat < 0.42f) return mix(rock, times(hot, 0.75f), heat * 0.6f);
        const C pale = mix(hot, rgb(0xf4e3bb), 0.62f);
        return mix(mix(rock, times(hot, 0.62f), 0.7f), pale, ease(0.42f, 0.8f, heat));
    }
    if (heat < 0.42f) {
        const float t = heat / 0.42f;
        return mix(rock, C{rock.r * 1.1f + hot.r * 0.42f, rock.g * 0.8f + hot.g * 0.26f, rock.b * 0.6f + hot.b * 0.2f},
                   t * t);
    }
    const C deep{hot.r * 0.66f, hot.g * 0.36f, hot.b * 0.5f};
    const C light = mix(hot, rgb(0xffd45e), 0.75f), white = mix(hot, rgb(0xfff3b8), 0.92f);
    return mix(mix(mix(deep, hot, ease(0.42f, 0.6f, heat)), light, ease(0.6f, 0.82f, heat)), white,
               ease(0.82f, 1.0f, heat));
}

} // namespace

std::vector<Model::Door> Model::doors() const {
    std::vector<Door> out;
    for (std::size_t from = 0; from < tris_.size();) {
        std::size_t to = from;
        V mid{0, 0, 0};
        float top = -1e9f;
        for (; to < tris_.size() && tris_[to].part == tris_[from].part; ++to)
            for (const Corner& c : tris_[to].c) mid = mid + c.at, top = std::max(top, c.at.z);
        const Tri& t = tris_[from];
        const V n{t.c[0].n.x, t.c[0].n.y, 0};
        if (t.paint.stuff == Stuff::Wood && t.paint.color == kDoorWood && std::hypot(n.x, n.y) > 0.5f) {
            mid = mid * (1 / static_cast<float>(3 * (to - from)));
            const V away = unit(n) * (n.x * mid.x + n.y * mid.y < 0 ? -1.0f : 1.0f);
            out.push_back({{mid.x, mid.y, top}, away});
        }
        from = to;
    }
    return out;
}

std::pair<float, float> Model::onPicture(V a, bool above) {
    const V s = Seen{above}(a);
    return {s.x, s.y};
}

Model Model::turned(float by) const {
    Model out = *this;
    const float c = std::cos(by), q = std::sin(by);
    const auto turn = [&](V a) { return V{a.x * c - a.y * q, a.x * q + a.y * c, a.z}; };
    for (Tri& t : out.tris_)
        for (Corner& k : t.c) k.at = turn(k.at), k.n = turn(k.n);
    for (Stroke& t : out.strokes_)
        for (V& a : t.at) a = turn(a);
    if (heat_) out.heat_ = [heat = heat_, c, q](V a) { return heat({a.x * c + a.y * q, a.y * c - a.x * q, a.z}); };
    return out;
}

Model::Box Model::plan() const {
    Box b{1e9f, 1e9f, -1e9f, -1e9f};
    for (const Tri& t : tris_)
        for (const Corner& c : t.c)
            b = {std::min(b.x0, c.at.x), std::min(b.y0, c.at.y), std::max(b.x1, c.at.x), std::max(b.y1, c.at.y)};
    return tris_.empty() ? Box{} : b;
}

Model::Box Model::bounds(const Finish& f) const {
    if (f.turn != 0) {
        Finish straight = f;
        straight.turn = 0;
        return turned(f.turn).bounds(straight);
    }
    const Seen seen{f.above};
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (const Tri& t : tris_)
        for (const Corner& c : t.c) {
            const V s = seen(c.at);
            x0 = std::min(x0, s.x), x1 = std::max(x1, s.x), y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
        }
    for (const Stroke& t : strokes_)
        if (t.color)
            for (const V& a : t.at) {
                const V q = seen(a);
                x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
            }
    return {x0 - f.margin, y0 - f.margin, x1 + f.margin, y1 + f.margin};
}

Model::Picture Model::draw(float scale, const Finish& f) const {
    if (f.turn != 0) { // turned first, then drawn as it is
        Finish straight = f;
        straight.turn = 0;
        straight.squareTurn = f.turn;
        return turned(f.turn).draw(scale, straight);
    }
    const Seen seen{f.above};
    const V sun = f.above ? kLightAbove : kLight;
    const float k = scale * kFine;
    const auto [minX, minY, maxX, maxY] = bounds(f);
    const float x0 = minX, y0 = minY, x1 = maxX, y1 = maxY; // C++17's lambdas can't take a structured binding
    Picture out;
    out.w = std::max(1, static_cast<int>(std::ceil((x1 - x0) * scale)));
    out.h = std::max(1, static_cast<int>(std::ceil((y1 - y0) * scale)));
    out.left = x0, out.top = y0;
    const int w = out.w * kFine, h = out.h * kFine;
    const std::size_t count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    const auto on = [&](V a) {
        const V s = seen(a);
        return V{(s.x - x0) * k, (s.y - y0) * k, s.z};
    };

    // What each pixel shows.
    std::vector<Dot> flat(count);
    for (std::size_t i = 0; i < tris_.size(); ++i) {
        const Corner* c = tris_[i].c;
        fill(on(c[0].at), on(c[1].at), on(c[2].at), w, h, [&](std::size_t at, float p, float q, float r, float depth) {
            Dot& d = flat[at];
            if (depth <= d.depth) return;
            const V n = c[0].n * p + c[1].n * q + c[2].n * r, a = c[0].at * p + c[1].at * q + c[2].at * r;
            d = {depth,
                 n,
                 c[0].u * p + c[1].u * q + c[2].u * r,
                 c[0].v * p + c[1].v * q + c[2].v * r,
                 a.z,
                 a.x,
                 a.y,
                 static_cast<int>(i)};
        });
    }
    // A hand's wobble: every pixel looks a little to the side.
    const auto wobble = [&](float ux, float uy) {
        const float a = (paint::fbm(seed_ + 1, ux / 7, uy / 7) - 0.5f) * 1.7f +
                        (paint::noise(seed_ + 2, ux / 1.7f, uy / 1.7f) - 0.5f) * 0.34f;
        const float b = (paint::fbm(seed_ + 3, ux / 7, uy / 7) - 0.5f) * 1.7f +
                        (paint::noise(seed_ + 4, ux / 1.7f, uy / 1.7f) - 0.5f) * 0.34f;
        return std::pair<float, float>{a, b};
    };
    std::vector<Dot> dots(count);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto [a, b] = wobble(static_cast<float>(x) / k, static_cast<float>(y) / k);
            const int sx = x + static_cast<int>(std::lround(a * k)), sy = y + static_cast<int>(std::lround(b * k));
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            Dot& d = dots[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
            d = flat[static_cast<std::size_t>(sy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(sx)];
            if (d.tri < 0) continue;
            d.n = unit(d.n);
            if (seen(d.n).z < 0) d.n = d.n * -1; // seen from behind, such as the inside of a wing
        }

    // Where the light reaches: the same model seen from the light.
    const V lx = unit(cross({0, 0, 1}, sun)), ly = cross(sun, lx);
    constexpr int kMap = 640;
    constexpr float kCell = 0.35f;
    std::vector<float> lit(static_cast<std::size_t>(kMap) * kMap, -1e9f);
    const auto toLight = [&](V a) {
        return V{dot(a, lx) / kCell + kMap / 2.0f, dot(a, ly) / kCell + kMap / 2.0f, dot(a, sun)};
    };
    for (const Tri& t : tris_)
        fill(toLight(t.c[0].at), toLight(t.c[1].at), toLight(t.c[2].at), kMap, kMap,
             [&](std::size_t at, float, float, float, float depth) { lit[at] = std::max(lit[at], depth); });
    // `reach`: how far behind something its shadow still falls.
    // What lies open to the sky, for snow: how high the model is over each spot.
    std::vector<float> top;
    if (f.weather == Weather::Winter && f.light == Finish::Light::No) {
        top.assign(static_cast<std::size_t>(kMap) * kMap, -1e9f);
        const auto down = [&](V a) { return V{a.x / kCell + kMap / 2.0f, a.y / kCell + kMap / 2.0f, a.z}; };
        for (const Tri& t : tris_)
            fill(down(t.c[0].at), down(t.c[1].at), down(t.c[2].at), kMap, kMap,
                 [&](std::size_t at, float, float, float, float z) { top[at] = std::max(top[at], z); });
    }
    const auto openSky = [&](V a) {
        int open = 0;
        for (int j = -2; j <= 2; ++j)
            for (int i = -2; i <= 2; ++i) {
                const int x = static_cast<int>(a.x / kCell + kMap / 2.0f) + i * 2,
                          y = static_cast<int>(a.y / kCell + kMap / 2.0f) + j * 2;
                if (x < 0 || y < 0 || x >= kMap || y >= kMap ||
                    top[static_cast<std::size_t>(y) * kMap + static_cast<std::size_t>(x)] < a.z + 2.5f)
                    ++open;
            }
        return ease(0.35f, 0.8f, static_cast<float>(open) / 25);
    };
    const auto shadowAt = [&](V a, V n, float reach) {
        const V s = toLight(a + n * 0.5f);
        float sum = 0;
        for (int j = -2; j <= 2; ++j)
            for (int i = -2; i <= 2; ++i) {
                const int x = static_cast<int>(s.x) + i, y = static_cast<int>(s.y) + j;
                if (x < 0 || y < 0 || x >= kMap || y >= kMap) continue;
                const float over = lit[static_cast<std::size_t>(y) * kMap + static_cast<std::size_t>(x)] - s.z;
                if (over > 0.9f) sum += reach > 0 ? std::exp(-over / reach) : 1.0f;
            }
        return sum / 25;
    };

    // Ink along the edges: thick around the outside, thinner between parts, thinnest at a corner.
    std::vector<float> pen(count, 0.0f), glint(count, 0.0f), tint(count, 0.0f);
    std::vector<std::uint32_t> tinted(count, 0);
    const auto stamp = [&](std::vector<float>& into, float cx, float cy, float r, float a) {
        const int q = static_cast<int>(r) + 1, ix = static_cast<int>(cx), iy = static_cast<int>(cy);
        for (int y = std::max(0, iy - q); y <= std::min(h - 1, iy + q); ++y)
            for (int x = std::max(0, ix - q); x <= std::min(w - 1, ix + q); ++x) {
                const float d = std::hypot(static_cast<float>(x) - cx, static_cast<float>(y) - cy);
                float& m =
                    into[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                m = std::max(m, a * std::clamp(r - d + 0.5f, 0.0f, 1.0f));
            }
    };
    for (int y = 0; y + 1 < h; ++y)
        for (int x = 0; x + 1 < w; ++x) {
            const std::size_t i =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Dot& a = dots[i];
            for (const std::size_t j : {i + 1, i + static_cast<std::size_t>(w)}) {
                const Dot& b = dots[j];
                if (a.tri == b.tri) continue;
                float wide = 0, strong = 1;
                bool corner = false;
                if (a.tri < 0 || b.tri < 0) {
                    const Dot& one = a.tri < 0 ? b : a;
                    wide = 0.92f * (one.z < 1.0f ? 0.7f : 1);
                } else if (tris_[static_cast<std::size_t>(a.tri)].part != tris_[static_cast<std::size_t>(b.tri)].part)
                    wide = std::fabs(a.depth - b.depth) > 1.2f ? 0.62f : 0.44f;
                else if (std::fabs(a.depth - b.depth) > 2.0f)
                    wide = 0.55f;
                else if (dot(a.n, b.n) < 0.82f) {
                    wide = 0.34f, strong = 0.8f;
                    corner = true;
                }
                if (wide <= 0) continue;
                const float ux = static_cast<float>(x) / k, uy = static_cast<float>(y) / k;
                const float hand = 0.45f + 1.1f * paint::noise(seed_ + 7, ux / 4, uy / 4);
                if (corner) strong *= ease(0.18f, 0.4f, paint::noise(seed_ + 8, ux / 3, uy / 3));
                const float r = std::max(0.6f, wide * f.line * hand * k * 0.5f);
                stamp(pen, static_cast<float>(x), static_cast<float>(y), r, strong);
                stamp(glint, static_cast<float>(x) + r * 0.9f, static_cast<float>(y) + r * 1.5f, r * 0.9f, strong);
            }
        }
    for (const Stroke& s : strokes_) {
        float whole = 0, gone = 0;
        for (std::size_t i = 0; i + 1 < s.at.size(); ++i)
            whole += std::sqrt(dot(s.at[i + 1] - s.at[i], s.at[i + 1] - s.at[i]));
        for (std::size_t i = 0; i + 1 < s.at.size(); ++i) {
            const V a = on(s.at[i]), b = on(s.at[i + 1]);
            const float len = std::sqrt(dot(s.at[i + 1] - s.at[i], s.at[i + 1] - s.at[i]));
            const int n = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y)));
            for (int j = 0; j < n; ++j) {
                const float t = static_cast<float>(j) / static_cast<float>(n), along = (gone + len * t) / whole;
                const auto [ox, oy] = wobble((a.x + (b.x - a.x) * t) / k, (a.y + (b.y - a.y) * t) / k);
                const float px = a.x + (b.x - a.x) * t - ox * k, py = a.y + (b.y - a.y) * t - oy * k;
                if (px < 0 || py < 0 || px >= static_cast<float>(w) || py >= static_cast<float>(h)) continue;
                const Dot& d =
                    dots[static_cast<std::size_t>(py) * static_cast<std::size_t>(w) + static_cast<std::size_t>(px)];
                if (d.tri >= 0 && d.depth > a.z + (b.z - a.z) * t + 1.3f) continue;
                const float hand = 0.6f + 0.8f * paint::noise(seed_ + 9, px / k / 3, py / k / 3);
                const float r =
                    s.width * (s.color && f.parchment ? 0.55f : 1.0f) * hand * k * 0.5f * (1 - s.taper * along);
                if (!s.color) {
                    stamp(pen, px, py, std::max(0.5f, r), 0.92f);
                    continue;
                }
                stamp(tint, px, py, std::max(0.5f, r), 0.95f);
                const int q = static_cast<int>(r) + 1;
                for (int yy = std::max(0, static_cast<int>(py) - q); yy <= std::min(h - 1, static_cast<int>(py) + q);
                     ++yy)
                    for (int xx = std::max(0, static_cast<int>(px) - q);
                         xx <= std::min(w - 1, static_cast<int>(px) + q); ++xx)
                        tinted[static_cast<std::size_t>(yy) * static_cast<std::size_t>(w) +
                               static_cast<std::size_t>(xx)] = s.color;
            }
            gone += len;
        }
    }

    // Corners and gaps gather darkness.
    std::vector<float> gap(count, 0.0f);
    for (int y = 0; y < h && f.light == Finish::Light::No; ++y)
        for (int x = 0; x < w; ++x) {
            const std::size_t i =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (dots[i].tri < 0) continue;
            float sum = 0;
            for (int s = 0; s < 14; ++s) {
                const float a = static_cast<float>(s) * 2.399963f, r = (0.5f + 4.2f * static_cast<float>(s) / 14) * k;
                const int qx = x + static_cast<int>(std::cos(a) * r), qy = y + static_cast<int>(std::sin(a) * r);
                if (qx < 0 || qy < 0 || qx >= w || qy >= h) continue;
                const Dot& q =
                    dots[static_cast<std::size_t>(qy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(qx)];
                if (q.tri < 0) continue;
                // How far the other one stands out in front of this surface.
                const float up = dot(V{q.x - dots[i].x, q.y - dots[i].y, q.z - dots[i].z}, dots[i].n);
                sum += std::clamp(up / 3, 0.0f, 1.0f) * (up < 14 ? 1.0f : 0.3f);
            }
            gap[i] = sum / 14;
        }

    // Paint.
    std::vector<float> rgba(count * 4, 0.0f);
    if (f.light == Finish::Light::Shining)
        for (std::size_t i = 0; i < count; ++i) {
            const Dot& d = dots[i];
            if (d.tri < 0) continue;
            const Tri& t = tris_[static_cast<std::size_t>(d.tri)];
            float on = shines(t.paint, seed_, t.part, f.windows) * (1.0f - 0.7f * pen[i]);
            C c = lightOf(t.paint);
            if (const float heat = heat_ ? ease(0.42f, 0.7f, heat_({d.x, d.y, d.z})) : 0.0f; heat > on)
                on = heat, c = rgb(hot_);
            rgba[i * 4] = c.r * on, rgba[i * 4 + 1] = c.g * on, rgba[i * 4 + 2] = c.b * on, rgba[i * 4 + 3] = 1;
        }
    if (f.light == Finish::Light::Falling) {
        for (std::size_t i = 0; i < count; ++i)
            if (dots[i].tri >= 0) rgba[i * 4 + 3] = 1; // it hides the light behind it
        for (std::size_t from = 0; from < tris_.size();) {
            std::size_t to = from;
            V mid{0, 0, 0};
            for (; to < tris_.size() && tris_[to].part == tris_[from].part; ++to)
                for (const Corner& c : tris_[to].c) mid = mid + c.at;
            const Tri& t = tris_[from];
            const bool free = t.paint.glow > 0; // on all sides, not a window
            if (const float bright = shines(t.paint, seed_, t.part, f.windows); bright > 0) {
                mid = mid * (1 / static_cast<float>(3 * (to - from)));
                // Before the wall that a window is in, away from the middle of the house.
                const V n = t.c[0].n;
                const float side = dot(n, mid - V{0, 0, mid.z}) < 0 ? -3.4f : 3.4f;
                const V p = on(free ? V{mid.x, mid.y, 0} : V{mid.x + n.x * side, mid.y + n.y * side, 0});
                const float r = (free ? 7.0f : 6.4f) * k,
                            strong = bright * (free      ? 0.8f
                                               : f.above ? 0.42f
                                                         : 0.6f),
                            flat = f.above ? 1 : kSinUp;
                const C c = lightOf(t.paint);
                for (int y = std::max(0, static_cast<int>(p.y - r)); y < std::min(h, static_cast<int>(p.y + r)); ++y)
                    for (int x = std::max(0, static_cast<int>(p.x - r)); x < std::min(w, static_cast<int>(p.x + r));
                         ++x) {
                        const std::size_t i =
                            static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
                        if (dots[i].tri >= 0 && dots[i].z > 1.5f) continue;
                        const float far = std::hypot(static_cast<float>(x) - p.x, (static_cast<float>(y) - p.y) / flat),
                                    a = strong * (1 - ease(0, r, far));
                        const float all[4] = {c.r * a, c.g * a, c.b * a, a};
                        for (std::size_t q = 0; q < 4; ++q) rgba[i * 4 + q] = std::max(rgba[i * 4 + q], all[q]);
                    }
            }
            from = to;
        }
    }
    const C dark = f.parchment ? rgb(0x4a2a17) : rgb(0x23160f);
    for (int y = 0; y < h && f.light == Finish::Light::No; ++y)
        for (int x = 0; x < w; ++x) {
            const std::size_t i =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const Dot& d = dots[i];
            const float ux = static_cast<float>(x) / k, uy = static_cast<float>(y) / k;
            float a = pen[i];
            C c = dark;
            if (d.tri >= 0) {
                const Paint& p = tris_[static_cast<std::size_t>(d.tri)].paint;
                const float du = p.stuff == Stuff::Rock ? (d.x - d.y) * kTurn : d.u,
                            dv = p.stuff == Stuff::Rock ? (d.x + d.y) * 0.4f - d.z : d.v;
                const std::uint32_t salt =
                    seed_ + static_cast<std::uint32_t>(tris_[static_cast<std::size_t>(d.tri)].part) * 131;
                c = rgb(f.weather == Weather::Plain ? p.color : colorIn(p, f.weather, salt / 131));
                float value = 1, line = 0; // how light this spot is, and lines drawn on the surface
                const auto rows = [&](float tall, float wide, float each, float lines, float skip) {
                    const float vv = dv / tall + (paint::noise(salt + 40, du / 4, dv / 4) - 0.5f) * 0.5f,
                                row = std::floor(vv);
                    const float uu = du / wide + 0.5f * static_cast<float>(static_cast<int>(row) & 1) +
                                     paint::unitOf(paint::hashOf(salt, static_cast<int>(row), 3)) * 0.4f;
                    const int col = static_cast<int>(std::floor(uu));
                    const float r = paint::unitOf(paint::hashOf(salt, static_cast<int>(row) * 57 + col, 5));
                    value *= 1 + (r - 0.5f) * each;
                    const float fv = vv - row, fu = uu - std::floor(uu);
                    const float show = ease(skip, skip + 0.15f, paint::noise(salt + 41, du / 5, dv / 5));
                    line = std::max(line, lines * show * ease(0.74f, 0.93f, fv));
                    line = std::max(line, lines * 0.7f * show * ease(0.36f, 0.46f, std::fabs(fu - 0.5f)));
                    value *= 1 + 0.10f * (0.5f - fv);
                };
                const auto streaks = [&](float su, float sv, float amount) {
                    value *= 1 + (paint::fbm(salt + 42, du / su, dv / sv) - 0.5f) * 2 * amount;
                };
                switch (p.stuff) {
                case Stuff::Stone:
                    rows(1.7f, 3.0f, 0.16f, 0.55f, 0.38f);
                    streaks(1.4f, 4, 0.22f);
                    break;
                case Stuff::Plaster: streaks(1.2f, 5, 0.18f); break;
                case Stuff::Tiles:
                    rows(1.5f, 1.2f, 0.34f, 0.62f, 0.18f);
                    streaks(0.9f, 5, 0.22f);
                    break;
                case Stuff::Thatch: streaks(0.35f, 5, 0.42f); break;
                case Stuff::Wood:
                    rows(1.5f, 9, 0.2f, 0.7f, 0.1f);
                    streaks(5, 0.5f, 0.28f);
                    break;
                case Stuff::Cloth: streaks(1.1f, 9, 0.16f); break;
                case Stuff::Rock: {
                    streaks(2.2f, 7, 0.30f);
                    streaks(0.8f, 1.6f, 0.2f);
                    // Dry black strokes running down, mostly where the light doesn't reach.
                    const float crag = paint::fbm(salt + 44, du / 0.9f + dv * 0.1f, dv / 9);
                    line = std::max(line,
                                    0.62f * ease(0.63f, 0.71f, crag + 0.16f * (0.6f - std::max(0.0f, dot(d.n, sun)))));
                    break;
                }
                case Stuff::Skin: {
                    rows(0.9f, 0.9f, 0.3f, 0.34f, 0.42f);
                    streaks(2, 2, 0.34f);
                    break;
                }
                case Stuff::Web: streaks(0.8f, 6, 0.26f); break;
                case Stuff::Leaf: value *= 1 + (paint::fbm(salt + 43, ux / 1.1f, uy / 1.1f) - 0.5f) * 1.1f; break;
                default: break;
                }
                line *= f.detail, value = 1 + (value - 1) * f.detail;
                // Paint is never even: patches lighter and darker, warmer and cooler.
                const float patch = paint::fbm(seed_ + 50, ux / 6, uy / 6) * 2 - 1,
                            fleck = paint::fbm(seed_ + 51, ux / 1.3f, uy / 1.3f) * 2 - 1;
                const float warm = paint::fbm(seed_ + 52, ux / 8, uy / 8) * 2 - 1;
                value *= 1 + patch * 0.13f + fleck * 0.13f;
                c = times(c, C{1 + warm * 0.12f, 1.0f, 1 - warm * 0.14f});
                const float facing = dot(d.n, sun), shade = shadowAt({d.x, d.y, d.z}, d.n, 0);
                float light = std::max(0.0f, facing) * (1 - 0.4f * shade);
                light += (paint::fbm(seed_ + 53, ux / 3, uy / 3) - 0.5f) * 0.16f; // brushed on, no smooth fall-off
                light = 0.62f * light + 0.38f * ease(0.25f, 0.62f, light);
                const float grime = (1 - ease(0, 5, d.z)) * 0.1f;
                const float deep = std::clamp(gap[i] * 0.95f, 0.0f, 0.4f);
                const float bright = (0.76f + 0.46f * light) * value * (1 - grime) * (1 - deep);
                if (p.stuff == Stuff::Dark)
                    c = times(c, 0.8f + 0.2f * value);
                else {
                    // Shadows lean to violet brown, lights to warm yellow.
                    const C cool{0.93f, 0.92f, 1.0f}, warmth{1.08f, 1.02f, 0.90f};
                    c = times(times(c, mix(cool, warmth, std::clamp(light * 1.2f, 0.0f, 1.0f))), bright);
                    c = mix(c, times(rgb(0xffe9bd), 1), std::max(0.0f, bright - 1.02f) * 0.5f);
                }
                c = mix(c, C{gray(c) * 1.04f, gray(c), gray(c) * 0.9f}, 0.24f); // earthy, never bright
                if (f.parchment) {
                    const float g = std::clamp(std::pow(gray(c), 0.8f) * 1.25f, 0.0f, 1.0f);
                    C s = g < 0.5f ? mix(rgb(0x4b2c19), rgb(0xa08a72), g * 2)
                                   : mix(rgb(0xa08a72), rgb(0xecd9ae), g * 2 - 1);
                    const bool seasonal = f.weather == Weather::Autumn || f.weather == Weather::Winter;
                    if (p.main || (seasonal && p.stuff == Stuff::Leaf)) {
                        const bool turned = seasonal && p.stuff == Stuff::Leaf && !evergreen(p);
                        const C own = times(rgb(turned ? colorIn(p, f.weather, salt / 131) : p.color), 0.55f + g);
                        s = mix(s, {std::min(own.r, 0.93f), std::min(own.g, 0.86f), std::min(own.b, 0.72f)},
                                turned ? 0.7f : 0.32f);
                    }
                    c = p.stuff == Stuff::Water ? times(rgb(0xadb9a6), 0.72f + 0.42f * g) : s;
                }
                c = mix(c, f.parchment ? mix(dark, c, 0.3f) : times(c, 0.38f), line);
                const float shine = glint[i] * (1 - pen[i]) * ease(0.2f, 0.6f, light) * 0.34f;
                if (p.stuff != Stuff::Dark)
                    c = mix(c,
                            C{std::min(1.0f, c.r * 1.6f + 0.1f), std::min(1.0f, c.g * 1.55f + 0.09f),
                              std::min(1.0f, c.b * 1.4f + 0.06f)},
                            shine);
                if (f.weather == Weather::Winter && p.stuff != Stuff::Dark) {
                    const float lies = (paint::fbm(seed_ + 70, ux / 2.4f, uy / 2.4f) - 0.5f) * 0.55f;
                    const float s = ease(0.36f, 0.56f, d.n.z + lies) * openSky({d.x, d.y, d.z});
                    const float lift = std::clamp(light * 1.2f, 0.0f, 1.0f) * (1 - deep * 0.6f);
                    const C white =
                        f.parchment ? mix(rgb(0xc3cccb), rgb(0xf9f5e8), lift) : mix(rgb(0x9db2ce), rgb(0xf8fafb), lift);
                    c = mix(c, white, s * 0.96f);
                }
                if (f.weather == Weather::Rain && p.stuff != Stuff::Dark) { // wet: the sky shows in what faces it
                    const float run = paint::fbm(seed_ + 71, du / 0.7f, dv / 6);
                    c = mix(times(c, 0.86f), rgb(f.parchment ? 0xe6e2d0 : 0xb9c6d0),
                            ease(0.45f, 0.9f, d.n.z) * ease(0.5f, 0.66f, run) * 0.42f);
                }
                if (p.glow > 0) { // its own light: pale in the middle, its color toward the edge
                    const float core = std::max(0.0f, seen(d.n).z);
                    c = mix(mix(c, rgb(p.color), 0.85f), rgb(0xffffff), 0.45f * core * core);
                }
                const float heat = heat_ ? heat_({d.x, d.y, d.z}) : 0.0f;
                if (heat > 0) c = heated(c, heat, rgb(hot_), f.parchment);
                const C inked = mix(dark, times(c, 0.45f), 0.3f);
                c = mix(c, inked, pen[i] * (1 - 0.75f * ease(0.42f, 0.6f, heat)));
                a = 1;
            }
            float keep = 1;
            if (f.melt > 0) {
                // The foot: found from this spot, or from what is drawn just above it.
                float z = d.tri >= 0 ? d.z : 0;
                const float rough = (paint::fbm(seed_ + 60, ux / 2.5f, uy / 2.5f) - 0.5f) * f.melt * 1.5f;
                keep = ease(0, f.melt, z + rough);
            }
            if (f.deep > 0) {
                float z = d.z;
                if (d.tri < 0) { // an outline: as deep as what it goes around
                    z = -1e9f;
                    for (int s = 0; s < 16 && a > 0; ++s) {
                        const float turn = static_cast<float>(s) * 0.785398f, r = k * (s < 8 ? 0.45f : 0.9f);
                        const int qx = x + static_cast<int>(std::cos(turn) * r),
                                  qy = y + static_cast<int>(std::sin(turn) * r);
                        if (qx < 0 || qy < 0 || qx >= w || qy >= h) continue;
                        const Dot& q = dots[static_cast<std::size_t>(qy) * static_cast<std::size_t>(w) +
                                            static_cast<std::size_t>(qx)];
                        if (q.tri >= 0) z = std::max(z, q.z);
                    }
                }
                z += (paint::fbm(seed_ + 61, ux / 2, uy / 2) - 0.5f) * 0.8f;
                if (z < 0) {
                    c = mix(c, f.parchment ? rgb(0xc9b184) : rgb(0x2f6c8c), 0.62f);
                    keep *= 0.5f * ease(-f.deep, 0, z);
                }
            }
            a *= keep;
            if (tint[i] > 0) {
                C over = rgb(tinted[i]);
                if (f.parchment) over = rgb(0x6b4426);
                c = mix(c, over, tint[i]);
                a = std::max(a, tint[i]);
            }
            rgba[i * 4] = std::clamp(c.r, 0.0f, 1.0f) * a;
            rgba[i * 4 + 1] = std::clamp(c.g, 0.0f, 1.0f) * a;
            rgba[i * 4 + 2] = std::clamp(c.b, 0.0f, 1.0f) * a;
            rgba[i * 4 + 3] = a;
        }

    // Shade on the ground around the foot: soft, and longer away from the light.
    if (f.ground > 0 && f.light == Finish::Light::No) {
        const int cell = std::max(1, static_cast<int>(k * 0.5f)), gw = w / cell + 1, gh = h / cell + 1;
        std::vector<float> g(static_cast<std::size_t>(gw) * static_cast<std::size_t>(gh), 0.0f);
        for (int y = 0; y < gh; ++y)
            for (int x = 0; x < gw; ++x) {
                // The spot on the ground that shows here.
                const float sx = static_cast<float>(x * cell) / k + x0,
                            sy = (static_cast<float>(y * cell) / k + y0) / kSinUp;
                const V spot = f.above ? V{sx, sy * kSinUp, 0} : V{(sx + sy) * kTurn, (sy - sx) * kTurn, 0};
                g[static_cast<std::size_t>(y) * static_cast<std::size_t>(gw) + static_cast<std::size_t>(x)] =
                    shadowAt(spot, {0, 0, 1}, 9);
            }
        for (int pass = 0; pass < 6; ++pass) {
            std::vector<float> b = g;
            for (int y = 1; y + 1 < gh; ++y)
                for (int x = 1; x + 1 < gw; ++x) {
                    float s = 0;
                    for (int j = -1; j <= 1; ++j)
                        for (int q = -1; q <= 1; ++q)
                            s += g[static_cast<std::size_t>(y + j) * static_cast<std::size_t>(gw) +
                                   static_cast<std::size_t>(x + q)];
                    b[static_cast<std::size_t>(y) * static_cast<std::size_t>(gw) + static_cast<std::size_t>(x)] = s / 9;
                }
            g = std::move(b);
        }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float fx = static_cast<float>(x) / static_cast<float>(cell),
                            fy = static_cast<float>(y) / static_cast<float>(cell);
                const int gx = std::min(gw - 2, static_cast<int>(fx)), gy = std::min(gh - 2, static_cast<int>(fy));
                const float tx = fx - static_cast<float>(gx), ty = fy - static_cast<float>(gy);
                const auto q = [&](int i, int j) {
                    return g[static_cast<std::size_t>(j) * static_cast<std::size_t>(gw) + static_cast<std::size_t>(i)];
                };
                const float s = (q(gx, gy) * (1 - tx) + q(gx + 1, gy) * tx) * (1 - ty) +
                                (q(gx, gy + 1) * (1 - tx) + q(gx + 1, gy + 1) * tx) * ty;
                float* p =
                    &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) *
                          4];
                const float a = std::min(0.75f, s * 0.6f * f.ground) * (1 - p[3]);
                const C c = f.parchment ? rgb(0x5a3a22) : rgb(0x17110c);
                p[0] += c.r * a, p[1] += c.g * a, p[2] += c.b * a, p[3] += a;
            }
    }

    if (f.square > 0) {
        const float c = std::cos(f.squareTurn), q = std::sin(f.squareTurn);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float sx = static_cast<float>(x) / k + x0, sy = static_cast<float>(y) / k + y0, up = sy / kSinUp;
                const V a = f.above ? V{sx, sy, 0} : V{(sx + up) * kTurn, (up - sx) * kTurn, 0};
                if (std::max(std::fabs(a.x * c + a.y * q), std::fabs(a.y * c - a.x * q)) <= f.square) continue;
                std::fill_n(rgba.begin() + (static_cast<std::ptrdiff_t>(y) * w + x) * 4, 4, 0.0f);
            }
    }

    out.rgba.assign(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4, 0);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            float s[4] = {};
            for (int j = 0; j < kFine; ++j)
                for (int i = 0; i < kFine; ++i)
                    for (std::size_t c = 0; c < 4; ++c)
                        s[c] += rgba[(static_cast<std::size_t>(y * kFine + j) * static_cast<std::size_t>(w) +
                                      static_cast<std::size_t>(x * kFine + i)) *
                                         4 +
                                     c];
            if (s[3] <= 0) continue;
            std::uint8_t* p = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) +
                                         static_cast<std::size_t>(x)) *
                                        4];
            for (std::size_t c = 0; c < 3; ++c)
                p[c] = static_cast<std::uint8_t>(std::clamp(s[c] / s[3] * 255 + 0.5f, 0.0f, 255.0f));
            p[3] = static_cast<std::uint8_t>(std::clamp(s[3] / (kFine * kFine) * 255 + 0.5f, 0.0f, 255.0f));
        }
    return out;
}

} // namespace dnd::stamps
