#include "core/stamp_beast_pen.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {
Spot wayAt(const Path& p, float t) { // which way the line goes there
    const Spot a = spotAlong(p, t - 0.02f), b = spotAlong(p, t + 0.02f);
    const float n = std::max(1e-4f, std::hypot(b.x - a.x, b.y - a.y));
    return {(b.x - a.x) / n, (b.y - a.y) / n};
}
float longOf(const Path& p) {
    float n = 0;
    for (std::size_t i = 1; i < p.size(); ++i) n += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    return n;
}
} // namespace

float Body::at(float t) const {
    const float p = std::clamp(t, 0.0f, 1.0f) * static_cast<float>(r.size() - 1);
    const auto i = std::min(static_cast<std::size_t>(p), r.size() - 2);
    return r[i] + (r[i + 1] - r[i]) * (p - static_cast<float>(i));
}
float Body::low(float t) const {
    if (touches <= 0) return low0 + (low1 - low0) * t;
    return t < touches ? low0 + (lowTouch - low0) * t / touches
                       : lowTouch + (low1 - lowTouch) * (t - touches) / (1 - touches);
}
Spot Body::back(float t, float off) const {
    const Spot m = spotAlong(mid, t), w = wayAt(mid, t);
    return {m.x + w.y * at(t) * off, m.y - w.x * at(t) * off};
}

Body bodyOf(const Path& through, const std::vector<float>& r, int per) {
    static const Drawn steady(1, 1, 1, 1);
    Body b;
    b.mid = shaky(through, per, steady, 1, 0);
    b.r = r;
    return b;
}

// What stands `h` over the water throws its shadow to the lower right.
void Beast::cast(const Path& p, const std::function<float(std::size_t)>& low) {
    if (!shadows_) return;
    Path out;
    out.reserve(p.size());
    for (std::size_t i = 0; i < p.size(); ++i) {
        const float h = std::max(0.0f, low(i) - p[i].y);
        out.push_back({p[i].x + 0.48f * h, p[i].y + h + 0.42f * h});
    }
    shade_.push_back(std::move(out));
}

void Beast::body(const Body& b, const Skin& s, int salt) {
    Path left, right, all;
    std::vector<float> low;
    constexpr int kSteps = 56;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps, rough = 1 + 0.07f * (d_.chance(salt + i) - 0.5f);
        left.push_back(b.back(t, rough)), right.push_back(b.back(t, -rough));
    }
    all = left;
    for (int i = 0; i <= kSteps; ++i) low.push_back(b.low(static_cast<float>(i) / kSteps));
    all.insert(all.end(), right.rbegin(), right.rend());
    low.insert(low.end(), low.rbegin(), low.rend());
    cast(all, [low](std::size_t i) { return low[i]; });
    parts_.emplace_back([this, b, s, salt, left, right, all] {
        const float whole = longOf(b.mid);
        const auto seed = static_cast<std::uint32_t>(salt);
        // It goes into the water level, whichever way it leans there.
        const Spot in = b.mid.front(), out = b.mid.back();
        const auto solid = [&](float t, float y) {
            float s = 1;
            if (b.wet0 && t < 0.3f) s = 1 - ease(in.y - 3.5f, in.y - 0.5f, y);
            if (b.wet1 && t > 0.7f) s = std::min(s, 1 - ease(out.y - 3.5f, out.y - 0.5f, y));
            return s;
        };
        d_.fill(all, [&](float x, float y) {
            const Near n = nearest(b.mid, x, y);
            const Spot m = spotAlong(b.mid, n.along), w = wayAt(b.mid, n.along);
            const float r = std::max(0.05f, b.at(n.along)),
                        side = std::clamp(((x - m.x) * w.y - (y - m.y) * w.x) / r, -1.0f, 1.0f);
            // Round: lit from the upper left, deepest short of the far edge.
            const float nx = side * w.y, ny = -side * w.x, up = -(0.42f * nx + 0.90f * ny);
            const float go = n.along * whole;
            const float cloud = paint::fbm(seed + 1, x / 6, y / 6) - 0.5f,
                        hair = paint::noise(seed + 2, go / 0.75f + 1.1f * side * side, side * 1.6f) - 0.5f,
                        flake = paint::noise(seed + 3, go / 1.9f, side * r / 1.5f) - 0.5f;
            float l = 0.45f + 0.54f * up + s.rough * (0.75f * cloud + 0.60f * hair + 0.62f * flake);
            l -= 0.25f * ease(0.72f, 1, std::abs(side)) * (up < 0 ? 1.0f : 0.3f);
            const Tone main = mix(s.c.main, s.other, s.turns * ease(0.15f, 0.8f, n.along));
            Tone t = l < 0.45f ? mix(lit(main, 0.42f), main, ease(-0.15f, 0.45f, l))
                               : mix(main, mix(main, s.c.pale, 0.9f), ease(0.45f, 1.1f, l));
            if (s.bellyWide > 0) {
                const float in = ease(1 - 2 * s.bellyWide - 0.05f, 1 - 2 * s.bellyWide + 0.05f, -side);
                const float fold = std::abs(std::fmod(go / 2.1f, 1.0f) - 0.5f) > 0.42f ? 0.72f : 1.0f;
                t = mix(t, lit(s.belly, (0.72f + 0.5f * l) * fold), in);
            }
            const float g = d_.speck(x, y, 3);
            if (g > 0.93f) t = mix(t, s.c.line, 0.45f);
            if (g < 0.05f) t = mix(t, s.c.pale, 0.4f);
            return Ink{t, solid(n.along, y)};
        });
        const auto dry = [&](const Path& p) {
            Path out2;
            for (std::size_t i = 0; i < p.size(); ++i)
                if (solid(static_cast<float>(i) / static_cast<float>(p.size() - 1), p[i].y) > 0.4f)
                    out2.push_back(p[i]);
            return out2;
        };
        d_.line(dry(left), s.pen, s.c.line, 0.6f, 0.6f);
        d_.line(dry(right), s.pen * 1.15f, s.c.line, 0.6f, 0.6f);
        const int marks = static_cast<int>(s.scales * whole / 3.4f);
        for (int i = 0; i < marks; ++i) { // loose scales: small hooks, the ends of them to the tail
            const int k = salt + 400 + i * 5;
            const float t = 0.06f + 0.88f * d_.chance(k), off = -0.55f + 1.35f * d_.chance(k + 1),
                        h = 0.11f + 0.08f * d_.chance(k + 2), e = (1.0f + 0.9f * d_.chance(k + 3)) / whole;
            if (solid(t, b.back(t, off).y + 1) < 0.9f) continue;
            d_.line({b.back(t, off + h), b.back(t + e, off + h * 0.4f), b.back(t + e * 1.05f, off - h * 0.3f),
                     b.back(t + e * 0.1f, off - h)},
                    0.65f, d_.chance(k + 4) < 0.25f ? s.c.pale : s.c.line, 0.4f, 0.3f, 0.8f);
        }
    });
}

