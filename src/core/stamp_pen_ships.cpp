// Ships as pen drawings (#556, #548): a small striped sail, a ghost ship, and wrecks stuck on rocks.

#include "core/stamp_pen_kit.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

Path bent(const Path& p) {
    static const Drawn steady(1, 1, 1, 1);
    return shaky(p, 6, steady, 1, 0);
}

// Cloth that the wind fills: lit at the upper left, with folds from its corners. `stripe` runs along it in turns.
void sail(Drawn& d, PenKit& k, const Path& around, const PenColors& c, const Tone* stripe, int stripes, float pen) {
    const int salt = k.next();
    const auto seed = static_cast<std::uint32_t>(salt);
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (const Spot& s : around)
        x0 = std::min(x0, s.x), x1 = std::max(x1, s.x), y0 = std::min(y0, s.y), y1 = std::max(y1, s.y);
    const Spot tl = around.front();
    d.fill(around, [&](float x, float y) {
        const float u = (x - x0) / (x1 - x0), v = (y - y0) / (y1 - y0);
        const float fold =
            paint::noise(seed, std::atan2(y - tl.y + 3, x - tl.x + 3) * 7, std::hypot(x - tl.x, y - tl.y) / 20) - 0.5f;
        const float l =
            0.68f - 0.30f * u - 0.14f * v + 0.42f * fold + 0.3f * (paint::fbm(seed + 1, x / 4, y / 4) - 0.5f);
        Tone t = l < 0.5f ? mix(c.dark, c.main, ease(0, 0.5f, l)) : mix(c.main, c.pale, ease(0.5f, 1, l));
        if (stripe) {
            const float bow = u + 0.10f * std::sin(v * kPi) - 0.12f * v;
            if (static_cast<int>(std::floor(bow * static_cast<float>(stripes) + 4)) % 2 == 0)
                t = mix(lit(*stripe, 0.62f), lit(*stripe, 1.15f), ease(0.1f, 0.9f, l));
        }
        return Ink{t, 1};
    });
    Path edge = around;
    edge.push_back(around[0]), edge.push_back(around[1]);
    d.line(edge, pen, k.line(), 1, 1);
}

} // namespace

Model::Picture stripedBoat(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(72, 70, scale, 8200 + static_cast<std::uint32_t>(variant));
    const Tone red = toneOf(color), line = toneOf(0x1e1410);
    PenKit k(d, line);
    const PenColors wood = inkOf(toneOf(0x6a3c2c), toneOf(0xb08060), line),
                    cloth{toneOf(0xf0ead8), toneOf(0xd4cab4), toneOf(0x8c8270), line};
    k.waves({36, 60}, 60, 5);
    k.pole({37, 56}, {34, 7}, 2, wood);
    k.rope({34, 9}, {10, 48}, 2);
    k.rope({34, 9}, {62, 45}, 2);
    if (variant == 0)
        sail(d, k, bent({{20, 11}, {32, 12}, {47, 15}, {52, 26}, {49, 41}, {36, 41}, {24, 37}, {26, 24}}), cloth, &red,
             6, 1.5f);
    else
        sail(d, k, bent({{33, 10}, {40, 19}, {50, 30}, {56, 43}, {45, 46}, {32, 45}, {34, 28}}), cloth, &red, 5, 1.5f);
    k.pole({18, 12}, {50, 15}, 1.6f, wood);
    // The far side of the hull, then the near one.
    k.face(bent({{9, 47}, {22, 52}, {38, 52}, {54, 48}, {64, 41}, {58, 52}, {40, 57}, {20, 56}}),
           {wood.main, wood.dark, lit(wood.dark, 0.6f), line}, 0.3f, 0, 1.2f);
    k.boards(bent({{6, 45}, {18, 53}, {36, 56}, {54, 52}, {67, 39}}),
             bent({{12, 56}, {20, 62}, {36, 65}, {52, 62}, {60, 53}}), 3, wood, 0.55f, 0, 0);
    for (int i = 0; i < 4; ++i) { // shields along its side
        const float x = 19 + 9 * static_cast<float>(i), y = 56.5f + (i == 0 || i == 3 ? -0.6f : 1.2f);
        Path ring;
        for (int a = 0; a <= 12; ++a)
            ring.push_back({x + 2.6f * std::cos(0.5236f * static_cast<float>(a)),
                            y + 2.6f * std::sin(0.5236f * static_cast<float>(a))});
        d.fill(ring, i % 2 ? cloth.main : red);
        d.line(ring, 0.9f, line, 1, 1);
    }
    k.stroke({{67, 39}, {70, 34}, {67, 31}}, 1.8f, 1, 0.4f);
    k.stroke({{6, 45}, {2, 39}, {5, 35}}, 1.8f, 1, 0.4f);
    return d.finish(parchment, color);
}

