// Homes and trade for city maps (#263).

#include "core/stamp_city_parts.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;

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

void cityInn(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    if (variant == 1) { // a tall one, with stables beside it
        const float ridge = body(m, {-6, 0, 0}, {19, 22, 7.5f, 10, true, 13, kStone}, roof);
        chimney(m, 5, -5, ridge + 1, 2.8f);
        m.at({0, 0, 0});
        sign(m, -12.5f, 11, 7, {Stuff::Wood, 0xb8863c});
        for (const float x : {8.0f, 13.5f, 19.0f}) post(m, x, 8, 6);
        m.part();
        m.box({4, -11, 0}, {15.6f, 1, 8}, kWood);
        lean(m, 3.6f, 20.4f, -11.6f, 10, 9, 6.6f, {Stuff::Thatch, 0xb08a3c});
        barrels(m, 5, 11.5f);
        return;
    }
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

Paint embers(const Model& m, std::uint32_t color) { return {Stuff::Plain, color, false, m.lit ? 0.9f : 0.0f}; }

void citySmithy(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    if (variant == 1) { // the forge in a hall of its own, open to the street
        for (const float x : {-10.0f, 10.0f})
            for (const float y : {-7.0f, 7.0f}) post(m, x, y, 8, 1.6f);
        m.part();
        m.box({-6, -6, 0}, {8, 6, 4.4f}, kStone);
        m.part();
        m.face({{-5, -5, 4.5f}, {1, -5, 4.5f}, {1, -1, 4.5f}, {-5, -1, 4.5f}}, embers(m, 0xe07a2c));
        m.part();
        m.box({-10, -8, 0}, {20, 1.2f, 8}, kStone);
        m.gable({-10.5f, -8, 7.2f}, {21, 16, 0.8f}, 7, 1.4f, kWood, roof);
        chimney(m, -2, -4, 18, 4);
        m.part();
        m.drum({4, 9.5f, 0}, 1.7f, 1.5f, 2.2f, kWood, 12);
        m.part();
        m.box({2, 8.7f, 2.2f}, {4.4f, 1.6f, 1.3f}, kIron);
        barrels(m, -9, 10);
        return;
    }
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
    m.face({{5, -6.6f, 4.7f}, {10, -6.6f, 4.7f}, {10, -3, 4.7f}, {5, -3, 4.7f}}, embers(m, 0xe07a2c));
    hole(m, Front, -2, 7.5f, 0.6f, 4, 3.2f, true, embers(m, 0xd9682a));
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

void cityCottage(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Thatch, color);
    if (variant == 0) {
        const float top = body(m, {0, 0, 0}, {19, 13, 6, 8.5f}, roof);
        chimney(m, 6, -1, top + 0.6f);
    } else if (variant == 1) { // with a shed at its side
        const float top = body(m, {-3, 0, 0}, {16, 13, 6, 8, false, 0, kStone}, roof);
        chimney(m, -5, -1, top + 0.6f);
        m.at({5, 0, 0}, -kPi / 2); // the shed's roof slopes to the right
        m.part();
        m.box({-5, 0, 0}, {10, 6.4f, 4}, kWood);
        lean(m, -5.8f, 5.8f, 0, 6.6f, 7.4f, 4, {Stuff::Thatch, 0x9a7a3c});
    } else { // with a garden in front
        const float top = body(m, {0, -7, 0}, {17, 12, 6, 8}, roof);
        chimney(m, 5.5f, -1, top + 0.6f);
        m.at({0, 0, 0});
        fence(m, {-11, 1, 0}, {-11, 12, 0});
        fence(m, {-11, 12, 0}, {0, 12, 0});
        fence(m, {5, 12, 0}, {11, 12, 0});
        fence(m, {11, 12, 0}, {11, 1, 0});
        m.part();
        m.box({-9.8f, 2, 0}, {8.8f, 8.8f, 0.3f}, {Stuff::Plain, 0x8f6a45});
        for (const float x : {-8.0f, -5.3f, -2.6f})
            for (const float y : {3.6f, 6.4f, 9.2f})
                m.ball({x, y, 0.9f}, {1.1f, 1, 0.9f}, {Stuff::Leaf, 0x7d9440}, 0.2f);
        bush(m, 8, 5, 2.2f);
    }
    m.at({0, 0, 0});
}

void cityManor(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    const Body main{34, 17, 16, 10, false, 0, kStone, false};
    const float top = body(m, {0, -6, 0}, main, roof);
    for (const float x : {-9.0f, 9.0f}) chimney(m, x, -3, top + 1.4f, 2.6f);
    for (const float t : {-10.0f, -5.0f, 5.0f, 10.0f})
        for (const float z : {2.6f, 9.8f}) hole(m, Front, 8.5f, t, z, 2.2f, 3.8f, z < 5);
    for (const float x : {-19.0f, 19.0f}) { // the wings
        if (variant == 1 && x > 0) continue;
        body(m, {x, 1, 0}, {13, 28, 14, 9, true, 0, kStone, false}, roof);
        for (const float t : {-0.5f, 0.5f}) hole(m, Front, 14, t * 6, 8.4f, 2.2f, 3.6f, false);
        hole(m, Front, 14, 0, 1.6f, 3.4f, 4, true);
    }
    m.at({0, 0, 0});
    if (variant == 1) { // a round tower in place of the other wing
        m.at({18, 1, 0});
        roundTower(m, {0, 0, 0}, 7, 24, 15, kStone, roof);
        for (const Side s : {Front, Right}) hole(m, s, 7, 0, 14, 2, 4, true);
        m.at({0, 0, 0});
    }
    // The porch, with steps.
    m.gable({-3.6f, 2, 0}, {7.2f, 5, 8.4f}, 0.8f, 0.6f, kStone, roof);
    hole(m, Front, 7, 0, 0.8f, 3.8f, 6.4f, true, kDoor);
    for (int i = 0; i < 2; ++i) {
        m.part();
        const auto k = static_cast<float>(i);
        m.box({-3.4f - k, 7, 0}, {6.8f + 2 * k, 1.6f + 1.4f * k, 1.4f - 0.7f * k}, kStone);
    }
}

void cityShop(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    static const Body kAll[] = {{16, 17, 7.6f, 8.5f, true, 7, kPlaster, false},
                                {21, 15, 7.6f, 8, false, 6.5f, kStone, false},
                                {17, 15, 8.6f, 8.5f, false, 0, kPlaster, false}};
    static constexpr std::uint32_t kCloths[] = {0x9c3a2b, 0x3f6a8c, 0x55753a},
                                   kBoards[] = {0xc08a3a, 0x8aa0b0, 0xb35a3a};
    const Body& b = kAll[variant % 3];
    const float top = body(m, {0, 0, 0}, b, roof), front = b.deep / 2;
    chimney(m, b.wide * 0.28f, -b.deep * 0.2f, top + 0.8f);
    // A wide window with a counter, a door beside it and an awning over both.
    hole(m, Front, front + 0.05f, -b.wide * 0.14f, 2, b.wide * 0.46f, 3.8f, false, kDark);
    hole(m, Front, front, b.wide * 0.29f, 0, 3, 5.4f, true, kDoor);
    m.part();
    m.box({-b.wide * 0.39f, front, 1.2f}, {b.wide * 0.5f, 2, 1}, kWood);
    for (int i = 0; i < 3; ++i) {
        m.part();
        const float x = -b.wide * 0.32f + b.wide * 0.18f * static_cast<float>(i);
        m.ball({x, front + 1, 2.7f}, {0.9f, 0.8f, 0.8f}, {Stuff::Plain, i == 1 ? 0xd9a23aU : 0xb0533aU}, 0.2f);
    }
    const float out = b.upper > 0 ? 0.7f : 0;
    awning(m, -b.wide * 0.42f, b.wide * 0.14f, front + out, 7.6f, {Stuff::Cloth, kCloths[variant % 3]});
    sign(m, b.wide * 0.45f, front + out, b.upper > 0 ? 8.4f : 4.4f, {Stuff::Wood, kBoards[variant % 3]});
    if (variant == 1) crates(m, b.wide / 2 + 1.4f, 2, 0, 3);
}

void cityWarehouse(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color), wood{Stuff::Wood, 0x9a7650};
    const int halls = variant == 1 ? 2 : 1;
    for (int i = 0; i < halls; ++i) {
        const float x = halls == 2 ? (i ? 9.4f : -9.4f) : 0, wide = halls == 2 ? 18.0f : 22.0f;
        m.at({x, 0, 0}, kPi / 2);
        m.gable({-17, -wide / 2, 0}, {34, wide, 13}, 9, 1.4f, wood, roof);
        m.at({x, 0, 0});
        for (const Side s : {Front, Back}) {
            hole(m, s, 17, 0, 0, 8, 9, false, kDoor);
            hole(m, s, 17, 0, 13.4f, 4, 4, false, kDark);
        }
        for (const float t : {-10.0f, 0.0f, 10.0f})
            for (const Side s : {Right, Left}) hole(m, s, wide / 2, t, 7.4f, 3, 2.4f, false);
        m.ink({{0, 17.3f, 0}, {0, 17.3f, 9}}, 0.6f, 0);
        // The hoist over the loft's door.
        m.part();
        m.tube({{0, 16, 19}, {0, 23, 19}}, {0.6f}, kWood);
        m.ink({{0, 22.4f, 19}, {0, 22.4f, 11}}, 0.4f, 0);
        m.part();
        m.box({-1.3f, 21.1f, 8.4f}, {2.6f, 2.6f, 2.6f}, {Stuff::Wood, 0xb08a58});
    }
    m.at({0, 0, 0});
    crates(m, halls == 2 ? 19.6f : 12.4f, 8, 0, 5);
    barrels(m, halls == 2 ? -23 : -15, 10);
}

