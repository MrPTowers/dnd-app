// Nature's high ground among the stamps (#261): mountains, great peaks, volcanoes, hills and craters.

#include "core/stamp_nature.h"
#include "core/stamp_parts.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr Paint kSnow{Stuff::Plain, 0xe9edf0};

float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Rock made of ridges that run down from peaks, the ground between them falling away on both sides.
class Massif {
public:
    Massif(Model& m, float steep) : m_(m), steep_(steep) {}

    // A peak with ridges all around it, the first one at `first`.
    void peak(V at, int ridges, float first, float reach, int bends, bool forks) {
        for (int i = 0; i < ridges; ++i)
            ridge(at,
                  first + static_cast<float>(i) * 2 * kPi / static_cast<float>(ridges) +
                      (forks ? (m_.chance(i + 200) - 0.5f) * 0.4f : 0.0f),
                  reach, bends, forks || i % 2 == 0);
    }

    void draw(float span, Paint stone, float snow) {
        const auto height = [this](float x, float y) { return heightAt(x, y); };
        ground(m_, span, height, [=](V a) {
            const float line = snow + (paint::fbm(73, a.x / 5, a.y / 5) - 0.5f) * 26;
            return a.z > line ? kSnow : stone;
        });
        for (Line& l : spines_) { // the ridges themselves, inked where they show
            for (V& v : l) v.z = std::max(0.0f, height(v.x, v.y)) + 0.4f;
            m_.ink(bend(l, 4), 0.75f, 0.85f);
        }
    }

private:
    struct Ridge {
        V a, b;
    };

    void ridge(V from, float angle, float reach, int bends, bool forks) {
        Line l{from};
        V at = from;
        const float step = reach / static_cast<float>(bends);
        for (int i = 0; i < bends; ++i) {
            const float t = static_cast<float>(i + 1) / static_cast<float>(bends);
            const float a = angle + (m_.chance(++n_) - 0.5f) * 1.1f;
            const V to{at.x + std::cos(a) * step, at.y + std::sin(a) * step,
                       from.z * std::pow(1 - t, 1.12f) * (0.93f + 0.14f * m_.chance(++n_))};
            all_.push_back({at, to});
            l.push_back(to);
            if (forks && i > 0 && i + 1 < bends) {
                const float side = i % 2 ? 1.0f : -1.0f;
                V f = to;
                Line k{f};
                for (int j = 0; j < 2; ++j) {
                    const float b = a + side * (0.95f + 0.3f * m_.chance(++n_));
                    const V g{f.x + std::cos(b) * reach * 0.22f, f.y + std::sin(b) * reach * 0.22f,
                              to.z * (j ? 0.0f : 0.45f)};
                    all_.push_back({f, g});
                    k.push_back(g);
                    f = g;
                }
                spines_.push_back(k);
            }
            at = to;
        }
        spines_.push_back(l);
    }

    float heightAt(float x, float y) const {
        const float wx = x + (paint::fbm(71, x / 9, y / 9) - 0.5f) * 5,
                    wy = y + (paint::fbm(72, x / 9, y / 9) - 0.5f) * 5;
        float h = -1;
        for (const Ridge& r : all_) {
            const float dx = r.b.x - r.a.x, dy = r.b.y - r.a.y;
            const float t =
                std::clamp(((wx - r.a.x) * dx + (wy - r.a.y) * dy) / std::max(0.01f, dx * dx + dy * dy), 0.0f, 1.0f);
            const float d = std::hypot(wx - r.a.x - dx * t, wy - r.a.y - dy * t), z = r.a.z + (r.b.z - r.a.z) * t;
            h = std::max(h, z - d * (steep_ + z * 0.014f));
        }
        return h;
    }

    Model& m_;
    float steep_;
    int n_ = 0;
    std::vector<Ridge> all_;
    std::vector<Line> spines_;
};

// Tufts of grass: a few short strokes of the pen.
void tufts(Model& m, int count, float span, const std::function<float(float, float)>& height, int salt) {
    for (int i = 0; i < count; ++i) {
        const float x = (m.chance(salt + i) * 2 - 1) * span, y = (m.chance(salt + i + 70) * 2 - 1) * span,
                    z = height(x, y);
        if (z < 1.5f) continue;
        for (const float s : {-1.0f, 0.0f, 1.0f})
            m.ink(
                {{x + s * 0.7f, y - s * 0.7f, z + 0.2f}, {x + s * 1.3f, y - s * 1.3f, z + 2.4f - std::fabs(s) * 0.6f}},
                0.42f, 0.6f);
    }
}

} // namespace