void Beast::plate(const Path& p, const PenColors& c, float low, int salt, float pen, Spot light) {
    cast(p, [low](std::size_t) { return low; });
    parts_.emplace_back([this, p, c, salt, pen, light] {
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (const Spot& s : p)
            x0 = std::min(x0, s.x), x1 = std::max(x1, s.x), y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
        const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, half = std::max(0.5f, std::max(x1 - x0, y1 - y0) / 2);
        const auto seed = static_cast<std::uint32_t>(salt);
        d_.fill(p, [&](float x, float y) {
            const float across = ((x - cx) * light.x + (y - cy) * light.y) / half,
                        along = ((x - cx) * light.y - (y - cy) * light.x);
            const float hair = paint::noise(seed + 1, along / 0.7f, across * 1.3f) - 0.5f,
                        cloud = paint::fbm(seed + 2, x / 4, y / 4) - 0.5f;
            const float l = 0.5f + 0.42f * across + 0.4f * hair + 0.5f * cloud;
            return Ink{
                l < 0.45f ? mix(c.dark, c.main, ease(-0.1f, 0.45f, l)) : mix(c.main, c.pale, ease(0.45f, 1.05f, l)), 1};
        });
        Path all = p;
        all.push_back(p.front()), all.push_back(p[1]);
        d_.line(all, pen, c.line, 1, 1);
    });
}
void Beast::line(const Path& p, float wide, Tone t, float start, float end) {
    parts_.emplace_back([this, p, wide, t, start, end] { d_.line(p, wide, t, start, end, 0.95f); });
}
void Beast::spot(const Path& p, Tone t) {
    parts_.emplace_back([this, p, t] { d_.fill(p, t); });
}
void Beast::ripples(Spot at, float wide, int salt) {
    parts_.emplace_back([this, at, wide, salt] {
        const Tone dark = toneOf(0x12212a);
        for (int ring = 0; ring < 3; ++ring) { // open rings around it, drawn in a few strokes each
            const float rx = wide * (1.10f + 0.27f * static_cast<float>(ring)), ry = rx * 0.42f;
            float a = ring == 0 ? -0.5f : -0.3f + 1.2f * d_.chance(salt + ring);
            const int strokes = ring == 0 ? 2 : 3 - ring + static_cast<int>(2 * d_.chance(salt + 7 + ring));
            for (int i = 0; i < strokes; ++i) {
                const int k = salt + 10 + ring * 20 + i * 2;
                const float span = (ring == 0 ? 1.9f : 0.95f) * (0.75f + 0.4f * d_.chance(k));
                Path p;
                for (int q = 0; q <= 14; ++q) {
                    const float b = a + span * static_cast<float>(q) / 14;
                    p.push_back({at.x + rx * std::cos(b), at.y + ry * std::sin(b)});
                }
                d_.line(p, ring == 0 ? 1.5f : 1.1f, dark, 0.15f, 0.15f, 0.95f - 0.15f * static_cast<float>(ring));
                a += span + 0.2f + 0.5f * d_.chance(k + 1);
            }
        }
    });
}

void Beast::finish(bool parchment) {
    if (!shade_.empty()) d_.shade(shade_, parchment ? toneOf(0x4a3220) : toneOf(0x14242c), parchment ? 0.22f : 0.42f);
    for (const auto& p : parts_) p();
}

