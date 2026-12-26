// Buildings for city maps (#263). Each stands with its front to +y and shows from every side, because it's turned to
// face its street, and from straight above too.

#include "core/stamp_city.h"

#include "core/stamp_parts.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr Paint kGlass{Stuff::Dark, 0x3a2c20}, kDoor{Stuff::Wood, 0x5e3d25}, kCream{Stuff::Cloth, 0xe3d3ac},
    kWater{Stuff::Plain, 0x5d97ab}, kIron{Stuff::Plain, 0x4a4643};

enum Side { Front, Right, Back, Left };
// An opening on a wall that is `off` from the middle, seen from any side.
void hole(Model& m, Side side, float off, float along, float z, float w, float h, bool round, Paint p = kGlass) {
    const bool far = side == Back || side == Left;
    opening(m, side == Front || side == Back ? 0 : 1, far ? -off - 0.24f : off, along, z, w, h, round, p);
}
// Beams on a gable wall at x = `x`.
void beams(Model& m, float x, float half, float z, float tall, float peak) {
    const float w = 0.7f;
    m.ink({{x, -half, z + tall}, {x, half, z + tall}}, w, 0);
    m.ink({{x, -half, z + 0.3f}, {x, half, z + 0.3f}}, w, 0);
    for (const float y : {-0.96f, -0.33f, 0.33f, 0.96f})
        m.ink({{x, half * y, z}, {x, half * y, z + tall}}, w * 0.8f, 0);
    m.ink({{x, 0, z + tall}, {x, 0, z + tall + peak * 0.9f}}, w * 0.8f, 0);
}
void chimney(Model& m, float x, float y, float top, float wide = 2.2f) {
    m.part();
    m.box({x - wide / 2, y - wide / 2, 5}, {wide, wide, top - 5}, kStone);
    m.part();
    m.box({x - wide / 2 - 0.4f, y - wide / 2 - 0.4f, top}, {wide + 0.8f, wide + 0.8f, 0.9f}, kStone);
    m.part();
    m.box({x - wide / 4, y - wide / 4, top + 0.9f}, {wide / 2, wide / 2, 0.15f}, kDark);
}

struct Body {
    float wide, deep, tall, roof;
    bool gable = false; // its gable looks at the street, not its long side
    float upper = 0;    // another floor, a little wider and with beams
    Paint low = kPlaster;
};
// A house around (0, 0) of where the model is placed; returns how high its ridge is.
float body(Model& m, V at, const Body& b, Paint roof) {
    const float turn = b.gable ? kPi / 2 : 0;
    const float len = b.gable ? b.deep : b.wide, across = b.gable ? b.wide : b.deep;
    m.at(at, turn);
    if (b.upper > 0) {
        m.part();
        m.box({-len / 2, -across / 2, 0}, {len, across, b.tall}, b.low);
        const float l = len + 1.4f, a = across + 1.4f;
        m.gable({-l / 2, -a / 2, b.tall}, {l, a, b.upper}, b.roof, 1.3f, kPlaster, roof);
        beams(m, l / 2 + 0.1f, a / 2, b.tall, b.upper, b.roof);
        beams(m, -l / 2 - 0.1f, a / 2, b.tall, b.upper, b.roof);
        for (const float y : {a / 2 + 0.1f, -a / 2 - 0.1f}) {
            for (const float z : {b.tall + 0.3f, b.tall + b.upper - 0.2f})
                m.ink({{-l / 2, y, z}, {l / 2, y, z}}, 0.7f, 0);
            for (float x = -l / 2 + 0.3f; x <= l / 2; x += (l - 0.6f) / 4)
                m.ink({{x, y, b.tall}, {x, y, b.tall + b.upper}}, 0.55f, 0);
        }
    } else
        m.gable({-len / 2, -across / 2, 0}, {len, across, b.tall}, b.roof, 1.4f, b.low, roof);
    m.at(at);
    // Windows all around, and a door at the front.
    const float w = b.wide / 2, d = b.deep / 2, up = b.upper > 0 ? 0.7f : 0;
    hole(m, Front, d, b.wide * 0.18f, 0, 3, 5.4f, true, kDoor);
    hole(m, Front, d, -b.wide * 0.2f, b.tall * 0.4f, 2.6f, 2.6f, false);
    const float z = b.upper > 0 ? b.tall + b.upper * 0.32f : b.tall * 0.4f, h = b.upper > 0 ? b.upper * 0.42f : 2.8f;
    for (const float t : {-0.24f, 0.24f}) {
        if (b.upper > 0) hole(m, Front, d + up, b.wide * t, z, 2, h, false);
        hole(m, Back, d + up, b.wide * t, z, 2, h, false);
        hole(m, Right, w + up, b.deep * t, z, 2, h, false);
        hole(m, Left, w + up, b.deep * t, z, 2, h, false);
    }
    return b.tall + b.upper + b.roof;
}