// A hall of pale marble, with columns all around, a gable over its door and a dome.
void marbleHall(Model& m, Paint roof) {
    constexpr Paint kMarble{Stuff::Plaster, 0xe6e1d6}, kShade{Stuff::Plaster, 0xcfc9bc};
    for (int i = 0; i < 3; ++i) {
        const float in = 1.6f * static_cast<float>(i);
        m.part();
        m.box({-34 + in, -21 + in, static_cast<float>(i) * 1.2f}, {68 - 2 * in, 46 - 2 * in, 1.2f}, kMarble);
    }
    constexpr float kFoot = 3.6f, kTop = 21;
    m.part();
    m.box({-25, -13, kFoot}, {50, 27, kTop - kFoot}, kShade);
    for (const float x : {-18.0f, -9.0f, 9.0f, 18.0f}) hole(m, Front, 14, x, kFoot + 3, 3.4f, 9, true);
    hole(m, Front, 14, 0, kFoot, 6.4f, 12, true, kDoor);
    for (const float y : {-7.0f, 1.0f, 9.0f})
        for (const Side s : {Left, Right}) hole(m, s, 25, s == Right ? -y : y, kFoot + 3, 3, 9, true);
    const auto column = [&](float x, float y) {
        m.part();
        m.drum({x, y, kFoot}, 1.5f, 1.2f, kTop - kFoot, kMarble, 14);
    };
    for (int i = 0; i < 9; ++i)
        for (const float y : {-16.0f, 19.0f}) column(-29 + 7.25f * static_cast<float>(i), y);
    for (int i = 1; i < 5; ++i)
        for (const float x : {-29.0f, 29.0f}) column(x, -16 + 7 * static_cast<float>(i));
    m.part();
    m.box({-31.5f, -18.5f, kTop}, {63, 40, 3}, kMarble);
    m.at({0, 1.5f, 0});
    hip(m, 32, 20.5f, kTop + 3, 7, roof);
    m.at({0, 14, 0}, 1.5707963f); // the gable over the door
    m.gable({-6, -13, kTop + 3}, {14.5f, 26, 0.6f}, 8.5f, 0.8f, kMarble, roof);
    m.at({0, 0, 0});
    m.part();
    m.drum({0, -1, kTop + 5}, 11, 11, 9, kMarble, 28, false);
    for (int i = 0; i < 12; ++i) {
        m.at({0, -1, 0}, 0.5235988f * static_cast<float>(i));
        hole(m, Front, 10.9f, 0, kTop + 7.4f, 2, 4.6f, true);
    }
    m.at({0, 0, 0});
    m.part();
    m.drum({0, -1, kTop + 14}, 11.8f, 11.8f, 1.2f, kMarble, 28);
    std::vector<Line> rows;
    for (int i = 0; i <= 8; ++i) {
        const float a = 1.5707963f * static_cast<float>(i) / 8;
        Line row;
        for (int j = 0; j <= 28; ++j) {
            const float b = 6.2831853f * static_cast<float>(j % 28) / 28, r = std::max(0.02f, 11.2f * std::sin(a));
            row.push_back({r * std::cos(b), -1 + r * std::sin(b), kTop + 15.2f + 10 * std::cos(a)});
        }
        rows.push_back(std::move(row));
    }
    m.part();
    m.sheet(rows, roof);
    m.ink({{0, -1, kTop + 25}, {0, -1, kTop + 30}}, 0.9f, 0);
}

