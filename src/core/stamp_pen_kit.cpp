#include "core/stamp_pen_kit.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

PenColors inkOf(Tone main, Tone pale, Tone line) { return {pale, main, lit(main, 0.5f), line}; }

void PenKit::face(const Path& p, const PenColors& c, float light, float grain, float pen, float up) {
    const int salt = next();
    const auto seed = static_cast<std::uint32_t>(salt);
    const float gx = std::cos(grain), gy = std::sin(grain);
    float y0 = 1e9f, y1 = -1e9f;
    for (const Spot& s : p) y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
    d_.fill(p, [&](float x, float y) {
        const float along = x * gx + y * gy, across = -x * gy + y * gx;
        const float l = light + 0.34f * (paint::noise(seed, along / 5, across / 0.7f) - 0.5f) +
                        0.30f * (paint::fbm(seed + 1, x / 4, y / 4) - 0.5f) -
                        0.16f * (y - y0) / std::max(1.0f, y1 - y0) + 0.06f;
        const Tone t = l < 0.5f ? mix(c.dark, c.main, ease(0, 0.5f, l)) : mix(c.main, c.pale, ease(0.5f, 1, l));
        return Ink{d_.weathered(t, up, l, x, y), 1};
    });
    if (pen <= 0) return;
    Path around = p;
    around.push_back(p[0]), around.push_back(p[1]);
    d_.line(around, pen, line_, 1, 1);
}

void PenKit::stroke(const Path& p, float wide, float start, float end, float strong) {
    d_.line(p, wide, line_, start, end, strong);
}

void PenKit::boards(const Path& top, const Path& low, int many, const PenColors& c, float light, float torn0,
                    float torn1) {
    const int salt = next();
    const auto at = [&](float t, float q) {
        const Spot a = spotAlong(top, t), b = spotAlong(low, t);
        return Spot{a.x + (b.x - a.x) * q, a.y + (b.y - a.y) * q};
    };
    const auto n = static_cast<float>(many);
    for (int i = 0; i < many; ++i) {
        const float q0 = static_cast<float>(i) / n, q1 = static_cast<float>(i + 1) / n,
                    t0 = torn0 * d_.chance(salt + i * 7), t1 = 1 - torn1 * d_.chance(salt + i * 7 + 1);
        Path up, down;
        for (int k = 0; k <= 12; ++k) {
            const float t = t0 + (t1 - t0) * static_cast<float>(k) / 12;
            up.push_back(at(t, q0)), down.push_back(at(t, q1));
        }
        if (torn0 > 0) down.front() = at(std::min(t1, t0 + 0.05f), q1);
        if (torn1 > 0) up.back() = at(std::max(t0, t1 - 0.05f), q0);
        Path strip = up;
        strip.insert(strip.end(), down.rbegin(), down.rend());
        const auto seed = static_cast<std::uint32_t>(salt + i * 11);
        const float own = light + 0.24f * (d_.chance(salt + i * 7 + 2) - 0.5f) - 0.22f * q0;
        d_.fill(strip, [&](float x, float y) {
            const float l = own + 0.5f * (paint::noise(seed, x / 4, y / 0.8f) - 0.5f) +
                            0.3f * (paint::fbm(seed + 1, x / 3, y / 3) - 0.5f);
            Tone t = l < 0.5f ? mix(c.dark, c.main, ease(0, 0.5f, l)) : mix(c.main, c.pale, ease(0.5f, 1, l));
            t = mix(t, toneOf(0x5c6234),
                    0.55f *
                        ease(0.55f, 1, q0 + 0.5f * (paint::fbm(seed + 2, x / 5, y / 5) - 0.5f))); // weed near the water
            return Ink{d_.weathered(t, 0, 0.5f, x, y), 1};
        });
        d_.line(down, 0.75f, line_, 0.8f, 0.8f, 0.9f);
        if (torn0 > 0) d_.line({up.front(), down.front()}, 1, line_, 1, 1);
        if (torn1 > 0) d_.line({up.back(), down.back()}, 1, line_, 1, 1);
        const float joint = 0.15f + 0.7f * d_.chance(salt + i * 7 + 3);
        if (joint > t0 && joint < t1) d_.line({at(joint, q0), at(joint, q1)}, 0.7f, line_, 0.8f, 0.8f, 0.8f);
        if (i == 0) d_.line(up, 1.5f, line_, 1, 1);
        if (i == many - 1) d_.line(down, 1.5f, line_, 1, 1);
    }
    if (torn0 <= 0) d_.line({at(0, 0), at(0, 0.5f), at(0, 1)}, 1.5f, line_, 1, 1);
    if (torn1 <= 0) d_.line({at(1, 0), at(1, 0.5f), at(1, 1)}, 1.5f, line_, 1, 1);
}

