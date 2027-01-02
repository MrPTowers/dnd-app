// The sea's stamps (#261): their list, the lighthouses and the drowned towns.

#include "core/stamp_sea.h"

#include "core/stamp_parts.h"
#include "core/stamps.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f, kQuarter = kPi / 2;
constexpr Paint kLight{Stuff::Plain, 0xf6cf62}, kWhite{Stuff::Plaster, 0xe6dcc6};

// A rock that stands in the sea.
void islet(Model& m, float radius, float tall, std::uint32_t seed) {
    ground(
        m, radius + 10,
        [=](float x, float y) {
            const float d = std::hypot(x, y) + (paint::fbm(seed, x / 7, y / 7) - 0.5f) * 13;
            return std::min(tall + (paint::noise(seed + 1, x / 5, y / 5) - 0.5f) * 1.2f,
                            (radius - d) * 1.2f + (paint::fbm(seed + 2, x / 3, y / 3) - 0.5f) * 5);
        },
        [=](V a) {
            return a.z > tall * 0.86f && paint::fbm(seed + 3, a.x / 5, a.y / 5) > 0.42f ? Paint{Stuff::Leaf, 0x71803f}
                                                                                        : kRock;
        });
    for (int i = 0; i < 7; ++i) {
        const float a = -0.6f + 0.5f * static_cast<float>(i), r = radius * (0.98f + 0.2f * m.chance(i + 8));
        boulder(m, {r * std::cos(a), r * std::sin(a), -1}, 2.4f + 2 * m.chance(i + 18), i + static_cast<int>(seed));
    }
    ripples(m, {0, 0, 0}, radius * 1.2f, radius * 1.2f, 3);
}