void cityGuildhall(Model& m, std::uint32_t color, int variant) {
    if (variant == 2) return marbleHall(m, mainOf(Stuff::Tiles, color));
    const Paint roof = mainOf(Stuff::Tiles, color), banner{Stuff::Cloth, variant ? 0x3f5f8cU : 0x9c3a2bU};
    const float top = body(m, {0, 0, 0}, {40, 21, 10, 12, false, 9, kStone, false}, roof);
    // Arches along the street.
    for (int i = 0; i < 5; ++i)
        hole(m, Front, 10.5f, -16 + 8 * static_cast<float>(i), 0, 5, 7.6f, true, i == 2 ? kDoor : kDark);
    if (variant == 0) { // a turret on the ridge
        m.part();
        m.box({-3, -3, top - 4}, {6, 6, 9}, kPlaster);
        for (const Side s : {Front, Right, Back, Left}) hole(m, s, 3, 0, top - 0.6f, 2.4f, 4, true);
        m.part();
        m.at({0, 0, 0}, kPi / 4);
        m.cone({0, 0, top + 5}, 5.2f, 11, roof, 4);
        m.at({0, 0, 0});
        m.ink({{0, 0, top + 16}, {0, 0, top + 19}}, 0.6f, 0);
    } else { // a gable to the street in the middle, with a clock
        m.at({0, 5, 0}, kPi / 2);
        m.gable({-5, -7, 10}, {12.4f, 14, 14}, 10, 1.2f, kPlaster, roof);
        m.at({0, 5, 0});
        m.part();
        Line face;
        for (int i = 0; i < 16; ++i) {
            const float a = kPi / 8 * static_cast<float>(i);
            face.push_back({3 * std::cos(a), 7.6f, 24 + 3 * std::sin(a)});
        }
        m.face(face, kCream);
        m.ink({{0, 7.8f, 26}, {0, 7.8f, 24}, {1.4f, 7.8f, 23.4f}}, 0.5f, 0);
        for (const float x : {-3.4f, 3.4f}) hole(m, Front, 7.4f, x, 12.6f, 2.6f, 5.4f, true);
        m.at({0, 0, 0});
    }
    for (const float x : {-13.0f, 13.0f}) { // banners between the arches
        m.part();
        m.face({{x - 1.6f, 11.8f, 18},
                {x + 1.6f, 11.8f, 18},
                {x + 1.6f, 11.8f, 9},
                {x, 11.8f, 7.4f},
                {x - 1.6f, 11.8f, 9}},
               banner);
    }
    for (const float x : {-15.0f, 15.0f}) chimney(m, x, -4, top + 0.6f, 2.6f);
}