void PenKit::pole(Spot a, Spot b, float wide, const PenColors& c) {
    const float n = std::max(0.1f, std::hypot(b.x - a.x, b.y - a.y)), ux = -(b.y - a.y) / n, uy = (b.x - a.x) / n;
    const float s = ux + uy < 0 ? 1.0f : -1.0f; // the lit side is up and left
    d_.line({a, b}, wide + 2, line_, 1, 1);
    d_.line({a, b}, wide, c.main, 1, 1);
    d_.line({{a.x + s * ux * wide * 0.22f, a.y + s * uy * wide * 0.22f},
             {b.x + s * ux * wide * 0.22f, b.y + s * uy * wide * 0.22f}},
            wide * 0.42f, c.pale, 1, 1, 0.8f);
    if (std::abs(b.x - a.x) > std::abs(b.y - a.y))
        d_.cap({{a.x, a.y - wide * 0.3f}, {b.x, b.y - wide * 0.3f}}, wide * 0.6f);
    const int salt = next(), marks = static_cast<int>(n / 5);
    for (int i = 0; i < marks; ++i) {
        const float t = (static_cast<float>(i) + d_.chance(salt + i)) / static_cast<float>(marks + 1), h = wide * 0.45f;
        const Spot m{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        d_.line({{m.x - s * ux * h, m.y - s * uy * h}, {m.x + s * ux * h * 0.2f, m.y + s * uy * h * 0.2f}}, 0.6f, line_,
                0.9f, 0.2f, 0.8f);
    }
}

void PenKit::rope(Spot a, Spot b, float sag) {
    Path p;
    for (int i = 0; i <= 12; ++i) {
        const float t = static_cast<float>(i) / 12;
        p.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t + sag * 4 * t * (1 - t)});
    }
    d_.line(p, 0.8f, line_, 1, 1, 0.95f);
}

void PenKit::rock(Spot f, float w, float h) {
    const int salt = next();
    const PenColors c{toneOf(0xc2c2b6), toneOf(0x92948a), toneOf(0x5c5f58), line_};
    const auto at = [&](float u, float v, int n) {
        return Spot{f.x + (u + sway(d_, salt + n, 0.05f)) * w, f.y - (v + sway(d_, salt + n + 20, 0.05f)) * h};
    };
    const Spot top = at(0.04f, 1, 1), heart = at(0.12f, 0.42f, 2), right = at(0.5f, 0.3f, 3), low = at(0.2f, 0, 4);
    face({at(-0.5f, 0.02f, 5), at(-0.42f, 0.5f, 6), at(-0.2f, 0.88f, 7), top, at(0.32f, 0.8f, 8), right,
          at(0.46f, 0, 9), low},
         c, 0.62f, 1.2f, 0, 0.42f);
    face({top, at(0.32f, 0.8f, 8), right, at(0.46f, 0, 9), low, heart}, c, 0.24f, 1.4f, 0);
    Path edge{at(-0.5f, 0.02f, 5), at(-0.42f, 0.5f, 6), at(-0.2f, 0.88f, 7), top, at(0.32f, 0.8f, 8), right,
              at(0.46f, 0, 9)};
    d_.line(edge, 1.35f, line_, 0.8f, 0.8f);
    d_.line({top, heart, low}, 0.9f, line_, 0.9f, 0.3f);
    d_.line({heart, at(-0.14f, 0.3f, 10), at(-0.2f, 0.1f, 11)}, 0.75f, line_, 0.8f, 0.1f);
}

void PenKit::waves(Spot at, float wide, int many) {
    const int salt = next();
    for (int i = 0; i < many; ++i) {
        const int k = salt + 100 + i * 5;
        const float ring = 1 + 0.16f * static_cast<float>(i % 3), from = 0.15f + 0.75f * d_.chance(k) * kPi,
                    span = 0.5f + 0.7f * d_.chance(k + 1), dir = d_.chance(k + 2) < 0.5f ? 1.0f : -1.0f;
        Path p;
        for (int q = 0; q <= 16; ++q) {
            const float t = static_cast<float>(q) / 16, a = from + span * t,
                        r = 1 + 0.04f * std::sin(t * 11 + d_.chance(k + 3) * 6);
            p.push_back(
                {at.x + dir * 0.5f * wide * ring * r * std::cos(a), at.y + 0.13f * wide * ring * r * std::sin(a)});
        }
        d_.line(p, 1.35f - 0.25f * static_cast<float>(i % 3), line_, 0.15f, 0.15f, 0.9f);
    }
}