void lighthouse(Model& m, std::uint32_t color, int variant) {
    const Paint red = mainOf(Stuff::Plaster, color), roof = mainOf(Stuff::Tiles, color);
    if (variant == 0) { // white and banded
        islet(m, 26, 9, 617);
        m.gable({-19, 1, 8}, {11, 9, 6}, 6, 0.8f, kWhite, roof); // the keeper's house
        opening(m, 0, 10, -13.5f, 8, 1.9f, 3.4f, true);
        opening(m, 1, -8, 5.5f, 10, 1.3f, 1.8f, false);
        const float r0 = 8.4f, r1 = 5.2f, tall = 46;
        for (int i = 0; i < 5; ++i) {
            const float a = static_cast<float>(i) / 5, b = static_cast<float>(i + 1) / 5;
            m.part();
            m.drum({3, -3, 8.5f + tall * a}, r0 + (r1 - r0) * a, r0 + (r1 - r0) * b, tall / 5, i % 2 ? red : kWhite, 24,
                   false);
        }
        const float top = 8.5f + tall;
        m.part();
        m.drum({3, -3, top - 1.6f}, r1, r1 * 1.55f, 1.6f, kStone, 24);
        m.part();
        m.drum({3, -3, top}, r1 * 1.55f, r1 * 1.55f, 0.9f, kStone, 24);
        for (int i = 0; i < 12; ++i) { // the railing
            const float a = 2 * kPi * static_cast<float>(i) / 12, b = a + 2 * kPi / 12, r = r1 * 1.48f;
            const V p{3 + r * std::cos(a), -3 + r * std::sin(a), top + 0.9f},
                q{3 + r * std::cos(b), -3 + r * std::sin(b), top + 0.9f};
            m.ink({p, p + V{0, 0, 2.6f}}, 0.45f, 0);
            m.ink({p + V{0, 0, 2.6f}, q + V{0, 0, 2.6f}}, 0.45f, 0);
        }
        m.part();
        m.drum({3, -3, top + 0.9f}, 3.6f, 3.6f, 6.6f, kLight, 10, false);
        for (int i = 0; i < 10; ++i) {
            const float a = 2 * kPi * static_cast<float>(i) / 10;
            const V p{3 + 3.7f * std::cos(a), -3 + 3.7f * std::sin(a), top + 0.9f};
            m.ink({p, p + V{0, 0, 6.6f}}, 0.4f, 0);
        }
        m.part();
        m.cone({3, -3, top + 7.4f}, 5, 5.6f, roof, 14);
        m.part();
        m.ball({3, -3, top + 13.4f}, {0.8f, 0.8f, 0.8f}, {Stuff::Plain, 0xd3a545});
        m.at({3, -3, 0}, -kPi / 4);
        opening(m, 0, 8.4f, 0, 8.5f, 3.6f, 6.4f, true);
        for (const float z : {27.0f, 42.0f}) opening(m, 0, 8.4f - z * 0.055f, 0, z, 1.7f, 3.2f, true);
        m.at({0, 0, 0});
        return;
    }
    // An old one of stone in three steps, with an open fire on top.
    islet(m, 25, 6, 640);
    m.part();
    m.box({-15, -15, 5}, {30, 30, 5}, kStone);
    m.part();
    m.block({-11, -11, 10}, {22, 22, 24}, 1.6f, kStone);
    m.part();
    m.box({-10.6f, -10.6f, 34}, {21.2f, 21.2f, 1.8f}, red);
    m.teeth({-10.6f, -10.6f, 34}, {21.2f, 21.2f, 1.8f}, 1.9f, 1.8f, kStone);
    m.part();
    m.drum({0, 0, 35}, 7.4f, 6.4f, 15, kStone, 8);
    m.part();
    m.drum({0, 0, 50}, 7.4f, 7.4f, 1.6f, red, 8);
    for (int i = 0; i < 6; ++i) {
        const float a = 2 * kPi * static_cast<float>(i) / 6 + 0.3f;
        m.part();
        m.drum({4.2f * std::cos(a), 4.2f * std::sin(a), 51.6f}, 0.8f, 0.8f, 7, kStone, 8);
    }
    m.part();
    m.ball({0, 0, 54.5f}, {2.4f, 2.4f, 3}, {Stuff::Plain, 0xe07c2c}, 0.3f);
    m.part();
    m.drum({0, 0, 58.4f}, 5.8f, 5.8f, 1.2f, kStone, 14);
    m.part();
    m.tube(bend({{0, 0, 59}, {0.8f, -0.6f, 63}, {0, 0, 68}}), {3, 2.8f, 0.1f}, {Stuff::Plain, 0xe07c2c});
    m.part();
    m.tube(bend({{1, 1, 59.4f}, {1.4f, 0.8f, 62}, {1, 1, 65}}), {1.8f, 1.4f, 0.1f}, kLight);
    opening(m, 0, 10.8f, 0, 10, 4.6f, 8, true);
    for (const float z : {21.0f, 27.0f})
        for (const float t : {-5.0f, 5.0f}) {
            opening(m, 0, 10.1f, t, z, 1.5f, 3.4f, true);
            opening(m, 1, 10.1f, t, z, 1.5f, 3.4f, true);
        }
    opening(m, 1, 10.6f, 0, 14, 1.8f, 4, true);
    for (int i = 0; i < 4; ++i) {
        m.part();
        m.box({-3.4f, 15.0f + 2.1f * static_cast<float>(i), 1}, {6.8f, 2.1f, 7.4f - 1.9f * static_cast<float>(i)},
              kStone);
    }
}