void barrels(Model& m, float x, float y) {
    for (const auto& [a, b] : {std::pair{0.0f, 0.0f}, {2.6f, 0.5f}, {1.2f, 2.3f}}) {
        m.part();
        m.drum({x + a, y + b, 0}, 1.2f, 1.2f, 2.6f, {Stuff::Wood, 0x916540}, 12);
    }
}

} // namespace

void cityTownhouse(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    static const Body kAll[] = {{14, 19, 7, 8.5f, true, 7, kStone},
                                {19, 15, 7, 8, false, 6.5f, kPlaster},
                                {13, 17, 9, 8, true, 0, kPlaster},
                                {24, 15, 8.5f, 8, false, 0, kPlaster}};
    const Body& b = kAll[variant % 4];
    const float top = body(m, {0, 0, 0}, b, roof);
    if (b.gable)
        chimney(m, b.wide * 0.22f, -b.deep * 0.2f, top + 0.5f);
    else
        chimney(m, b.wide * 0.3f, -b.deep * 0.16f, top + 1);
    m.at({0, 0, 0});
}

void cityInn(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    const float top = body(m, {0, -7, 0}, {36, 16, 7.5f, 9, false, 7, kStone}, roof);
    chimney(m, 9, -10, top + 1.5f, 2.8f);
    body(m, {-11.5f, 9, 0}, {13, 18, 7.5f, 8, true, 0, kPlaster}, roof); // a wing toward the street
    // The sign, on an arm by the door.
    m.at({0, 0, 0});
    m.part();
    m.tube({{2.6f, 1, 10}, {2.6f, 6, 10}}, {0.4f}, kWood);
    m.part();
    m.box({2.3f, 2.4f, 5.6f}, {0.7f, 3.4f, 3.6f}, {Stuff::Wood, 0xb8863c});
    barrels(m, 12, 3);
    // A trough and a hitching rail in the yard.
    m.part();
    m.box({0, 14, 0}, {8, 2.6f, 2.2f}, kWood);
    m.part();
    m.face({{0.5f, 14.5f, 2.25f}, {7.5f, 14.5f, 2.25f}, {7.5f, 16.1f, 2.25f}, {0.5f, 16.1f, 2.25f}}, kWater);
}

