// Towns and castles for the maps of a whole realm (#555) as pen drawings (#548): few buildings, each big enough to
// read.

#include "core/stamp_landmarks.h"
#include "core/stamp_pen_kit.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

const Tone kLine = toneOf(0x1e1814);
PenColors tinted(std::uint32_t c, float pale = 0.5f) {
    return inkOf(toneOf(c), mix(toneOf(c), toneOf(0xfff4e0), pale), kLine);
}

struct Town { // the roofs in the stamp's color, and what goes with them
    Drawn d;
    PenKit k;
    PenColors roof, wall, stone, blue, gold;
    Town(float w, float h, float scale, std::uint32_t seed, std::uint32_t color, const Dress& dress,
         std::uint32_t walls = 0xb4a488)
        : d(w, h, scale, seed, dress), k(d, kLine), roof(tinted(color, 0.42f)), wall(tinted(walls)),
          stone(tinted(0x86867c)), blue(tinted(0x50688c)), gold(tinted(0xa8843c)) {}
    void house(float x, float y, float wide, float long_, float high, float top, bool mirrored, const PenColors& c,
               int windows = 2) {
        k.house({x, y}, {wide, long_, high, top, mirrored, windows}, c, wall);
    }
    void tower(float x, float y, float wide, float high, float top, const PenColors& c, const PenColors& w,
               bool flag = false, bool square = false) {
        k.tower({x, y}, {wide, high, top, flag, square, 0}, c, w);
    }
};

// Roofs one over the other, each with its corners turned up.
void pagoda(PenKit& k, float x, float foot, float wide, int floors, const PenColors& roof, const PenColors& wall) {
    float w = wide, y = foot;
    for (int i = 0; i < floors; ++i) {
        const float h = w * 0.24f, r = w * 0.30f;
        k.face({{x - w * 0.34f, y}, {x + w * 0.34f, y}, {x + w * 0.34f, y - h}, {x - w * 0.34f, y - h}}, wall, 0.45f,
               1.5f, 1.1f);
        for (int n = -1; n <= 1; ++n)
            k.window({x + static_cast<float>(n) * w * 0.2f, y - h * 0.1f}, w * 0.07f, h * 0.62f);
        y -= h;
        const float top = i + 1 == floors ? 0.04f : 0.24f, high = i + 1 == floors ? r * 1.5f : r;
        k.face({{x - w * 0.58f, y - h * 0.34f},
                {x - w * 0.46f, y + h * 0.16f},
                {x, y + h * 0.34f},
                {x + w * 0.46f, y + h * 0.16f},
                {x + w * 0.58f, y - h * 0.34f},
                {x + w * 0.38f, y - high * 0.42f},
                {x + w * top, y - high},
                {x - w * top, y - high},
                {x - w * 0.38f, y - high * 0.42f}},
               roof, 0.56f, 1.5f, 1.3f, 0.58f);
        for (const float u : {-0.24f, 0.02f, 0.26f})
            k.stroke({{x + u * w * 0.5f, y - high * 0.86f}, {x + u * w * 0.95f, y - h * 0.1f}}, 0.7f, 0.3f, 0.8f, 0.8f);
        y -= high * 0.92f;
        w *= 0.72f;
    }
    k.stroke({{x, y + 1}, {x, y - wide * 0.14f}}, 1.6f, 1, 0.4f);
}

} // namespace