namespace {
const Tone kWindowLight = toneOf(0xffc866);
Path oblong(Spot at, float w, float h) {
    return {{at.x - w / 2, at.y}, {at.x + w / 2, at.y}, {at.x + w / 2, at.y - h}, {at.x - w / 2, at.y - h}};
}
} // namespace

bool PenKit::pane(const Path& around, Tone tone) {
    d_.fill(around, tone);
    const bool lit = d_.lit(panes_++);
    if (lit) d_.shine(around, kWindowLight);
    return lit;
}

bool PenKit::window(Spot at, float w, float h) { return pane(oblong(at, w, h), line_); }

void PenKit::gate(Spot at, float w, float h) { d_.fill(oblong(at, w, h), line_); }

void PenKit::flame(const Path& around, const PenColors& c) {
    face(around, c, 0.8f, 1.5f, 0.9f);
    d_.shine(around, toneOf(0xffa03c));
    float x = 0, y = -1e9f;
    for (const Spot& s : around) x += s.x / static_cast<float>(around.size()), y = std::max(y, s.y);
    d_.pool({x, y}, 15, toneOf(0xffa03c), 0.8f);
}

void PenKit::house(Spot o, const House& h, const PenColors& roof, const PenColors& wall) {
    const float m = h.mirrored ? -1.0f : 1.0f;
    const auto at = [&](float a, float b, float up) {
        return Spot{o.x + m * (a * 0.88f - b * 0.80f), o.y - a * 0.34f - b * 0.44f - up};
    };
    const float L = h.long_, W = h.wide, H = h.high, R = h.roof, e = 0.09f * W;
    const float front = h.mirrored ? 0.34f : 0.72f, side = h.mirrored ? 0.64f : 0.34f;
    face({at(0, 0, 0), at(0, W, 0), at(0, W, H), at(0, W / 2, H + R), at(0, 0, H)}, wall, front, 1.5f, 1.1f);
    face({at(0, 0, 0), at(L, 0, 0), at(L, 0, H), at(0, 0, H)}, wall, side, 1.5f, 1.1f);
    // The far side of the roof shows as a rim along the gable.
    face({at(-e, W + e, H - e), at(-e, W / 2, H + R + 0.6f), at(e, W / 2, H + R + 0.6f), at(e, W + e, H - e)}, roof,
         front, 1.2f, 1, 0.5f);
    const Path near{at(-e, -e, H - e), at(L + e, -e, H - e), at(L + e, W / 2, H + R + 0.6f),
                    at(-e, W / 2, H + R + 0.6f)};
    face(near, roof, h.mirrored ? 0.72f : 0.52f, 1.35f * m, 1.25f, 0.64f);
    const int salt = next(), rows = std::max(2, static_cast<int>(L / 3.4f));
    for (int i = 1; i < rows; ++i) { // where the tiles meet
        const float t = (static_cast<float>(i) + sway(d_, salt + i, 0.25f)) / static_cast<float>(rows),
                    a = d_.chance(salt + 30 + i) * 0.4f;
        const Spot p{near[0].x + (near[1].x - near[0].x) * t, near[0].y + (near[1].y - near[0].y) * t},
            q{near[3].x + (near[2].x - near[3].x) * t, near[3].y + (near[2].y - near[3].y) * t};
        d_.line({{p.x + (q.x - p.x) * a, p.y + (q.y - p.y) * a},
                 {p.x + (q.x - p.x) * (a + 0.45f), p.y + (q.y - p.y) * (a + 0.45f)}},
                0.6f, line_, 0.7f, 0.2f, d_.winter() ? 0.3f : 0.7f);
    }
    for (int i = 0; i < h.windows; ++i) {
        const float a = L * (static_cast<float>(i) + 0.7f) / (static_cast<float>(h.windows) + 0.4f);
        if (window(at(a, 0, H * 0.30f), 1.5f, H * 0.34f)) d_.pool(at(a, -2.6f, 0), 5, kWindowLight, 0.5f);
    }
    if (h.windows > 0 && window(at(0, W * 0.5f, 0), 1.9f, H * 0.62f))
        d_.pool(at(-2.6f, W * 0.5f, 0), 5, kWindowLight, 0.5f);
}