void citySmithy(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    body(m, {-6, -2, 0}, {18, 17, 8, 7.5f, false, 0, kStone}, roof);
    // The open forge under a lean-to.
    m.at({0, 0, 0});
    for (const float y : {-8.5f, 5.5f}) {
        m.part();
        m.box({14.4f, y, 0}, {1.2f, 1.2f, 6.4f}, kWood);
    }
    m.part();
    m.box({4, -8, 0}, {7, 6, 4.6f}, kStone);
    m.part();
    m.face({{5, -6.6f, 4.7f}, {10, -6.6f, 4.7f}, {10, -3, 4.7f}, {5, -3, 4.7f}}, {Stuff::Plain, 0xe07a2c});
    hole(m, Front, -2, 7.5f, 0.6f, 4, 3.2f, true, {Stuff::Plain, 0xd9682a});
    m.part(); // the roof
    const Paint shed{Stuff::Wood, 0x8a6a48};
    m.sheet({{{3, -10, 9}, {17, -10, 6.4f}}, {{3, 7.6f, 9}, {17, 7.6f, 6.4f}}}, shed, true);
    m.face({{3, 7.6f, 9}, {17, 7.6f, 6.4f}, {17, 7.6f, 5.6f}, {3, 7.6f, 8.2f}}, shed);
    m.face({{17, -10, 6.4f}, {17, 7.6f, 6.4f}, {17, 7.6f, 5.6f}, {17, -10, 5.6f}}, shed);
    chimney(m, 7, -6, 17, 4);
    // An anvil on its block, a trough and wood.
    m.part();
    m.drum({9, 12, 0}, 1.7f, 1.5f, 2.2f, kWood, 12);
    m.part();
    m.box({7, 11.2f, 2.2f}, {4.4f, 1.6f, 1.3f}, kIron);
    m.part();
    m.drum({14, 10, 0}, 1.7f, 1.8f, 2.6f, kWood, 12);
    m.part();
    m.drum({14, 10, 2.6f}, 1.4f, 1.4f, 0.1f, kWater, 12);
    for (int i = 0; i < 3; ++i) {
        m.part();
        const float z = i == 2 ? 2 : 0.8f, y = i == 2 ? 9.6f : 8.6f + 2 * static_cast<float>(i);
        m.tube({{-12, y, z}, {-3, y, z}}, {0.9f}, {Stuff::Wood, 0x8b6039});
    }
}

void cityStall(Model& m, std::uint32_t color, int variant) {
    const Paint cloth = mainOf(Stuff::Cloth, color);
    const float w = variant == 1 ? 18.0f : 12.0f, half = w / 2;
    for (const float x : {-half, half})
        for (const float y : {-4.0f, 4.0f}) {
            m.part();
            m.tube({{x, y, 0}, {x, y, y > 0 ? 7.0f : 9.0f}}, {0.45f}, kWood);
        }
    m.part();
    m.box({-half + 0.6f, 1.6f, 0}, {w - 1.2f, 3.6f, 3.2f}, {Stuff::Wood, 0x9a7449});
    static constexpr std::uint32_t kGoods[] = {0xb7472a, 0xd9a23a, 0x7d8f3a, 0xc9c2a0};
    const int n = static_cast<int>(w / 2.6f);
    for (int i = 0; i < n; ++i) {
        m.part();
        const float x = -half + 2 + (w - 4) * static_cast<float>(i) / static_cast<float>(n - 1);
        m.ball({x, 4.2f, 3.7f}, {1.1f, 0.9f, 0.9f}, {Stuff::Plain, kGoods[(i + variant) % 4]}, 0.2f);
    }
    // Striped cloth, hanging a little between the posts.
    m.part();
    const int stripes = variant == 1 ? 9 : 6;
    for (int i = 0; i < stripes; ++i) {
        const auto at = [&](int k) {
            return -half - 0.8f + (w + 1.6f) * static_cast<float>(k) / static_cast<float>(stripes);
        };
        const Paint p = i % 2 ? kCream : cloth;
        const float a = at(i), b = at(i + 1);
        m.sheet({{{a, -5, 9.4f}, {b, -5, 9.4f}}, {{a, 0, 7.7f}, {b, 0, 7.7f}}, {{a, 5.4f, 7}, {b, 5.4f, 7}}}, p, true);
        m.face({{a, 5.4f, 7}, {b, 5.4f, 7}, {b, 5.6f, 5.7f}, {(a + b) / 2, 5.6f, 5.1f}, {a, 5.6f, 5.7f}}, p);
    }
    if (variant == 1) {
        m.at({half + 3, 3, 0});
        barrels(m, 0, -2);
        m.at({0, 0, 0});
    }
}