void drowned(Model& m, std::uint32_t color, int variant) {
    if (variant == 0) { // a town: its roofs and the church tower are left
        const Paint red = mainOf(Stuff::Tiles, color), weed{Stuff::Tiles, 0x6b7a63};
        struct Sunk {
            float x, y, turn, up;
            Paint top;
        };
        const Sunk all[] = {{-25, -14, 0, -6, red},          {-6, -30, kQuarter, -8, weed},
                            {17, -25, 0, -5.5f, red},        {29, -5, kQuarter, -7.5f, red},
                            {-29, 9, kQuarter, -8.5f, weed}, {-12, 24, 0, -7, red},
                            {10, 27, kQuarter, -9.5f, red},  {27, 17, 0, -9, weed}};
        int n = 0;
        for (const Sunk& h : all) {
            m.at({h.x, h.y, h.up}, h.turn);
            m.gable({-7, -5, 0}, {14, 10, 7}, 7, 0.9f, kPlaster, h.top);
            if (n % 3 != 1) {
                m.part();
                m.box({-3.8f, 0.6f, 7}, {1.8f, 1.8f, 9}, kStone);
            }
            m.at({0, 0, 0});
            ripples(m, {h.x, h.y, 0}, 9, 9, n % 2 ? 1 : 2);
            ++n;
        }
        // The church, leaning; its nave just breaks the water.
        m.gable({-1, -7, -9}, {21, 12, 12}, 9, 0.8f, kStone, weed);
        ripples(m, {10, -1, 0}, 15, 10, 2);
        const auto lean = [](V a) { return V{a.x - 5 - a.z * 0.09f, a.y - 1 + a.z * 0.05f, a.z}; };
        const auto tier = [&](float r0, float z0, float r1, float z1, Paint p) {
            m.part();
            for (int i = 0; i < 4; ++i) {
                const float sx[] = {-1, 1, 1, -1}, sy[] = {-1, -1, 1, 1};
                const int j = (i + 1) % 4;
                m.face({lean({r1 * sx[i], r1 * sy[i], z1}), lean({r1 * sx[j], r1 * sy[j], z1}),
                        lean({r0 * sx[j], r0 * sy[j], z0}), lean({r0 * sx[i], r0 * sy[i], z0})},
                       p);
            }
        };
        tier(6, -9, 5.6f, 19, kStone);
        tier(6.2f, 18, 6.2f, 19.6f, kStone);
        tier(6.8f, 19.4f, 0.1f, 42, red);
        for (const float t : {-1.8f, 1.8f}) {
            m.part();
            m.face({lean({t - 0.9f, 5.95f, 15}), lean({t + 0.9f, 5.95f, 15}), lean({t + 0.9f, 5.95f, 9.6f}),
                    lean({t - 0.9f, 5.95f, 9.6f})},
                   kDark);
            m.part();
            m.face({lean({5.95f, t - 0.9f, 15}), lean({5.95f, t + 0.9f, 15}), lean({5.95f, t + 0.9f, 9.6f}),
                    lean({5.95f, t - 0.9f, 9.6f})},
                   kDark);
        }
        const V tip = lean({0, 0, 42});
        m.ink({tip, tip + V{-0.4f, 0.2f, 6}}, 0.9f, 0);
        m.ink({tip + V{-2, 2, 4}, tip + V{1.6f, -1.6f, 4}}, 0.8f, 0);
        ripples(m, {-5, -1, 0}, 9, 9, 2);
        return;
    }
    // An old city: a dome, columns and a great broken statue's hand.
    const Paint tile = mainOf(Stuff::Tiles, color), pale{Stuff::Plaster, 0xc9bfa6};
    m.part();
    m.drum({-10, -12, -12}, 17, 17, 14, pale, 28);
    for (int i = 0; i < 12; ++i) {
        const float a = 2 * kPi * static_cast<float>(i) / 12;
        m.part();
        m.drum({-10 + 15 * std::cos(a), -12 + 15 * std::sin(a), 2}, 1.4f, 1.3f, 9, pale, 10);
    }
    m.part();
    m.drum({-10, -12, 11}, 17, 17, 2.4f, pale, 28);
    m.part();
    std::vector<Line> rows;
    for (int i = 0; i <= 10; ++i) {
        const float t = 1.57f * static_cast<float>(i) / 10;
        Line row;
        for (int j = 0; j <= 24; ++j) {
            const float a = 2 * kPi * static_cast<float>(j % 24) / 24;
            row.push_back(
                {-10 + 14 * std::cos(t) * std::cos(a), -12 + 14 * std::cos(t) * std::sin(a), 13.4f + 13 * std::sin(t)});
        }
        rows.push_back(row);
    }
    m.sheet(rows, tile);
    m.part();
    m.ball({-10, -12, 27.4f}, {1.5f, 1.5f, 1.8f}, {Stuff::Plain, 0xd3a545});
    ripples(m, {-10, -12, 0}, 19, 19, 2);
    // A row of columns that runs into the deep.
    const float tall[] = {17, 17, 17, 9, 13, 5};
    for (int i = 0; i < 6; ++i) {
        const V a{20.0f + 1.5f * static_cast<float>(i), -28.0f + 8.4f * static_cast<float>(i), -6};
        m.part();
        m.drum(a, 1.9f, 1.7f, tall[i] + 6 - 1.2f * static_cast<float>(i), pale, 14);
        ripples(m, {a.x, a.y, 0}, 3, 3, 1);
    }
    m.part();
    m.box({18, -30, 15.6f}, {5.4f, 20, 3}, pale);
    // Broken walls and roofs.
    wall(m, {-38, 26, -5}, {-19, 17, -5}, {9, 14, 11, 16, 8, 6}, 3, kStone);
    ripples(m, {-28, 22, 0}, 11, 8, 2);
    m.gable({-6, 18, -7}, {17, 12, 9}, 7, 0.9f, pale, tile);
    ripples(m, {3, 24, 0}, 12, 10, 2);
    // The hand of a statue, reaching out of the water.
    m.at({21, 17, 0}, 0, 1.7f);
    const auto limb = [&](const Line& l, const std::vector<float>& r) {
        m.part();
        m.tube(bend(l), r, {Stuff::Plaster, 0xc4bda4});
    };
    limb({{0, 0, -6}, {0, 0, 2}, {0.3f, -0.3f, 7}}, {2.6f, 2.1f, 3.3f});
    for (int i = 0; i < 4; ++i) {
        const float d = -2.5f + 1.67f * static_cast<float>(i);
        limb({{0.3f + d * 0.8f, -0.3f - d * 0.8f, 7},
              {d, -d, 11},
              {1.0f + d * 1.15f, 1.0f - d * 1.15f, 15.5f - std::fabs(d - 0.5f) * 0.8f}},
             {1.25f, 1.1f, 0.75f});
    }
    limb({{-1.8f, 1.8f, 5}, {-3.6f, 3.9f, 7.6f}, {-3.4f, 4.6f, 10.6f}}, {1.4f, 1.15f, 0.8f});
    m.at({0, 0, 0});
    ripples(m, {21, 17, 0}, 6, 6, 2);
}

} // namespace