void PenKit::tower(Spot f, const Tower& t, const PenColors& roof, const PenColors& wall) {
    const float w = t.wide / 2, up = f.y - t.high, x1 = f.x + t.lean, bulge = t.square ? 0.10f : 0.22f;
    const auto seed = static_cast<std::uint32_t>(next());
    Path body{{f.x - w, f.y}, {x1 - w, up}, {x1 + w, up}, {f.x + w, f.y}, {f.x, f.y + w * bulge * 1.6f}};
    d_.fill(body, [&](float x, float y) {
        const float u = (x - f.x - t.lean * (f.y - y) / t.high) / w;
        const float stone = paint::noise(seed, x / 1.5f, y / 1.1f) - 0.5f,
                    l = (t.square ? (u < 0.1f ? 0.72f : 0.26f) : 0.58f - 0.42f * u) + 0.42f * stone;
        const Tone own =
            l < 0.5f ? mix(wall.dark, wall.main, ease(0, 0.5f, l)) : mix(wall.main, wall.pale, ease(0.5f, 1, l));
        return Ink{d_.weathered(own, 0, l, x, y), 1};
    });
    body.push_back(body[0]), body.push_back(body[1]);
    d_.line(body, 1.2f, line_, 1, 1);
    const int rows = static_cast<int>(t.high / 9);
    for (int i = 0; i < rows; ++i)
        window({f.x + t.lean * 0.5f + (i % 2 ? 0.28f : -0.18f) * w, up + 6.5f + 8.5f * static_cast<float>(i)}, 1.5f,
               2.6f);
    const float c = w * 1.24f, cap = std::max(2.6f, w * 0.6f); // a wider head
    face(
        {{x1 - c, up + 0.8f}, {x1 - c, up - cap}, {x1 + c, up - cap}, {x1 + c, up + 0.8f}, {x1, up + 0.8f + w * bulge}},
        wall, 0.55f, 1.5f, 1.15f);
    float tip = up - cap;
    if (t.roof > 0) {
        const float r = c * 1.18f, low = up - cap + 0.8f;
        const Path cone{{x1 - r, low},      {x1 - r * 0.42f, low - t.roof * 0.5f},
                        {x1, low - t.roof}, {x1 + r * 0.42f, low - t.roof * 0.5f},
                        {x1 + r, low},      {x1, low + r * 0.34f}};
        d_.fill(cone, [&](float x, float y) {
            const float u = (x - x1) / std::max(0.6f, r * (y - low + t.roof) / t.roof),
                        l = 0.56f - 0.42f * u + 0.4f * (paint::noise(seed + 2, x / 0.9f, y / 2) - 0.5f);
            const Tone own =
                l < 0.5f ? mix(roof.dark, roof.main, ease(0, 0.5f, l)) : mix(roof.main, roof.pale, ease(0.5f, 1, l));
            // A steep one keeps less of its snow, most of it low down.
            const float steep = std::clamp(t.roof / (r * 4), 0.0f, 1.0f), v = (y - low + t.roof) / t.roof;
            return Ink{d_.weathered(own, 0.66f - 0.3f * steep + 0.12f * (v - 0.5f), l, x, y), 1};
        });
        Path around = cone;
        around.push_back(cone[0]), around.push_back(cone[1]);
        d_.line(around, 1.2f, line_, 1, 1);
        tip = low - t.roof;
    } else
        for (int i = -1; i <= 1; ++i) {
            const float x = x1 + static_cast<float>(i) * c * 0.7f, q = c * 0.24f;
            face({{x - q, up - cap}, {x - q, up - cap - 2.2f}, {x + q, up - cap - 2.2f}, {x + q, up - cap}}, wall, 0.6f,
                 1.5f, 1);
            d_.cap({{x - q, up - cap - 2.2f}, {x + q, up - cap - 2.2f}}, 1.3f);
        }
    if (t.flag) {
        d_.line({{x1, tip}, {x1, tip - 6}}, 0.9f, line_, 1, 1);
        face({{x1, tip - 6}, {x1 + 5, tip - 5.2f}, {x1 + 3.8f, tip - 4}, {x1 + 5, tip - 2.6f}, {x1, tip - 2.8f}}, roof,
             0.6f, 0, 0.8f);
    }
}