void cityTemple(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    // The nave, its lower aisles, the round end and the tower over the door.
    m.at({0, 0, 0}, kPi / 2); // now x runs to the front
    for (const float side : {-1.0f, 1.0f}) {
        const float in = side * 9, out = side * 16;
        m.part();
        m.box({-22, std::min(in, out), 0}, {40, 7, 9}, kStone);
        m.part();
        m.sheet({{{-23, in, 13.5f}, {19, in, 13.5f}}, {{-23, out + side, 8.6f}, {19, out + side, 8.6f}}}, roof, true);
        for (int i = 0; i < 5; ++i) {
            const float x = -18 + 8.4f * static_cast<float>(i);
            m.part();
            m.box({x - 5.2f, side > 0 ? out : out - 1.8f, 0}, {1.8f, 1.8f, 8}, kStone);
            hole(m, side > 0 ? Front : Back, 16, x, 2, 2.2f, 5, true);
            hole(m, side > 0 ? Front : Back, 9, x, 14.4f, 2, 3.6f, true);
        }
    }
    m.gable({-22, -9, 0}, {42, 18, 19}, 12, 1.2f, kStone, roof);
    m.part();
    m.drum({-22, 0, 0}, 8.4f, 8.4f, 15, kStone, 24, false);
    m.part();
    m.cone({-22, 0, 15}, 9.6f, 8, roof, 24);
    m.part();
    m.block({18, -7, 0}, {14, 14, 36}, 0.6f, kStone);
    m.part();
    m.box({17.8f, -7.4f, 20}, {14.6f, 14.8f, 1.2f}, kStone);
    m.part();
    m.box({17.6f, -7.6f, 36}, {14.8f, 15.2f, 1.4f}, kStone);
    m.at({0, 0, 0});
    m.part();
    m.at({0, 25, 0}, kPi / 4);
    m.cone({0, 0, 37.4f}, 10.4f, 24, roof, 4);
    m.at({0, 25, 0});
    for (const Side s : {Front, Right, Back, Left}) hole(m, s, 6.6f, 0, 25, 3.6f, 7.5f, true);
    hole(m, Front, 7, 0, 0, 6, 10, true, kDoor);
    hole(m, Front, 6.8f, 0, 13.4f, 4.4f, 4.4f, true);
    m.ink({{0, 0, 61}, {0, 0, 65}}, 0.8f, 0);
    m.at({0, 0, 0});
}

void cityFountain(Model& m, std::uint32_t color, int) {
    const Paint stone = mainOf(Stuff::Stone, color);
    m.part();
    m.drum({0, 0, 0}, 12, 12, 1, kStone, 24);
    m.part();
    m.drum({0, 0, 1}, 9.6f, 9.8f, 3, stone, 24, false);
    m.part();
    m.drum({0, 0, 4}, 9.8f, 9.8f, 0.01f, stone, 24);
    m.part();
    m.drum({0, 0, 4.05f}, 8.4f, 8.4f, 0.01f, kWater, 24);
    m.part();
    m.drum({0, 0, 4}, 1.8f, 1.3f, 6, stone, 14, false);
    m.part();
    m.drum({0, 0, 9.4f}, 1.6f, 4.6f, 1.8f, stone, 20);
    m.part();
    m.drum({0, 0, 11.25f}, 3.8f, 3.8f, 0.01f, kWater, 20);
    m.part();
    m.drum({0, 0, 11.2f}, 0.9f, 0.6f, 3.4f, stone, 12);
    m.ball({0, 0, 15}, {1.3f, 1.3f, 1.3f}, stone);
    for (int i = 0; i < 6; ++i) { // water falling
        const float a = kPi / 3 * static_cast<float>(i) + 0.3f, c = std::cos(a), s = std::sin(a);
        m.ink({{c * 4.6f, s * 4.6f, 11}, {c * 5.4f, s * 5.4f, 9}, {c * 5.8f, s * 5.8f, 4.4f}}, 0.6f, 0.2f, 0xcfe6ea);
    }
}

const std::vector<Stamp>& city() {
    static const Model::Finish kSimple{false, 0, 0.7f, 1, 0, 0.75f, 20};
    static const std::vector<Stamp> all = {
        {"citytownhouse", "Townhouse", 4, 0xa8482a, cityTownhouse, kSimple, nullptr},
        {"cityinn", "Inn", 1, 0x8c4a2c, cityInn, kSimple, nullptr},
        {"citysmithy", "Smithy", 1, 0x5f6a78, citySmithy, kSimple, nullptr},
        {"citystall", "Market stall", 2, 0xa83a2a, cityStall, kSimple, nullptr},
        {"citytemple", "Temple", 1, 0x4f6a86, cityTemple, kSimple, nullptr},
        {"cityfountain", "Fountain", 1, 0xb5a792, cityFountain, kSimple, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