Model::Picture walledTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    if (variant == 0) { // behind dark walls, around a keep
        Town t(122, 104, scale, 10100, color, dress);
        const PenColors dark = tinted(0x56645c, 0.35f);
        const Spot l{12, 70}, b{62, 49}, r{112, 68}, f{64, 92};
        t.k.shade({64, 84}, 116, 32);
        t.k.face({l, b, r, f}, tinted(0x6e6a48), 0.45f, 0.2f, 0, 0.9f);
        t.k.wall(l, b, 11, dark, 0.34f), t.k.wall(b, r, 11, dark, 0.28f);
        t.tower(62, 52, 9, 17, 9, t.roof, dark);
        t.house(36, 68, 10, 18, 7, 7, false, t.roof), t.house(50, 62, 9, 14, 7, 6, false, t.roof);
        t.tower(77, 60, 15, 36, 0, t.roof, dark, false, true);
        t.tower(71, 31, 4.5f, 6, 9, t.roof, dark), t.tower(84, 31, 4.5f, 6, 9, t.roof, dark);
        t.tower(77.5f, 30, 8, 5, 15, t.roof, dark, true);
        t.house(62, 76, 15, 24, 10, 10, false, t.roof, 3), t.house(32, 78, 10, 14, 7, 7, true, t.roof),
            t.house(96, 72, 10, 13, 6, 7, true, t.roof), t.house(54, 86, 9, 13, 6, 6, false, t.roof);
        t.k.wall(l, f, 13, dark, 0.62f), t.k.wall(f, r, 13, dark, 0.36f);
        t.k.gate({88, 82.5f}, 6, 9);
        t.tower(12, 73, 9, 18, 10, t.roof, dark), t.tower(112, 71, 9, 18, 10, t.roof, dark),
            t.tower(64, 96, 10, 18, 10, t.roof, dark), t.tower(38, 84, 7, 16, 8, t.roof, dark);
        return t.d.finish(parchment, color);
    }
    Town t(116, 92, scale, 10200, color, dress, 0xb0905a); // crowded around four tall towers
    t.k.shade({58, 74}, 108, 30);
    t.tower(52, 50, 8.5f, 34, 0, t.roof, t.wall, true), t.tower(28, 56, 8.5f, 34, 0, t.roof, t.wall),
        t.tower(72, 52, 8, 28, 0, t.roof, t.wall, true);
    for (const auto& [x, y, m] : {std::tuple{40.0f, 56.0f, 0},
                                  {62.0f, 57.0f, 1},
                                  {84.0f, 62.0f, 1},
                                  {22.0f, 66.0f, 1},
                                  {38.0f, 69.0f, 0},
                                  {58.0f, 68.0f, 0},
                                  {80.0f, 73.0f, 0}})
        t.house(x, y, 12, 15, 9, 7, m == 1, t.roof);
    t.tower(101, 72, 9.5f, 34, 0, t.roof, t.wall, true);
    for (const auto& [x, y, m] :
         {std::tuple{24.0f, 79.0f, 0}, {52.0f, 81.0f, 1}, {66.0f, 80.0f, 0}, {42.0f, 89.0f, 0}, {78.0f, 88.0f, 1}})
        t.house(x, y, 12, 15, 9, 7, m == 1, t.roof);
    return t.d.finish(parchment, color);
}

Model::Picture towerCity(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    if (variant == 0) { // big pale towers over steep streets
        Town t(118, 106, scale, 10300, color, dress, 0xbcb09a);
        const PenColors pale = tinted(0xa8a496);
        t.k.shade({60, 86}, 112, 32);
        t.tower(50, 55, 15, 29, 12, t.roof, pale, true), t.tower(66, 52, 8, 22, 8, t.roof, pale);
        t.k.wall({50, 62}, {88, 58}, 15, pale, 0.5f);
        t.house(34, 62, 11, 13, 8, 8, true, t.roof), t.house(64, 68, 11, 15, 8, 8, false, t.roof);
        t.tower(92, 68, 18, 36, 14, t.roof, pale, true), t.tower(78, 74, 11, 24, 9, t.roof, pale),
            t.tower(106, 78, 11, 24, 9, t.roof, pale);
        for (const auto& [x, y, m] : {std::tuple{18.0f, 74.0f, 0},
                                      {40.0f, 76.0f, 0},
                                      {62.0f, 82.0f, 1},
                                      {26.0f, 86.0f, 1},
                                      {46.0f, 89.0f, 0},
                                      {76.0f, 90.0f, 0},
                                      {94.0f, 92.0f, 1},
                                      {20.0f, 98.0f, 0},
                                      {62.0f, 100.0f, 0}})
            t.house(x, y, 12, 14, 8, 8, m == 1, t.roof);
        return t.d.finish(parchment, color);
    }
    Town t(104, 96, scale, 10400, color, dress, 0xa89c88); // a gray castle with its village at the gate
    t.k.shade({52, 78}, 98, 30);
    t.tower(66, 48, 13, 34, 0, t.roof, t.stone, true, true), t.tower(28, 54, 12, 28, 0, t.roof, t.stone, false, true);
    t.house(64, 31, 7, 7, 3, 6, false, t.roof, 0), t.house(27, 40, 7, 7, 3, 6, false, t.roof, 0);
    t.k.wall({30, 62}, {68, 56}, 18, t.stone, 0.5f), t.k.wall({68, 56}, {92, 66}, 14, t.stone, 0.36f);
    t.k.gate({48, 59}, 7, 11);
    t.tower(92, 70, 9, 20, 9, t.blue, t.stone), t.tower(80, 66, 8, 20, 8, t.blue, t.stone);
    for (const auto& [x, y, m] : {std::tuple{16.0f, 72.0f, 0},
                                  {40.0f, 74.0f, 1},
                                  {62.0f, 76.0f, 0},
                                  {28.0f, 86.0f, 0},
                                  {88.0f, 84.0f, 1},
                                  {52.0f, 92.0f, 0}})
        t.house(x, y, 12, 14, 8, 8, m == 1, x == 62.0f ? t.blue : t.roof);
    return t.d.finish(parchment, color);
}