void mountain(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    Massif rock(m, 1.9f);
    if (variant == 0) { // a great one with two lower ones at its side
        rock.peak({-4, -6, 66}, 7, 0.35f, 46, 6, true);
        rock.peak({20, -22, 40}, 5, 0.2f, 27, 4, false);
        rock.peak({-26, 14, 33}, 5, 0.7f, 25, 4, false);
        rock.draw(54, stone, 47);
    } else if (variant == 1) { // twins
        rock.peak({15, -17, 58}, 6, 0.1f, 38, 5, true);
        rock.peak({-17, 12, 50}, 6, 0.6f, 36, 5, true);
        rock.peak({14, 14, 24}, 5, 0.4f, 20, 3, false);
        rock.draw(54, stone, 42);
    } else { // one alone, leaning
        rock.peak({5, -10, 62}, 6, 0.9f, 38, 6, true);
        rock.peak({-6, 14, 30}, 5, 0.2f, 24, 4, false);
        rock.draw(50, stone, 45);
    }
}

void greatPeak(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    Massif rock(m, 2.7f);
    if (variant == 0) { // a horn over everything around it
        rock.peak({0, -6, 112}, 6, 0.5f, 44, 7, true);
        rock.peak({17, -24, 62}, 5, 0.3f, 27, 5, false);
        rock.peak({-22, 6, 54}, 5, 0.9f, 27, 5, false);
        rock.peak({18, 12, 38}, 5, 0.2f, 24, 4, false);
        rock.draw(54, stone, 62);
    } else { // a crown of needles
        rock.peak({-3, -5, 96}, 6, 0.2f, 40, 6, true);
        rock.peak({12, -17, 80}, 5, 0.8f, 32, 5, false);
        rock.peak({-18, 8, 72}, 5, 0.4f, 30, 5, false);
        rock.peak({27, -30, 46}, 5, 0.1f, 22, 4, false);
        rock.peak({-30, 25, 40}, 5, 0.6f, 21, 4, false);
        rock.peak({10, 14, 44}, 5, 0.9f, 24, 4, false);
        rock.draw(56, stone, 58);
    }
}

