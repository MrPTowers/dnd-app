// Villages and the open crater for the maps of a whole realm (#555) as pen drawings (#548).

#include "core/stamp_landmarks.h"
#include "core/stamp_pen_kit.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

const Tone kLine = toneOf(0x1e1814);
PenColors tinted(std::uint32_t c, float pale = 0.5f) {
    return inkOf(toneOf(c), mix(toneOf(c), toneOf(0xfff4e0), pale), kLine);
}

struct Site {
    Drawn d;
    PenKit k;
    PenColors roof, wall, wood;
    Site(float w, float h, float scale, std::uint32_t seed, std::uint32_t color, const Dress& dress,
         std::uint32_t walls = 0xb0a084)
        : d(w, h, scale, seed, dress), k(d, kLine), roof(tinted(color, 0.42f)), wall(tinted(walls)),
          wood(tinted(0x6e5240, 0.45f)) {}
    void house(float x, float y, float wide, float long_, float high, float top, bool mirrored, const PenColors& c,
               int windows = 2) {
        k.house({x, y}, {wide, long_, high, top, mirrored, windows}, c, wall);
    }
    void log(Spot a, Spot b) { k.pole(a, b, 2.4f, wood); }
    void fence(const Path& p) { // posts with a rail
        for (std::size_t i = 1; i < p.size(); ++i) {
            const float n = std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
            const int posts = std::max(1, static_cast<int>(n / 4.5f));
            k.stroke({{p[i - 1].x, p[i - 1].y - 2.6f}, {p[i].x, p[i].y - 2.6f}}, 1.1f, 0.9f, 0.9f);
            for (int q = 0; q <= posts; ++q) {
                const float t = static_cast<float>(q) / static_cast<float>(posts),
                            x = p[i - 1].x + (p[i].x - p[i - 1].x) * t, y = p[i - 1].y + (p[i].y - p[i - 1].y) * t;
                k.pole({x, y}, {x, y - 4.4f}, 1.1f, wood);
            }
        }
    }
    void fir(float x, float foot, float h) {
        const PenColors green = tinted(0x4a5630, 0.3f);
        k.pole({x, foot}, {x, foot - h * 0.3f}, h * 0.06f, wood);
        for (int i = 0; i < 4; ++i) {
            const float w = h * (0.25f - 0.05f * static_cast<float>(i)),
                        y = foot - h * (0.13f + 0.20f * static_cast<float>(i)), top = y - h * 0.34f;
            k.face({{x - w, y},
                    {x - w * 0.6f, y - h * 0.05f},
                    {x - w * 0.3f, y + h * 0.025f},
                    {x, y - h * 0.03f},
                    {x + w * 0.35f, y + h * 0.025f},
                    {x + w * 0.62f, y - h * 0.05f},
                    {x + w, y},
                    {x, top}},
                   green, 0.46f, 1.5f, 1, 0.48f);
        }
    }
};

} // namespace