void cityMill(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    if (variant == 1) { // on a stream: the wheel is at its right side
        const float top = body(m, {-3, 0, 0}, {20, 16, 8, 8.5f, true, 6.5f, kStone}, roof);
        chimney(m, -5, -5, top);
        m.at({0, 0, 0});
        m.part();
        const float x = 10.6f, z = 5.2f, r = 8.4f;
        wheel(m, x, z, r, 4.2f, 3, 0.3f);
        m.part();
        m.tube({{x - 3, 0, z}, {x + 5, 0, z}}, {0.9f}, kWood);
        return;
    }
    // A windmill, its sails to the front.
    m.part();
    m.drum({0, 0, 0}, 11, 7.4f, 27, kPlaster, 20, false);
    m.part();
    m.drum({0, 0, 9}, 11.6f, 11.6f, 0.9f, kWood, 20);
    m.part();
    m.cone({0, 0, 27}, 9, 9, roof, 16);
    hole(m, Front, 11.05f, 0, 0, 3.6f, 6, true, kDoor);
    for (const Side s : {Right, Left, Back}) hole(m, s, 9, 0, 15, 2.2f, 3.6f, true);
    m.part();
    m.tube({{0, 4, 27.5f}, {0, 14, 28.6f}}, {1.2f}, kWood);
    for (int i = 0; i < 4; ++i) {
        const float a = kPi / 2 * static_cast<float>(i) + 0.42f, c = std::cos(a), s = std::sin(a);
        const auto at = [&](float out, float side) {
            const float up = s * out + c * side; // leaning back at the top, so they show from above too
            return V{c * out - s * side, 13.4f - 0.36f * up, 28.6f + up * 0.93f};
        };
        m.part();
        m.face({at(5, 0), at(21, 0), at(21, 5), at(5, 5)}, kCream);
        m.part();
        m.tube({at(0, 0) + V{0, 0.3f, 0}, at(21.6f, 0) + V{0, 0.3f, 0}}, {0.6f, 0.4f}, kWood);
        for (const float t : {8.2f, 11.4f, 14.6f, 17.8f, 21.0f})
            m.ink({at(t, 0) + V{0, 0.2f, 0}, at(t, 5) + V{0, 0.2f, 0}}, 0.45f, 0);
        m.ink({at(5, 5) + V{0, 0.2f, 0}, at(21, 5) + V{0, 0.2f, 0}}, 0.45f, 0);
    }
}
// A granary: a long hall raised off the damp on stone feet, and two round bins with pointed roofs.
void cityGranary(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color), wall{Stuff::Plaster, 0xcdbb98}, sack{Stuff::Plaster, 0xa5854e};
    for (const float x : {-7.0f, 1.0f, 9.0f, 17.0f, 25.0f}) {
        m.part();
        m.box({x - 1.5f, 5.5f, 0}, {3, 3, 3}, kStone);
    }
    m.part();
    m.box({-9, -9, 3}, {37, 18, 1.4f}, kStone);
    m.at({9.5f, 0, 0});
    m.gable({-17, -8, 4.4f}, {34, 16, 11}, 9, 1.4f, wall, roof);
    for (const float x : {-12.5f, -6.5f, 6.5f, 12.5f}) hole(m, Front, 8, x, 11, 2, 2.6f, false); // vents
    hole(m, Front, 8, 0, 4.4f, 6, 7.6f, false, kDoor);
    hole(m, Right, 17, 0, 12, 3, 4, false);
    m.at({0, 0, 0});
    m.part(); // the ramp
    m.face({{6, 9, 4.4f}, {13, 9, 4.4f}, {13, 18, 0}, {6, 18, 0}}, kStone);
    for (const V at : {V{-22, -6, 0}, V{-17, 7, 0}}) {
        m.part();
        m.drum(at, 7.4f, 7.4f, 2, kStone, 22);
        roundTower(m, {at.x, at.y, 2}, 6.6f, 15, 9, wall, roof);
    }
    for (const V at : {V{17, 13, 0}, V{20.5f, 14, 0}, V{18.6f, 13.4f, 2.4f}, V{1, 14, 0}}) {
        m.part();
        m.drum(at, 1.9f, 1.3f, 2.8f, sack, 9);
    }
}

} // namespace