const std::vector<Stamp>& seaThings() {
    static const std::vector<Stamp> all = {
        {"ship", "Sailing ship", 2, 0xbeb398, sailingShip, {false, 1.5f, 0, 1, 0}, nullptr},
        {"warship", "Warship", 2, 0x833a31, warship, {false, 1.5f, 0, 1, 0}, nullptr},
        {"rowboat", "Rowing boat", 2, 0x7e5c40, rowingBoat, {false, 0, 0, 0.62f, 2}, nullptr},
        {"shipwreck", "Shipwreck", 2, 0x695644, shipwreck, {false, 0, 0, 1, 14}, nullptr},
        {"whirlpool", "Whirlpool", 1, 0x345f76, nullptr, {}, whirlpool},
        {"storm", "Storm", 5, 0x505761, nullptr, {}, storm},
        {"lighthouse", "Lighthouse", 2, 0x8d4036, lighthouse, {false, 0, 0, 1, 3}, nullptr},
        {"drowned", "Drowned town", 2, 0x834937, drowned, {false, 0, 0, 1, 12}, nullptr},
        {"stripedboat", "Striped sail", 2, 0x9b493a, nullptr, {}, stripedBoat},
        {"ghostship", "Ghost ship", 2, 0x708d7c, nullptr, {}, ghostShip},
        {"rockwreck", "Wreck on rocks", 4, 0x69503e, nullptr, {}, wreckOnRocks},
        {"searocks", "Sea rocks", 8, 0x54585c, nullptr, {}, seaRocks},
        {"iceberg", "Iceberg", 3, 0xa6bec5, nullptr, {}, iceberg},
        {"palewhirlpool", "Pale whirlpool", 2, 0x9badaf, nullptr, {}, paleWhirlpool},
        {"fogbank", "Fog bank", 4, 0xb4bdc0, nullptr, {}, fogBank},
    };
    return all;
}

} // namespace dnd::stamps