Model::Picture hamlet(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    if (variant == 0) { // around a chapel
        Site s(80, 80, scale, 11500, color, dress);
        const PenColors blue = tinted(0x66708c);
        s.k.shade({40, 66}, 74, 22);
        s.house(30, 42, 16, 21, 12, 13, false, blue, 2);
        s.k.tower({62, 52}, {10, 20, 17, false, false, 0}, blue, s.wall);
        s.house(20, 70, 15, 21, 13, 13, false, s.roof, 2), s.house(56, 73, 14, 17, 12, 12, false, s.roof, 2);
        return s.d.finish(parchment, color);
    }
    if (variant == 1) { // steep roofs and a thatched one
        Site s(92, 72, scale, 11600, color, dress);
        const PenColors straw = tinted(0x8c8230, 0.5f);
        s.k.shade({46, 56}, 86, 26);
        s.house(26, 46, 18, 21, 12, 15, false, s.roof, 2), s.house(60, 44, 14, 20, 10, 12, false, s.roof, 2);
        s.k.dome({52, 50}, 13, 5, straw, s.wall, 5);
        s.k.face({{68, 50}, {84, 46}, {88, 52}, {72, 57}}, s.wood, 0.5f, 0.2f, 1.2f, 0.8f),
            s.k.stroke({{71, 56}, {71, 62}}, 1.4f, 1, 1), s.k.stroke({{86, 52}, {86, 58}}, 1.4f, 1, 1); // a market roof
        s.house(22, 65, 15, 20, 7, 10, false, straw, 2);
        s.k.face({{52, 58}, {58, 56}, {61, 60}, {55, 63}}, s.wood, 0.6f, 0.2f, 1),
            s.k.face({{63, 64}, {67, 62}, {70, 66}, {65, 68}}, s.wood, 0.5f, 0.2f, 1);
        return s.d.finish(parchment, color);
    }
    Site s(92, 74, scale, 11700, color, dress); // huts in a ring around a fire
    const PenColors other = tinted(0xa8803c);
    s.k.shade({46, 46}, 86, 50, 0.3f);
    for (const auto& [x, y, c] :
         {std::tuple{46.0f, 24.0f, 0}, {24.0f, 30.0f, 1}, {70.0f, 30.0f, 1}, {13.0f, 46.0f, 0}, {80.0f, 47.0f, 0}})
        s.k.tower({x, y}, {13, 6, 12, false, false, 0}, c ? other : s.roof, s.wall);
    s.log({40, 46}, {52, 40}), s.log({41, 40}, {53, 46}), s.log({46, 47}, {47, 36});
    s.k.flame({{44, 42}, {46, 34}, {49, 42}}, tinted(0xd88838));
    for (const auto& [x, y, c] : {std::tuple{24.0f, 62.0f, 1}, {68.0f, 63.0f, 1}, {46.0f, 69.0f, 0}})
        s.k.tower({x, y}, {13, 6, 12, false, false, 0}, c ? other : s.roof, s.wall);
    return s.d.finish(parchment, color);
}

Model::Picture farmstead(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Site s(104, 76, scale, 11800 + static_cast<std::uint32_t>(variant) * 100, color, dress);
    const PenColors red = tinted(0x8e5040, 0.42f);
    s.k.shade({52, 52}, 96, 40, 0.3f);
    if (variant == 0) { // a long hall, a barn and a turret around a yard
        s.house(44, 37, 14, 29, 9, 12, false, s.roof, 3);
        s.k.face({{70, 14}, {75, 12.5f}, {75, 7}, {70, 8}}, s.wall, 0.5f, 1.5f); // the chimney
        s.house(18, 52, 14, 18, 10, 11, false, red, 2);
        s.k.tower({89, 52}, {12, 13, 17, false, false, 0}, red, s.wall);
        s.fence({{9, 52}, {16, 66}, {40, 72}}), s.fence({{54, 71}, {76, 66}, {94, 56}});
        s.log({34, 64}, {52, 61}), s.log({38, 67}, {58, 63}), s.log({66, 58}, {78, 55});
    } else { // a walled yard with two gates
        const PenColors stone = tinted(0x8c8676);
        s.house(38, 33, 13, 27, 9, 9, false, s.roof, 3), s.house(84, 40, 9, 14, 6, 7, false, s.roof, 1);
        s.k.wall({70, 30}, {96, 46}, 5, stone, 0.4f);
        s.house(20, 54, 17, 21, 12, 12, false, s.roof, 2);
        s.k.dome({24, 34}, 8, 6, stone, stone, 3);
        s.k.wall({14, 58}, {34, 68}, 6, stone, 0.6f), s.k.wall({46, 70}, {72, 66}, 6, stone, 0.5f),
            s.k.wall({84, 62}, {97, 50}, 6, stone, 0.4f);
        for (const Spot g : {Spot{40, 70}, Spot{78, 66}})
            s.k.dome(g, 13, 5, stone, stone, 8), s.k.gate({g.x, g.y}, 6, 8);
        for (int i = 0; i < 9; ++i)
            s.k.stroke({{40 + 4.2f * static_cast<float>(i), 48 + 6 * s.d.chance(i)},
                        {42 + 4.2f * static_cast<float>(i), 48.6f + 6 * s.d.chance(i)}},
                       1, 0.6f, 0.4f, 0.7f); // the yard's paving
    }
    return s.d.finish(parchment, color);
}