void volcano(Model& m, std::uint32_t color, int variant) {
    const Paint lava = mainOf(Stuff::Plain, color), hot{Stuff::Plain, 0xffcf5c}, stone{Stuff::Rock, 0x6b625c},
                ash{Stuff::Rock, 0x4a423f};
    const bool awake = variant == 0;
    const float tall = awake ? 60.0f : 46.0f, mouth = awake ? 10.0f : 17.0f;
    const auto height = [=](float x, float y) {
        const float a = std::atan2(y, x), d = std::hypot(x, y) + (paint::fbm(501, x / 8, y / 8) - 0.5f) * 5;
        const float gully = paint::fbm(502, std::cos(a) * 3.4f + 9, std::sin(a) * 3.4f + 9) - 0.5f;
        const float out = std::max(0.0f, (d - mouth - 3) / (47 - mouth));
        const float side = tall * std::pow(std::max(0.0f, 1 - out), 1.75f) +
                           gully * 30 * std::sin(kPi * std::min(1.0f, out * 1.1f)) - 2.5f * ease(0.85f, 1.1f, out);
        // The rim is broken, lowest towards the viewer.
        const float rim =
            side - 5 * ease(0.2f, 1, std::cos(a - kPi / 4)) + (paint::noise(503, a * 3 + 20, 1) - 0.5f) * 5;
        const float in = std::max(tall - (awake ? 9.0f : 14.0f), rim - (mouth - d) * 3.2f);
        return d < mouth
                   ? std::min(rim, in)
                   : (d < mouth + 4 ? rim
                                    : side - 5 * ease(0.2f, 1, std::cos(a - kPi / 4)) * (1 - ease(4, 18, d - mouth)));
    };
    // Streams of lava: down the side, wandering, thinning out.
    std::vector<Line> streams;
    const std::vector<float> ways = awake ? std::vector<float>{0.15f, 0.85f, 1.5f} : std::vector<float>{0.75f};
    for (std::size_t i = 0; i < ways.size(); ++i) {
        const float far = awake ? 25 + 11 * m.chance(static_cast<int>(i) + 5) : 24.0f;
        Line l;
        for (int k = 0; k <= 9; ++k) {
            const float d = mouth - 3 + far * static_cast<float>(k) / 9,
                        a = ways[i] + (m.chance(static_cast<int>(i) * 20 + k + 30) - 0.5f) * 0.32f;
            l.push_back({d * std::cos(a), d * std::sin(a), 0});
        }
        streams.push_back(bend(l, 4));
    }
    ground(m, 56, height, [&](V a) {
        const float d = std::hypot(a.x, a.y);
        if (d < mouth && a.z < tall - (awake ? 8.0f : 13.0f))
            return paint::fbm(505, a.x / 4, a.y / 4) > 0.56f ? hot : lava;
        for (const Line& l : streams)
            for (std::size_t i = 0; i < l.size(); ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(l.size());
                const float off = std::hypot(a.x - l[i].x, a.y - l[i].y);
                if (off < 1.0f - 1.3f * t) return hot;
                if (off < 2.9f - 1.6f * t) return lava;
            }
        return a.z > tall * (0.62f + 0.3f * (paint::fbm(504, a.x / 6, a.y / 6) - 0.5f)) ? ash : stone;
    });
    for (int i = 0; i < 11; ++i) { // gullies
        const float a = -0.7f + 0.29f * static_cast<float>(i) + 0.12f * m.chance(i + 90),
                    from = mouth + 3 + 9 * m.chance(i), to = from + 12 + 12 * m.chance(i + 40);
        Line l;
        for (int k = 0; k <= 5; ++k) {
            const float d = from + (to - from) * static_cast<float>(k) / 5,
                        b = a + 0.05f * std::sin(static_cast<float>(k + i));
            const float x = d * std::cos(b), y = d * std::sin(b);
            l.push_back({x, y, height(x, y) + 0.4f});
        }
        m.ink(bend(l, 3), 0.65f, 0.8f);
    }
    if (!awake) return;
    // Smoke, heaped up and drifting to the right.
    const Paint smoke{Stuff::Plain, 0xa29b95};
    struct Puff {
        float side, up, r;
        bool next; // begins a new heap, inked around
    };
    for (const Puff& p : {Puff{0, 4, 6, true}, Puff{-3, 10, 7, false}, Puff{4, 12, 7, false}, Puff{-2, 20, 9, true},
                          Puff{8, 22, 9, false}, Puff{2, 27, 8, false}, Puff{-9, 27, 6, false}, Puff{6, 36, 11, true},
                          Puff{18, 35, 9, false}, Puff{13, 44, 9, false}, Puff{27, 40, 7, false},
                          Puff{34, 43, 4.5f, false}, Puff{-3, 39, 7, false}}) {
        if (p.next) m.part();
        m.ball({p.side * 0.7f - 4, -p.side * 0.7f - 4, tall + p.up}, {p.r, p.r, p.r * 0.9f}, smoke, 0.06f);
    }
}

void hill(Model& m, std::uint32_t color, int variant) {
    struct Mound {
        float x, y, wide, tall;
    };
    const std::vector<Mound> all = variant == 0 ? std::vector<Mound>{{0, 0, 40, 25}}
                                   : variant == 1
                                       ? std::vector<Mound>{{12, -14, 30, 25}, {-16, 12, 27, 18}, {16, 16, 18, 9}}
                                       : std::vector<Mound>{{-2, -4, 36, 22}, {20, -26, 22, 13}};
    const auto height = [=](float x, float y) {
        float h = -1.5f;
        const float wx = x + (paint::fbm(521, x / 14, y / 14) - 0.5f) * 9,
                    wy = y + (paint::fbm(522, x / 14, y / 14) - 0.5f) * 9;
        for (const Mound& q : all) {
            const float d = std::hypot(wx - q.x, wy - q.y) / q.wide;
            h = std::max(h, q.tall * (std::cos(std::min(1.0f, d) * kPi) * 0.5f + 0.5f) - 1.5f);
        }
        return h;
    };
    const Paint grass = mainOf(Stuff::Plain, color);
    ground(m, 48, height, [=](V) { return grass; });
    tufts(m, 26, 36, height, 10 + variant * 200);
    if (variant == 2) {
        const auto on = [&](float x, float y) { m.at({x, y, height(x, y) - 0.6f}); };
        on(-4, -8), tree(m, 0, 0, 17);
        on(8, -3), tree(m, 0, 0, 13);
        on(-14, 6), bush(m, 0, 0, 3.4f);
        m.at({0, 0, 0});
    }
    for (int i = 0; i < 4; ++i) {
        const float a = 0.1f + 0.5f * static_cast<float>(i), d = 25 + 6 * m.chance(i + 60);
        const float x = d * std::cos(a), y = d * std::sin(a);
        if (height(x, y) > 0) boulder(m, {x, y, height(x, y)}, 1.5f + 1.3f * m.chance(i + 80), i);
    }
}