Model::Picture palisadeTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    const PenColors wood = tinted(0x7e5840, 0.4f);
    if (variant == 0) { // a pagoda behind a ring of stakes
        Town t(120, 104, scale, 10500, color, dress, 0xa88a68);
        const auto at = [](float a) { return Spot{60 + 48 * std::cos(a), 72 + 21 * std::sin(a)}; };
        t.k.shade({60, 80}, 116, 40);
        const auto side = [&](int from, int to) {
            for (int i = from; i < to; ++i) {
                const float a = kPi * 2 * static_cast<float>(i) / 10;
                t.k.wall(at(a), at(a + kPi / 5), 9, wood, i < 3 ? 0.36f : 0.6f, true);
            }
        };
        side(5, 10);
        for (const int i : {6, 9}) {
            const Spot p = at(kPi * 2 * static_cast<float>(i) / 10);
            t.tower(p.x, p.y + 2, 9, 18, 9, t.roof, wood, false, true);
        }
        t.house(36, 64, 11, 15, 7, 7, true, t.blue);
        pagoda(t.k, 68, 74, 40, 3, t.roof, t.wall);
        t.house(30, 78, 10, 14, 6, 7, false, t.roof), t.house(84, 84, 10, 15, 6, 7, false, t.blue),
            t.house(58, 86, 9, 12, 5, 6, true, t.roof);
        side(0, 5);
        for (const int i : {0, 5, 1, 4}) {
            const Spot p = at(kPi * 2 * static_cast<float>(i) / 10);
            t.tower(p.x, p.y + 2, 9, 18, 9, t.roof, wood, false, true);
        }
        t.k.gate({60, 93}, 8, 8);
        return t.d.finish(parchment, color);
    }
    Town t(122, 92, scale, 10600, color, dress, 0xa08a70); // around a stepped hill of green stone
    const Spot l{10, 52}, b{58, 32}, r{112, 54}, f{66, 82};
    const PenColors moss = tinted(0x7c8048, 0.4f);
    t.k.shade({62, 62}, 118, 50);
    t.k.wall(l, b, 8, wood, 0.34f), t.k.wall(b, r, 8, wood, 0.3f);
    t.tower(34, 43, 8, 17, 9, t.roof, wood, false, true), t.tower(58, 34, 8, 17, 9, t.roof, wood, false, true),
        t.tower(86, 44, 8, 17, 9, t.roof, wood, false, true);
    for (int i = 0; i < 5; ++i) { // the steps
        const float s = 1 - 0.18f * static_cast<float>(i), y = 62 - 6.2f * static_cast<float>(i), w = 25 * s,
                    q = 11 * s;
        t.k.face({{42 - w, y}, {42, y + q}, {42, y + q - 6.4f}, {42 - w, y - 6.4f}}, moss, 0.66f, 1.5f, 1.1f);
        t.k.face({{42, y + q}, {42 + w, y}, {42 + w, y - 6.4f}, {42, y + q - 6.4f}}, moss, 0.34f, 1.5f, 1.1f);
        t.k.face({{42 - w, y - 6.4f}, {42, y + q - 6.4f}, {42 + w, y - 6.4f}, {42, y - q - 6.4f}}, moss, 0.84f, 0.3f,
                 1.1f, 0.9f);
    }
    for (const auto& [x, y, m] :
         {std::tuple{84.0f, 56.0f, 0}, {72.0f, 64.0f, 1}, {90.0f, 66.0f, 0}, {62.0f, 74.0f, 0}, {78.0f, 74.0f, 1}})
        t.house(x, y, 8, 10, 6, 7, m == 1, t.roof, 1);
    t.k.wall(l, f, 9, wood, 0.62f), t.k.wall(f, r, 9, wood, 0.4f);
    t.k.gate({90, 69}, 6, 7);
    t.tower(10, 55, 9, 19, 9, t.roof, wood, false, true), t.tower(112, 57, 9, 19, 9, t.roof, wood, false, true),
        t.tower(38, 70, 8, 17, 8, t.roof, wood, false, true), t.tower(66, 86, 9, 19, 9, t.roof, wood, false, true);
    return t.d.finish(parchment, color);
}