Model::Picture bogVillage(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Site s(104, 76, scale, 12000 + static_cast<std::uint32_t>(variant) * 100, color, dress, 0x8c7c62);
    s.k.shade({52, 50}, 100, 46, 0.5f);
    const auto raised = [&](float x, float y, float w, float l, bool m) { // on legs
        const float q = m ? -1.0f : 1.0f;
        for (const float a : {0.0f, 0.5f, 1.0f})
            s.k.pole({x + q * l * 0.88f * a, y - l * 0.34f * a + 7}, {x + q * l * 0.88f * a, y - l * 0.34f * a - 1},
                     1.4f, s.wood);
        s.k.pole({x - q * w * 0.8f, y - w * 0.44f + 7}, {x - q * w * 0.8f, y - w * 0.44f - 1}, 1.4f, s.wood);
        s.house(x, y, w, l, 7, 9, m, s.roof, 2);
    };
    const auto planks = [&](Spot a, Spot b) {
        s.k.pole({a.x, a.y + 5}, {a.x, a.y}, 1.2f, s.wood), s.k.pole({b.x, b.y + 5}, {b.x, b.y}, 1.2f, s.wood);
        s.k.face({{a.x, a.y - 1.4f}, {b.x, b.y - 1.4f}, {b.x, b.y + 1.4f}, {a.x, a.y + 1.4f}}, s.wood, 0.6f, 0.2f, 1,
                 0.7f);
    };
    if (variant == 0) {
        raised(44, 30, 12, 17, false), raised(80, 38, 11, 14, false);
        planks({54, 34}, {74, 42}), planks({30, 46}, {42, 36});
        raised(22, 54, 13, 16, false), planks({36, 56}, {56, 60}), raised(62, 62, 13, 18, false);
        s.k.waves({24, 62}, 32, 3), s.k.waves({68, 70}, 38, 4), s.k.waves({84, 46}, 24, 2);
    } else {
        raised(26, 32, 11, 15, false), raised(62, 30, 12, 17, true), raised(84, 44, 11, 13, false);
        planks({34, 36}, {52, 34}), planks({62, 36}, {78, 46});
        raised(20, 58, 12, 15, false), planks({32, 58}, {46, 62}), raised(54, 64, 12, 17, false);
        s.k.waves({26, 66}, 32, 3), s.k.waves({60, 71}, 34, 3), s.k.waves({88, 52}, 24, 3);
    }
    return s.d.finish(parchment, color);
}

Model::Picture hutVillage(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Site s(variant == 2 ? 112.0f : 84.0f, variant == 2 ? 72.0f : 58.0f, scale,
           12200 + static_cast<std::uint32_t>(variant) * 100, color, dress, 0x94846a);
    const auto hut = [&](float x, float y, float w) {
        s.k.shade({x + w * 0.1f, y}, w * 1.3f, w * 0.4f);
        s.k.dome({x, y}, w, w * 0.50f, s.roof, s.wall, w * 0.12f);
        const float q = w * 0.11f; // a round window
        Path ring;
        for (int i = 0; i <= 12; ++i)
            ring.push_back({x - w * 0.18f + q * std::cos(0.5236f * static_cast<float>(i)),
                            y - w * 0.30f + q * 1.3f * std::sin(0.5236f * static_cast<float>(i))});
        s.k.pane(ring, toneOf(0x6a7480));
        s.d.line(ring, 1.3f, kLine, 1, 1);
        s.k.window({x + w * 0.16f, y + w * 0.05f}, w * 0.13f, w * 0.20f);
    };
    if (variant == 0) {
        hut(54, 28, 30), hut(28, 46, 36);
        s.log({52, 48}, {66, 44}), s.log({56, 51}, {70, 47});
    } else if (variant == 1) {
        hut(58, 22, 24), hut(27, 41, 42), hut(64, 45, 29);
        s.log({26, 52}, {38, 54}), s.log({42, 55}, {54, 53});
    } else {
        hut(48, 24, 26), hut(80, 28, 28), hut(22, 40, 30), hut(60, 46, 34), hut(94, 50, 27), hut(34, 62, 30);
        s.log({56, 62}, {70, 59}), s.log({60, 65}, {76, 62});
    }
    return s.d.finish(parchment, color);
}