void fins(Beast& b, const Body& on, float from, float to, int many, float tall, float wide, float lean,
          const PenColors& c, int salt, float off) {
    static const Drawn dice(1, 1, 1, 77);
    for (int i = 0; i < many; ++i) { // thorns with hollow sides, no two alike
        const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(many),
                    t = from + (to - from) * (u + 0.55f * (dice.chance(salt + i) - 0.5f) / static_cast<float>(many));
        const float h = tall * (0.42f + 0.62f * dice.chance(salt + 40 + i)),
                    w = wide * (0.85f + 0.7f * dice.chance(salt + 80 + i));
        const Spot a = on.back(t - w, off), e = on.back(t + w, off), m = on.back(t, 1);
        const float n = std::max(0.01f, std::hypot(e.x - a.x, e.y - a.y));
        const Spot tx{(e.x - a.x) / n, (e.y - a.y) / n}, up{tx.y, -tx.x};
        const auto at = [&](float along, float high) {
            return Spot{m.x + tx.x * along + up.x * high, m.y + tx.y * along + up.y * high};
        };
        const float l = lean * h;
        b.plate({a, at(-n * 0.27f + l * 0.18f, h * 0.34f), at(-n * 0.08f + l * 0.62f, h * 0.72f), at(l, h),
                 at(n * 0.14f + l * 0.7f, h * 0.62f), at(n * 0.24f + l * 0.35f, h * 0.24f), e},
                c, on.low(t), salt + 200 + i * 9, 1.1f);
        b.line({at(-n * 0.05f, 0), at(l * 0.55f, h * 0.6f)}, 0.6f, c.line, 0.2f);
    }
}

void web(Beast& b, const Body& on, float from, float to, int many, float tall, float lean, const PenColors& c,
         int salt) {
    static const Drawn dice(1, 1, 1, 79);
    Path edge, foot;
    std::vector<Path> ribs;
    for (int i = 0; i <= many * 8; ++i) { // the skin sags between one spine and the next
        const float u = static_cast<float>(i) / static_cast<float>(many * 8), t = from + (to - from) * u;
        const int spine = i / 8;
        const float f = static_cast<float>(i % 8) / 8, sag = std::pow(std::abs(2 * f - 1), 2.2f);
        const float end = std::min(1.0f, 5 * std::min(u, 1 - u) + 0.15f);
        const float high =
            tall * end * (0.16f + sag * (0.75f + 0.35f * dice.chance(salt + (f < 0.5f ? spine : spine + 1))));
        const Spot m = on.back(t, 1), a = on.back(t - 0.01f, 1), e = on.back(t + 0.01f, 1);
        const float n = std::max(0.01f, std::hypot(e.x - a.x, e.y - a.y));
        const Spot tx{(e.x - a.x) / n, (e.y - a.y) / n}, up{tx.y, -tx.x};
        edge.push_back({m.x + up.x * high + tx.x * high * lean * sag, m.y + up.y * high + tx.y * high * lean * sag});
        foot.push_back(on.back(t, 0.7f));
        if (i % 8 == 0) ribs.push_back({on.back(t, 0.85f), edge.back()});
    }
    Path all = edge;
    all.insert(all.end(), foot.rbegin(), foot.rend());
    b.plate(all, c, on.low((from + to) / 2), salt + 300, 1.7f, {-0.2f, -0.98f});
    for (const Path& r : ribs) b.line(r, 1.0f, c.line, 0.6f, 0.5f);
}

void cups(Beast& b, const Body& on, float from, float to, float side, const PenColors& c, int salt, float big) {
    static const Drawn dice(1, 1, 1, 83);
    const float whole = longOf(on.mid);
    int i = salt;
    for (float go = from * whole; go < to * whole; i += 4) {
        const float t = go / whole, r = on.at(t), q = std::max(0.5f, r * big * (0.78f + 0.5f * dice.chance(i)));
        const Spot m = on.back(t, side * (0.92f + 0.12f * dice.chance(i + 1))), w = wayAt(on.mid, t);
        // Seen from the side they are flat: wide along the arm, short across it.
        const auto oval = [&](float k, float shift) {
            Path p;
            for (int a = 0; a < 14; ++a) {
                const float g = 2 * kPi * static_cast<float>(a) / 14, u = q * k * std::cos(g),
                            v = q * k * 0.72f * std::sin(g) + shift * q;
                p.push_back({m.x + w.x * u + w.y * v * side, m.y + w.y * u - w.x * v * side});
            }
            return p;
        };
        Path edge = oval(1, 0);
        b.spot(edge, mix(c.main, c.pale, 0.5f + 0.5f * dice.chance(i + 2)));
        if (q > 0.9f) b.spot(oval(0.55f, 0.1f), mix(c.main, c.dark, 0.7f));
        edge.push_back(edge[0]), edge.push_back(edge[1]);
        b.line(edge, std::min(1.1f, 0.4f + q * 0.3f), c.line, 1, 1);
        go += q * (2.15f + 0.9f * dice.chance(i + 3));
    }
}

} // namespace dnd::stamps