Model::Picture spireCastle(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    const PenColors red = tinted(0x944434, 0.4f), orange = tinted(0xa8663a, 0.4f);
    Town t(104, 112, scale, 10700 + static_cast<std::uint32_t>(variant) * 100, color, dress, 0xb8ae9c);
    t.k.shade({52, 94}, 96, 28);
    if (variant == 0) {
        t.tower(40, 64, 11, 29, 20, t.roof, t.wall, true), t.tower(54, 66, 7, 24, 12, t.roof, t.wall);
        t.tower(78, 72, 13, 32, 15, t.roof, t.wall, true), t.tower(66, 72, 7, 26, 12, t.roof, t.wall);
        t.k.wall({26, 82}, {82, 84}, 22, t.wall, 0.5f);
        t.house(44, 84, 14, 30, 20, 12, false, t.roof, 3);
        t.tower(20, 84, 10, 32, 14, red, t.wall), t.tower(88, 90, 10, 26, 14, t.roof, t.wall);
        t.house(26, 94, 10, 12, 8, 8, false, orange), t.house(48, 97, 12, 14, 9, 9, false, t.roof),
            t.house(76, 96, 11, 12, 8, 8, true, t.roof);
        t.house(16, 103, 10, 11, 7, 7, false, orange), t.house(38, 107, 10, 12, 7, 7, true, red),
            t.house(62, 107, 10, 13, 7, 7, false, orange), t.house(88, 105, 9, 10, 6, 7, true, orange);
    } else { // a gate between two towers
        t.tower(52, 58, 14, 27, 18, t.roof, t.wall, true), t.tower(34, 66, 9, 28, 16, t.roof, t.wall),
            t.tower(70, 66, 9, 28, 16, t.roof, t.wall);
        t.house(40, 76, 14, 26, 16, 12, false, t.roof, 3);
        t.k.wall({12, 86}, {40, 96}, 16, t.wall, 0.64f), t.k.wall({62, 96}, {92, 86}, 16, t.wall, 0.4f);
        t.k.face({{38, 100}, {64, 100}, {64, 78}, {38, 78}}, t.wall, 0.56f, 1.5f);
        t.k.gate({51, 100}, 9, 14);
        t.tower(38, 102, 10, 30, 14, t.roof, t.wall), t.tower(65, 102, 10, 30, 14, t.roof, t.wall),
            t.tower(12, 90, 10, 24, 13, t.roof, t.wall), t.tower(92, 90, 10, 24, 13, t.roof, t.wall);
    }
    return t.d.finish(parchment, color);
}

Model::Picture darkCastle(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Town t(116, 104, scale, 10900 + static_cast<std::uint32_t>(variant) * 100, color, dress, 0x807888);
    const PenColors dark = tinted(0x5a5462, 0.35f);
    t.k.shade({58, 84}, 110, 34);
    if (variant == 0) { // its town has the same roofs
        t.tower(48, 54, 8, 28, 22, t.roof, dark), t.tower(70, 54, 8, 26, 20, t.roof, dark),
            t.tower(59, 56, 13, 26, 16, t.roof, dark, true);
        t.house(48, 66, 14, 24, 14, 10, false, t.roof, 3);
        t.tower(40, 70, 9, 24, 17, t.roof, dark), t.tower(82, 72, 9, 24, 17, t.roof, dark);
        for (const auto& [x, y, m] : {std::tuple{22.0f, 72.0f, 1},
                                      {96.0f, 76.0f, 0},
                                      {16.0f, 84.0f, 0},
                                      {42.0f, 84.0f, 1},
                                      {64.0f, 84.0f, 0},
                                      {34.0f, 97.0f, 0},
                                      {58.0f, 99.0f, 1},
                                      {82.0f, 94.0f, 0}})
            t.house(x, y, 12, 14, 8, 9, m == 1, t.roof);
    } else { // alone on its rock
        t.k.face({{14, 84}, {24, 68}, {40, 60}, {76, 60}, {94, 70}, {104, 86}, {88, 96}, {60, 100}, {30, 96}}, dark,
                 0.45f, 1.3f, 1.2f, 0.42f);
        for (const float x : {28.0f, 44.0f, 62.0f, 82.0f}) t.k.stroke({{x, 76}, {x - 3, 86}, {x + 1, 95}}, 1.1f);
        t.tower(60, 62, 16, 31, 17, t.roof, dark, true), t.tower(38, 68, 10, 29, 18, t.roof, dark),
            t.tower(80, 70, 10, 29, 18, t.roof, dark);
        t.k.wall({24, 82}, {58, 88}, 16, dark, 0.6f), t.k.wall({58, 88}, {94, 80}, 16, dark, 0.4f);
        t.k.gate({50, 86}, 7, 11);
        t.tower(24, 84, 9, 22, 15, t.roof, dark), t.tower(94, 82, 9, 22, 15, t.roof, dark),
            t.tower(59, 92, 10, 24, 16, t.roof, dark);
    }
    return t.d.finish(parchment, color);
}