Model::Picture loggingTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Site s(122, 92, scale, 12500 + static_cast<std::uint32_t>(variant) * 100, color, dress, 0x866a4c);
    const auto pile = [&](float x, float y, int rows) { // trunks, their cut ends to us
        for (int r = 0; r < rows; ++r)
            for (int i = 0; i < rows + 1 - r; ++i) {
                const float cx = x + 4.6f * static_cast<float>(i) + 2.3f * static_cast<float>(r),
                            cy = y - 3.9f * static_cast<float>(r);
                s.k.pole({cx, cy}, {cx + 11, cy - 5}, 4, s.wood);
                Path ring;
                for (int a = 0; a <= 10; ++a)
                    ring.push_back({cx + 2.2f * std::cos(0.6283f * static_cast<float>(a)),
                                    cy + 2.2f * std::sin(0.6283f * static_cast<float>(a))});
                s.d.fill(ring, toneOf(0xc8a070));
                s.d.line(ring, 1, kLine, 1, 1);
            }
    };
    const auto stump = [&](float x, float y) {
        s.k.face({{x - 2, y}, {x - 1.7f, y - 3}, {x + 1.7f, y - 3}, {x + 2, y}}, s.wood, 0.6f, 1.5f, 1),
            s.k.face({{x - 1.7f, y - 3}, {x, y - 4}, {x + 1.7f, y - 3}, {x, y - 2.2f}}, tinted(0xb89468), 0.8f, 0, 0.8f,
                     0.9f);
    };
    s.k.shade({60, 68}, 112, 40, 0.35f);
    for (const auto& [x, y, h] : {std::tuple{14.0f, 46.0f, 34.0f},
                                  {28.0f, 36.0f, 30.0f},
                                  {102.0f, 40.0f, 34.0f},
                                  {112.0f, 54.0f, 32.0f},
                                  {90.0f, 32.0f, 28.0f}})
        s.fir(x, y, h);
    if (variant == 0) { // around its sawmill
        s.house(50, 50, 18, 31, 12, 13, false, s.roof, 3);

        s.house(26, 62, 13, 17, 8, 9, false, s.roof, 2), s.house(92, 62, 12, 15, 8, 9, false, s.roof, 2);
        pile(60, 66, 3), stump(50, 68), stump(86, 74), stump(44, 60);
        s.house(36, 82, 13, 17, 8, 9, false, s.roof, 2), s.house(78, 86, 13, 18, 8, 9, false, s.roof, 2);
        s.fir(12, 78, 30), s.fir(112, 84, 30), stump(62, 84), stump(22, 84);
    } else { // around a yard full of timber
        s.house(40, 42, 13, 18, 8, 9, false, s.roof, 2), s.house(72, 42, 14, 20, 9, 10, false, s.roof, 2);
        pile(38, 62, 3), pile(64, 58, 2), stump(60, 68), stump(88, 62);
        s.house(20, 66, 12, 15, 8, 9, false, s.roof, 2), s.house(94, 76, 12, 15, 8, 9, false, s.roof, 2),
            pile(60, 80, 2), s.house(34, 86, 13, 17, 8, 9, false, s.roof, 2);
        s.fir(10, 84, 30), s.fir(112, 88, 28), stump(82, 88);
    }
    return s.d.finish(parchment, color);
}