void PenKit::dome(Spot f, float w, float h, const PenColors& c, const PenColors& wall, float walls) {
    const int salt = next();
    const auto seed = static_cast<std::uint32_t>(salt);
    const float r = w / 2, low = f.y - walls;
    if (walls > 0)
        face({{f.x - r * 0.84f, low - 1},
              {f.x + r * 0.84f, low - 1},
              {f.x + r * 0.80f, f.y},
              {f.x, f.y + r * 0.16f},
              {f.x - r * 0.80f, f.y}},
             wall, 0.5f, 1.5f, 1.1f);
    Path p;
    for (int i = 0; i <= 26; ++i) {
        const float a = kPi * static_cast<float>(i) / 26;
        p.push_back({f.x + r * std::cos(a) * (1 + sway(d_, salt + i, 0.02f)),
                     low - h * std::pow(std::max(0.0f, std::sin(a)), 0.85f)});
    }
    p.push_back({f.x - r * 0.5f, low + r * 0.13f}), p.push_back({f.x, low + r * 0.18f}),
        p.push_back({f.x + r * 0.5f, low + r * 0.13f});
    d_.fill(p, [&](float x, float y) {
        const float u = (x - f.x) / r, v = (low - y) / h,
                    hair = paint::noise(seed, u / std::max(0.2f, 1.1f - v) * r / 0.8f, y / 4) - 0.5f;
        const float l = 0.50f - 0.34f * u + 0.24f * (v - 0.4f) + 0.45f * hair;
        const Tone own = l < 0.5f ? mix(c.dark, c.main, ease(0, 0.5f, l)) : mix(c.main, c.pale, ease(0.5f, 1, l));
        return Ink{d_.weathered(own, 0.34f + 0.5f * v, l, x, y), 1};
    });
    p.push_back(p[0]), p.push_back(p[1]);
    d_.line(p, 1.35f, line_, 1, 1);
    for (int i = -2; i <= 2; ++i) {
        const float u = (static_cast<float>(i) + sway(d_, salt + 40 + i, 0.3f)) * 0.34f;
        d_.line({{f.x + u * r * 0.4f, low - h * 0.84f},
                 {f.x + u * r * 0.85f, low - h * 0.45f},
                 {f.x + u * r * 1.1f, low - h * 0.1f}},
                0.65f, line_, 0.2f, 0.6f, 0.7f);
    }
}

void PenKit::wall(Spot a, Spot b, float h, const PenColors& c, float light, bool stakes) {
    const int salt = next();
    face({a, b, {b.x, b.y - h}, {a.x, a.y - h}}, c, light, 1.5f, 1.15f);
    const float n = std::hypot(b.x - a.x, b.y - a.y);
    const int many = std::max(2, static_cast<int>(n / (stakes ? 2.6f : 4.2f)));
    for (int i = 0; i < many; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(many),
                    t1 = t0 + (stakes ? 1.0f : 0.55f) / static_cast<float>(many);
        const Spot p{a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0 - h},
            q{a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1 - h};
        if (stakes) {
            const float tall = 2 + 1.2f * d_.chance(salt + i);
            face({{p.x, p.y + 0.6f}, {(p.x + q.x) / 2, p.y - tall}, {q.x, q.y + 0.6f}}, c, light + 0.1f, 1.5f, 0.8f,
                 0.5f);
            d_.line({{q.x, q.y}, {q.x, q.y + h * 0.9f}}, 0.7f, line_, 0.8f, 0.6f, 0.85f);
        } else {
            face({p, q, {q.x, q.y - 2}, {p.x, p.y - 2}}, c, light + 0.08f, 1.5f, 0.9f);
            d_.cap({{p.x, p.y - 2}, {q.x, q.y - 2}}, 1.3f);
            d_.cap({q, {2 * q.x - p.x, 2 * q.y - p.y}}, 1.1f);
            const float y = h * (0.2f + 0.6f * d_.chance(salt + i));
            d_.line({{p.x, p.y + y}, {q.x + 1, q.y + y}}, 0.6f, line_, 0.3f, 0.3f, 0.6f);
        }
    }
}

void PenKit::shade(Spot at, float wide, float tall, float strong) {
    Path p;
    for (int i = 0; i < 24; ++i) {
        const float a = 2 * kPi * static_cast<float>(i) / 24;
        p.push_back({at.x + wide / 2 * std::cos(a), at.y + tall / 2 * std::sin(a)});
    }
    if (d_.onlyLight()) return;
    const Tone t = toneOf(0x1c1a14);
    d_.fill(p, [&](float x, float y) {
        return Ink{t, strong * (1 - ease(0.35f, 1, std::hypot((x - at.x) / (wide / 2), (y - at.y) / (tall / 2))))};
    });
}

} // namespace dnd::stamps