Model::Picture domedTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Town t(94, 74, scale, 11100 + static_cast<std::uint32_t>(variant) * 100, color, dress, 0xa69c9a);
    t.k.shade({47, 58}, 88, 28);
    const auto dome = [&](float x, float y, float w, float walls) {
        t.k.dome({x, y}, w, w * 0.50f, t.roof, t.wall, walls),
            t.k.stroke({{x, y - walls - w * 0.48f}, {x, y - walls - w * 0.72f}}, 1.5f, 1, 0.3f);
    };
    if (variant == 0) {
        t.tower(66, 38, 7, 20, 12, t.roof, t.wall), t.tower(28, 40, 7, 18, 12, t.roof, t.wall);
        dome(47, 46, 26, 13), dome(22, 54, 18, 8), dome(74, 54, 20, 9);
        t.house(40, 62, 9, 12, 7, 6, false, t.roof), dome(58, 64, 15, 6), t.house(20, 68, 9, 12, 6, 6, false, t.roof),
            t.house(80, 67, 9, 11, 6, 6, true, t.roof);
    } else {
        dome(28, 40, 22, 12), t.tower(50, 42, 9, 26, 14, t.roof, t.wall, true), dome(70, 44, 22, 11);
        dome(16, 58, 17, 7), t.house(36, 60, 10, 14, 8, 7, false, t.roof), dome(66, 62, 24, 9),
            t.house(86, 62, 9, 9, 6, 6, true, t.roof), dome(38, 70, 16, 5);
    }
    return t.d.finish(parchment, color);
}

Model::Picture paleTower(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress) {
    Drawn d(variant ? 34.0f : 40.0f, variant ? 84.0f : 108.0f, scale, 11300 + static_cast<std::uint32_t>(variant) * 100,
            dress);
    PenKit k(d, kLine);
    const PenColors roof = tinted(color, 0.42f), pale = tinted(variant ? 0x9a9a98 : 0xb4b8b4, 0.7f);
    if (variant) { // stout, of gray stone
        k.shade({17, 78}, 32, 9);
        k.tower({17, 78}, {15, 48, 17, true, false, 0}, roof, pale);
        k.rock({8, 81}, 8, 7), k.rock({26, 81}, 9, 6);
        return d.finish(parchment, color);
    }
    k.shade({20, 101}, 38, 10);
    k.tower({20, 100}, {17, 60, 30, false, false, 0}, roof, pale);
    for (const float x : {9.5f, 30.5f})
        k.face({{x - 2.4f, 37}, {x, 20}, {x + 2.4f, 37}}, roof, x < 20 ? 0.7f : 0.4f, 1.5f,
               1.1f);             // small spires around the big one
    for (int i = 0; i < 3; ++i) { // braces that cross
        const float y = 44 + 17 * static_cast<float>(i);
        k.stroke({{12, y}, {28, y + 16}}, 1.2f, 1, 1, 0.85f), k.stroke({{28, y}, {12, y + 16}}, 1.2f, 1, 1, 0.85f);
    }
    k.face({{8, 102}, {12, 92}, {20, 95}, {28, 92}, {32, 102}, {20, 106}}, pale, 0.42f, 1.5f);
    k.window({20, 103}, 4, 7);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