Model::Picture openCrater(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Drawn d(160, 98, scale, 12700 + static_cast<std::uint32_t>(variant) * 100, dress);
    const Tone main = toneOf(color), line = mix(lit(main, 0.25f), toneOf(0x1c120c), 0.5f);
    const PenColors c = inkOf(main, mix(main, toneOf(0xecd0a8), 0.5f), line);
    const float cx = 80, cy = 47, rx = variant ? 54.0f : 50.0f, ry = variant ? 27.0f : 25.0f;
    constexpr int kEdge = 64;
    std::vector<float> rag;
    rag.reserve(kEdge + 1);
    for (int i = 0; i < kEdge; ++i)
        rag.push_back(1 + 0.11f * (d.chance(i) - 0.5f) + 0.05f * std::sin(static_cast<float>(i) * 0.9f));
    rag.push_back(rag.front());
    const auto rim = [&](float a) {
        const float t = a / (2 * kPi), p = (t - std::floor(t)) * kEdge;
        const auto i = std::min(static_cast<std::size_t>(p), static_cast<std::size_t>(kEdge - 1));
        return rag[i] + (rag[i + 1] - rag[i]) * (p - static_cast<float>(i));
    };
    const auto at = [&](float a, float r) { return Spot{cx + rx * r * std::cos(a), cy + ry * r * std::sin(a)}; };
    // Earth thrown out all around: long splinters, light on one side and dark on the other.
    for (int i = 0; i < 58; ++i) {
        const int k = 200 + i * 6;
        const float a = 2 * kPi * (static_cast<float>(i) + d.chance(k)) / 58,
                    far = 1.18f + 0.44f * d.chance(k + 1) * d.chance(k + 2) + (std::sin(a) > 0 ? 0.12f : 0.0f),
                    w = 0.03f + 0.03f * d.chance(k + 3);
        const Spot tip = at(a + sway(d, k + 4, 0.05f), far);
        const auto side = [&](Tone t, float light) {
            return [&d, t, light](float x, float y) { return Ink{d.weathered(t, 0.46f, light, x, y), 1}; };
        };
        d.fill({at(a - w, 0.98f), tip, at(a, 0.98f)}, side(c.pale, 0.9f));
        d.fill({at(a, 0.98f), tip, at(a + w, 0.98f)}, side(c.dark, 0.2f));
        d.line({at(a + w, 1.0f), at(a + w * 0.5f, (1 + far) / 2), tip}, 1.0f, line, 1, 0.1f, 0.9f);
    }
    for (int i = 0; i < 22; ++i) { // and small stones
        const int k = 700 + i * 4;
        const Spot p = at(2 * kPi * d.chance(k), 1.25f + 0.3f * d.chance(k + 1));
        const float q = 0.7f + 1.1f * d.chance(k + 2);
        d.fill({{p.x - q, p.y}, {p.x - q * 0.3f, p.y - q}, {p.x + q, p.y - q * 0.2f}, {p.x + q * 0.4f, p.y + q * 0.7f}},
               mix(c.main, line, 0.4f));
    }
    const auto ring = [&](float r) {
        Path p;
        for (int i = 0; i <= 128; ++i) {
            const float a = 2 * kPi * static_cast<float>(i) / 128;
            p.push_back(at(a, r * rim(a)));
        }
        return p;
    };
    d.fill(ring(1.08f), [&](float x, float y) {
        const float l =
            0.66f - 0.1f * (x - cx) / rx - 0.2f * (y - cy) / ry + 0.5f * (paint::fbm(3, x / 4, y / 3) - 0.5f);
        const Tone own = l < 0.5f ? mix(c.dark, c.main, ease(0, 0.5f, l)) : mix(c.main, c.pale, ease(0.5f, 1, l));
        return Ink{d.weathered(own, 0.8f, l, x, y), 1};
    });
    d.line(ring(1.08f), 1.1f, line, 1, 1, 0.9f);
    d.fill(ring(1), [&](float x, float y) { // its walls, then a flat floor
        const float u = (x - cx) / rx, v = (y - cy) / ry, r = std::hypot(u, v - 0.06f), a = std::atan2(v, u);
        const float rib = paint::noise(5, (a + 4) * 11, r * 3) - 0.5f, cloud = paint::fbm(6, x / 7, y / 4) - 0.5f;
        const bool floor = r < 0.72f + 0.06f * rib;
        const float l = floor ? 0.56f + 0.4f * cloud + 0.10f * u
                              : 0.36f + 0.34f * (u * 0.55f + v * 0.75f) + 0.55f * rib + 0.2f * cloud;
        const Tone own = l < 0.5f ? mix(c.dark, c.main, ease(0, 0.5f, l)) : mix(c.main, c.pale, ease(0.5f, 1, l));
        return Ink{d.weathered(own, floor ? 0.8f : 0.40f, l, x, y), 1};
    });
    for (int i = 0; i < 46; ++i) { // gullies down the walls
        const int k = 900 + i * 4;
        const float a = 2 * kPi * (static_cast<float>(i) + 0.8f * d.chance(k)) / 46,
                    r1 = 0.74f + 0.12f * d.chance(k + 1);
        d.line({at(a, 0.99f * rim(a)), at(a + sway(d, k + 2, 0.03f), (1 + r1) / 2), at(a + sway(d, k + 3, 0.05f), r1)},
               1.0f, line, 1, 0.1f, 0.85f);
    }
    for (int i = 0; i < 7; ++i) { // cracks in the floor
        const int k = 1200 + i * 5;
        const float a = 2 * kPi * d.chance(k), r = 0.2f + 0.4f * d.chance(k + 1);
        d.line({at(a, r), at(a + 0.15f, r + 0.07f), at(a + 0.1f + 0.2f * d.chance(k + 2), r + 0.17f)}, 0.8f, line, 0.3f,
               0.1f, 0.6f);
    }
    d.line(ring(1), 1.9f, line, 1, 1);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