const std::vector<Stamp>& cityTrade() {
    static const Model::Finish kSimple{false, 0, 0.7f, 1, 0, 0.75f, 20};
    static const std::vector<Stamp> all = {
        {"citytownhouse", "Townhouse", 4, 0x8d4934, cityTownhouse, kSimple, nullptr},
        {"citycottage", "Cottage", 3, 0x89724a, cityCottage, kSimple, nullptr},
        {"citymanor", "Manor", 2, 0x566176, cityManor, kSimple, nullptr},
        {"cityshop", "Shop", 3, 0x835137, cityShop, kSimple, nullptr},
        {"cityinn", "Inn", 2, 0x764732, cityInn, kSimple, nullptr},
        {"citysmithy", "Smithy", 2, 0x535b65, citySmithy, kSimple, nullptr},
        {"citystall", "Market stall", 2, 0x8d4034, cityStall, kSimple, nullptr},
        {"citywarehouse", "Warehouse", 2, 0x694938, cityWarehouse, kSimple, nullptr},
        {"citygranary", "Granary", 1, 0x8a5a3c, cityGranary, kSimple, nullptr},
        {"cityguildhall", "Guildhall", 3, 0x4a5d71, cityGuildhall, kSimple, nullptr},
        {"citymill", "Mill", 2, 0x744734, cityMill, kSimple, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