Model::Picture ghostShip(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(112, 96, scale, 8300 + static_cast<std::uint32_t>(variant));
    const Tone main = toneOf(color), line = lit(main, 0.2f);
    PenKit k(d, line);
    const PenColors cloth{mix(main, toneOf(0xffffff), 0.72f), mix(main, toneOf(0xe8f0e8), 0.45f), lit(main, 0.8f),
                          line},
        wood = inkOf(mix(main, toneOf(0x35603c), 0.85f), toneOf(0x86ac88), line);
    const auto torn = [&](Path p, int from) { // the lower edge in rags
        for (std::size_t i = static_cast<std::size_t>(from); i < p.size(); ++i)
            p[i].y += (i % 2 ? 3.4f : -1.5f) * d.chance(static_cast<int>(i) + from);
        return p;
    };
    const float lean = variant == 0 ? 7.0f : 3.0f;
    k.boards(bent({{24, 74}, {42, 78}, {66, 77}, {84, 70}, {97, 60}}),
             bent({{32, 84}, {46, 89}, {66, 88}, {82, 82}, {90, 73}}), 4, wood, 0.5f, 0, 0);
    k.face({{76, 72}, {98, 58}, {100, 50}, {80, 62}}, wood, 0.55f, -0.6f);
    k.pole({26, 76}, {6, 66}, 2, wood);
    k.pole({48, 78}, {48 + lean, 20}, 2.4f, wood);
    k.pole({72, 76}, {72 + lean, 10}, 2.4f, wood);
    sail(d, k, torn({{8, 66}, {24, 48}, {45, 24}, {43, 44}, {40, 66}, {32, 66}, {25, 64}, {17, 69}}, 4), cloth, nullptr,
         0, 1.3f);
    for (const float m : {48.0f, 72.0f}) {
        const float up = m < 60 ? 9.0f : 0.0f;
        sail(d, k,
             torn({{m - 4 + lean, 14 + up},
                   {m + 12 + lean, 16 + up},
                   {m + 17 + lean * 0.8f, 26 + up},
                   {m + 14 + lean * 0.6f, 37 + up},
                   {m + 8, 36 + up},
                   {m + 2, 38 + up},
                   {m - 5, 35 + up},
                   {m - 1, 24 + up}},
                  3),
             cloth, nullptr, 0, 1.3f);
        sail(d, k,
             torn({{m - 8 + lean * 0.6f, 39 + up},
                   {m + 15 + lean * 0.6f, 41 + up},
                   {m + 20, 52 + up},
                   {m + 16, 65 + up * 0.5f},
                   {m + 9, 62 + up * 0.5f},
                   {m + 2, 66 + up * 0.5f},
                   {m - 9, 61 + up * 0.5f},
                   {m - 4, 51 + up}},
                  3),
             cloth, nullptr, 0, 1.3f);
    }
    if (variant == 1) k.stroke(bent({{97, 60}, {104, 54}, {102, 47}}), 1.6f, 1, 0.3f);
    for (int i = 0; i < 4; ++i)
        k.window({42 + 11 * static_cast<float>(i), 84 - 1.6f * static_cast<float>(i)}, 2.4f, 2.6f);
    d.fade([](float, float y) { return 0.92f * (1 - 0.75f * ease(76, 92, y)); }); // fades into the water
    return d.finish(parchment, color);
}