void crater(Model& m, std::uint32_t color, int variant) {
    const Paint earth = mainOf(Stuff::Rock, color), water{Stuff::Plain, 0x3f86a0}, scorched{Stuff::Rock, 0x4d423b};
    const auto height = [=](float x, float y) {
        const float a = std::atan2(y, x), d = std::hypot(x, y) + (paint::fbm(541, x / 9, y / 9) - 0.5f) * 7;
        const float ragged = paint::fbm(542, std::cos(a) * 4 + 9, std::sin(a) * 4 + 9) - 0.5f;
        const float rim = 20 + ragged * 13;
        if (d > 27) return rim * std::pow(std::max(0.0f, 1 - std::max(0.0f, d - 29) / 20), 1.7f) - 0.8f;
        const float down = ease(27, 11, d), floor = 6 + (paint::fbm(543, x / 4, y / 4) - 0.5f) * 1.6f;
        return variant ? std::max(8.0f, rim + (floor - rim) * down) : rim + (floor - rim) * down;
    };
    ground(m, 52, height, [=](V a) {
        const float d = std::hypot(a.x, a.y);
        if (variant && d < 27 && a.z < 8.05f) return water;
        if (!variant && d < 17 + 9 * (paint::fbm(544, a.x / 5, a.y / 5) - 0.5f)) return scorched;
        return earth;
    });
    for (int i = 0; i < 22; ++i) { // cracks and streaks away from the middle, outside and in
        const float a = 2 * kPi * (static_cast<float>(i) + 0.6f * m.chance(i)) / 22;
        const bool in = i % 2;
        const float from = in ? 25.0f : 29.0f, to = in ? 15 + 4 * m.chance(i + 30) : 37 + 7 * m.chance(i + 30);
        Line l;
        for (int k = 0; k <= 4; ++k) {
            const float d = from + (to - from) * static_cast<float>(k) / 4,
                        b = a + 0.04f * std::sin(static_cast<float>(k * 2 + i));
            const float x = d * std::cos(b), y = d * std::sin(b);
            l.push_back({x, y, height(x, y) + 0.4f});
        }
        m.ink(bend(l, 3), 0.55f, 0.8f);
    }
    for (int i = 0; variant && i < 5; ++i) { // ripples on the lake
        const float from = 6.28f * m.chance(i + 200), d = 6 + 2.2f * static_cast<float>(i);
        Line l;
        for (int k = 0; k <= 8; ++k) {
            const float a = from + (0.5f + 0.5f * m.chance(i + 210)) * static_cast<float>(k) / 8;
            l.push_back({d * std::cos(a), d * std::sin(a), 8.5f});
        }
        m.ink(l, 0.6f, 0.5f, 0xd6ecee);
    }
    if (variant == 0) { // what fell from the sky
        boulder(m, {-1, -1, 6}, 5.5f, 3, {Stuff::Rock, 0x5b5468});
        boulder(m, {8, 3, 6}, 2, 5, {Stuff::Rock, 0x5b5468});
    }
    for (int i = 0; i < 9; ++i) {
        const float a = 6.28f * m.chance(i + 100), d = 48 + 5 * m.chance(i + 120);
        boulder(m, {d * std::cos(a), d * std::sin(a), 0}, 1.2f + 1.8f * m.chance(i + 140), i + 10, earth);
    }
}

} // namespace dnd::stamps