Model::Picture wreckOnRocks(float scale, bool parchment, std::uint32_t color, int variant) {
    static constexpr float kSize[4][2] = {{118, 106}, {128, 78}, {126, 72}, {112, 74}};
    const int v = std::clamp(variant, 0, 3);
    Drawn d(kSize[v][0], kSize[v][1], scale, 8100 + static_cast<std::uint32_t>(v) * 17);
    const Tone main = toneOf(color), line = mix(lit(main, 0.2f), toneOf(0x140e0a), 0.6f);
    PenKit k(d, line);
    const PenColors wood{mix(main, toneOf(0xe8c8a0), 0.62f), mix(main, toneOf(0xa87c58), 0.4f), lit(main, 0.56f), line},
        inner{wood.main, lit(main, 0.6f), lit(main, 0.3f), line},
        trim = inkOf(toneOf(0x5c6084), toneOf(0x9094b4), line);
    const auto hole = [&](const Path& p) { d.fill(p, lit(main, 0.18f)); };
    if (v == 0) { // heeled over, its deck towards us
        k.waves({56, 88}, 104, 7);
        k.rock({26, 90}, 20, 18);
        // the deck
        k.face({{13, 52}, {34, 58}, {50, 70}, {72, 76}, {98, 78}, {84, 70}, {62, 64}, {48, 58}, {30, 46}}, inner, 0.5f,
               0.5f);
        for (int i = 0; i < 5; ++i) {
            const float t = static_cast<float>(i) * 0.19f;
            k.stroke({{32 + 52 * t, 52 + 22 * t}, {64 + 36 * t, 66 + 12 * t}}, 0.7f, 0.5f, 0.2f, 0.8f);
        }
        hole({{47, 64}, {58, 66}, {66, 72}, {80, 74}, {70, 77}, {56, 73}});
        k.boards(bent({{11, 50}, {30, 57}, {46, 70}, {70, 78}, {100, 78}}),
                 bent({{14, 66}, {28, 74}, {46, 86}, {68, 91}, {88, 86}}), 5, wood, 0.58f, 0, 0);
        hole({{48, 78}, {55, 76}, {59, 79}, {68, 78}, {72, 82}, {80, 81}, {76, 87}, {67, 88}, {62, 85}, {54, 86}});
        k.stroke({{57, 77}, {59, 88}}, 1.3f, 1, 0.6f), k.stroke({{66, 79}, {67, 88}}, 1.3f, 1, 0.6f);
        // the cabin at the back
        k.face({{10, 52}, {12, 38}, {30, 44}, {46, 62}, {42, 66}, {28, 58}}, wood, 0.48f, 0.5f);
        k.face({{12, 38}, {22, 33}, {39, 39}, {54, 58}, {46, 62}, {30, 44}}, wood, 0.74f, 0.6f);
        k.face({{9, 37}, {20, 30}, {42, 37}, {40, 41}, {22, 35}, {12, 41}}, wood, 0.6f, 0.2f);
        for (int i = 0; i < 3; ++i)
            k.window({16 + 5.5f * static_cast<float>(i), 50 + 1.8f * static_cast<float>(i)}, 2.6f, 4);
        k.stroke({{28, 42}, {40, 55}}, 0.8f), k.stroke({{34, 41}, {46, 56}}, 0.8f);
        k.pole({98, 79}, {114, 73}, 2.8f, wood);
        k.pole({60, 76}, {102, 53}, 3, wood);
        k.pole({50, 72}, {24, 5}, 3.8f, wood);
        k.rope({27, 12}, {102, 53}, 11), k.rope({34, 30}, {100, 54}, 9), k.rope({27, 12}, {14, 42}, -2),
            k.rope({31, 24}, {20, 40}, -1);
        k.rock({22, 94}, 17, 14), k.rock({67, 98}, 15, 13), k.rock({55, 95}, 10, 9);
    } else if (v == 1) { // in two, its masts crossed
        k.waves({30, 66}, 50, 4), k.waves({98, 64}, 52, 4);
        k.pole({14, 32}, {7, 6}, 3, wood);
        k.boards(bent({{9, 22}, {16, 34}, {28, 46}, {48, 57}}), bent({{15, 50}, {20, 58}, {28, 64}, {42, 66}}), 5, wood,
                 0.55f, 0, 0.28f);
        k.face({{8, 20}, {13, 21}, {24, 37}, {36, 46}, {33, 50}, {20, 40}}, wood, 0.72f, 0.8f);
        k.pole({28, 47}, {50, 24}, 2.8f, wood);
        k.pole({50, 62}, {70, 12}, 3.2f, wood);
        k.pole({78, 62}, {56, 6}, 3.2f, wood);
        k.boards(bent({{78, 50}, {90, 46}, {104, 40}, {116, 36}}), bent({{80, 64}, {92, 66}, {106, 65}, {116, 60}}), 5,
                 wood, 0.5f, 0.22f, 0);
        k.face({{79, 50}, {80, 36}, {106, 24}, {110, 36}}, wood, 0.56f, -0.45f);
        k.face({{77, 37}, {80, 32}, {107, 19}, {111, 23}}, wood, 0.78f, -0.45f);
        k.face({{78, 52}, {80, 48}, {117, 32}, {119, 37}}, wood, 0.72f, -0.42f);
        k.window({89, 42}, 3.6f, 4.6f), k.window({99, 37.5f}, 3.6f, 4.6f);
        k.stroke({{118, 52}, {122, 64}}, 1.6f, 1, 0.6f);
        k.rock({19, 67}, 17, 18), k.rock({60, 67}, 13, 14), k.rock({74, 66}, 18, 14);
    } else if (v == 2) { // down to its ribs in the middle
        k.waves({36, 62}, 64, 5), k.waves({96, 61}, 52, 4);
        k.pole({20, 38}, {2, 32}, 2.8f, wood);
        k.boards(bent({{44, 34}, {58, 42}, {72, 42}, {86, 32}}), bent({{46, 58}, {58, 60}, {72, 60}, {84, 58}}), 5,
                 inner, 0.25f, 0.1f, 0.1f);
        for (int i = 0; i < 6; ++i) { // ribs, and what's left of the boards on them
            const float x = 48 + 6.4f * static_cast<float>(i);
            k.pole({x + 1, 60}, {x + sway(d, i, 1.5f), 41 + 4 * d.chance(i + 9)}, 1.9f, wood);
        }
        k.face({{45, 48}, {82, 47}, {83, 49.5f}, {46, 50.6f}}, wood, 0.6f, 0),
            k.face({{50, 54}, {80, 54}, {80, 56.4f}, {50, 56.6f}}, wood, 0.55f, 0);
        k.boards(bent({{14, 38}, {28, 35}, {44, 33}, {60, 32}}), bent({{26, 54}, {34, 59}, {44, 61}, {54, 61}}), 6,
                 wood, 0.58f, 0, 0.34f);
        k.face({{14, 39}, {30, 33}, {62, 29}, {63, 33}, {32, 37.5f}, {18, 42}}, wood, 0.76f, -0.1f);
        k.boards(bent({{70, 35}, {84, 32}, {98, 32}, {112, 36}}), bent({{78, 59}, {88, 61}, {98, 60}, {106, 55}}), 6,
                 wood, 0.52f, 0.28f, 0);
        k.face({{82, 33}, {84, 24}, {98, 23}, {114, 29}, {113, 39}, {98, 35}}, wood, 0.62f, 0.25f);
        k.face({{80, 24}, {86, 20}, {100, 20}, {117, 27}, {115, 31}, {98, 25}}, wood, 0.78f, 0.25f);
        k.face({{92, 31}, {112, 37}, {117, 41}, {114, 44}, {93, 36}}, trim, 0.5f, 0.3f);
        k.window({88, 32}, 3, 4), k.window({95, 32.4f}, 3, 4);
        k.pole({42, 32}, {26, 8}, 3, wood), k.pole({84, 24}, {66, 10}, 2.8f, wood),
            k.pole({92, 22}, {95, 4}, 2.8f, wood);
        k.rock({34, 63}, 18, 17), k.rock({100, 63}, 16, 13);
    } else { // its stern in the air, its side torn open
        k.waves({34, 62}, 62, 5), k.waves({82, 62}, 52, 4);
        k.pole({24, 24}, {6, 4}, 3.4f, wood);
        k.rock({22, 62}, 26, 26);
        k.boards(bent({{18, 20}, {32, 29}, {48, 35}, {62, 38}}), bent({{32, 62}, {42, 65}, {54, 66}, {68, 66}}), 7,
                 wood, 0.56f, 0, 0.30f);
        k.face({{15, 15}, {34, 24}, {62, 31}, {62, 38}, {34, 31}, {19, 24}}, wood, 0.72f, 0.3f);
        for (int i = 0; i < 4; ++i)
            k.window({30 + 7.5f * static_cast<float>(i), 28.5f + 1.9f * static_cast<float>(i)}, 2.8f, 2.8f);
        hole({{44, 42}, {60, 42}, {55, 46}, {63, 50}, {52, 51}, {58, 56}, {46, 53}, {50, 48}});
        k.boards(bent({{62, 32}, {67, 42}, {74, 38}, {80, 46}}), bent({{66, 65}, {72, 66}, {80, 66}, {90, 64}}), 4,
                 wood, 0.42f, 0.1f, 0);
        k.face({{64, 22}, {67, 24}, {71, 46}, {66, 44}}, wood, 0.4f, 1.3f);
        k.pole({78, 50}, {98, 39}, 3, wood), k.pole({98, 39}, {107, 56}, 2.8f, wood);
        k.rock({40, 67}, 15, 14), k.rock({82, 66}, 19, 16);
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
