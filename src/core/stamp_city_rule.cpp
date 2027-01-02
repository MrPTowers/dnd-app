// Faith and rule for city maps (#263): temples, graveyards, town halls, keeps, prisons and places to learn.

#include "core/stamp_city_parts.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;

void steps(Model& m, float x, float y, float front) { // around a building, `front` more at its door
    for (int i = 0; i < 2; ++i) {
        m.part();
        const float in = 1.4f * static_cast<float>(i);
        m.box({-x + in, -y + in, static_cast<float>(i)}, {2 * (x - in), 2 * (y - in) + front, 1}, kStone);
    }
}

void dome(Model& m, V foot, float r, float tall, Paint p) {
    std::vector<Line> rows;
    for (int i = 0; i <= 8; ++i) {
        const float a = kPi / 2 * static_cast<float>(i) / 8;
        Line row;
        for (int j = 0; j <= 24; ++j) {
            const float b = kPi / 12 * static_cast<float>(j % 24), out = std::max(0.02f, r * std::sin(a));
            row.push_back({foot.x + out * std::cos(b), foot.y + out * std::sin(b), foot.z + tall * std::cos(a)});
        }
        rows.push_back(std::move(row));
    }
    m.part();
    m.sheet(rows, p);
}

// A gable on columns before a front wall at y = `wall`.
void portico(Model& m, float half, float wall, float z, float tall, int columns, Paint roof) {
    for (int i = 0; i < columns; ++i) {
        const float x = -half + 1 + (2 * half - 2) * static_cast<float>(i) / static_cast<float>(columns - 1);
        m.part();
        m.drum({x, wall + 6, z}, 1.2f, 1, tall, {Stuff::Stone, 0xcabb9f}, 12);
    }
    m.part();
    m.box({-half - 1.4f, wall, 0}, {2 * half + 2.8f, 9, z}, kStone);
    m.at({0, wall + 3.6f, 0}, kPi / 2);
    m.gable({-3.6f, -half - 0.6f, z + tall}, {7.8f, 2 * half + 1.2f, 1.4f}, half * 0.5f, 0.8f, kStone, roof);
    m.at({0, 0, 0});
}

void clockFace(Model& m, float y, float z, float r) {
    m.part();
    Line face;
    for (int i = 0; i < 16; ++i) {
        const float a = kPi / 8 * static_cast<float>(i);
        face.push_back({r * std::cos(a), y, z + r * std::sin(a)});
    }
    m.face(face, kCream);
    m.ink({{0, y + 0.2f, z + r * 0.7f}, {0, y + 0.2f, z}, {r * 0.5f, y + 0.2f, z - r * 0.2f}}, 0.5f, 0);
}

void gravestone(Model& m, float x, float y, int kind, Paint p) {
    m.part();
    if (kind == 1) { // a cross
        m.box({x - 0.5f, y, 0}, {1, 0.9f, 4.4f}, p);
        m.box({x - 1.5f, y, 2.4f}, {3, 0.9f, 1}, p);
        return;
    }
    if (kind == 2) { // lying down
        m.box({x - 1.2f, y - 1.8f, 0}, {2.4f, 4, 0.8f}, p);
        return;
    }
    m.box({x - 1.2f, y, 0}, {2.4f, 0.9f, 2.4f}, p);
    m.block({x - 1.2f, y, 2.4f}, {2.4f, 0.9f, 0.9f}, 0.42f, p);
}

// A low wall around a yard, open at the front between -gate and gate.
void yardWall(Model& m, float x, float y0, float y1, float tall, float gate, Paint p) {
    wall(m, {-x, y0, 0}, {x, y0, 0}, {tall}, 1.4f, p);
    for (const float s : {-1.0f, 1.0f}) {
        wall(m, {s * x, y0, 0}, {s * x, y1, 0}, {tall}, 1.4f, p);
        wall(m, {s * x, y1, 0}, {s * gate, y1, 0}, {tall}, 1.4f, p);
        m.part();
        m.box({s * gate - 1.2f, y1 - 1.2f, 0}, {2.4f, 2.4f, tall + 2.4f}, p);
    }
}

// A small temple of the sun: a wide gable with a sun on it, and a dome over the altar.
void sunTemple(Model& m, Paint roof) {
    const Paint gilt{Stuff::Plain, 0xd9ae4c};
    steps(m, 15, 25, 3);
    m.at({0, 0, 0}, kPi / 2); // now x runs to the front
    for (const float side : {-1.0f, 1.0f})
        for (int i = 0; i < 4; ++i) {
            const float x = -12 + 9 * static_cast<float>(i);
            m.part();
            m.box({x - 1, side > 0 ? 11.0f : -13.0f, 2}, {2, 2, 12}, kStone);
            hole(m, side > 0 ? Front : Back, 11, x + 4.5f, 6, 2.6f, 7, true);
        }
    m.gable({-14, -11, 2}, {36, 22, 15}, 13, 1.4f, kStone, roof);
    m.at({0, 0, 0});
    m.part();
    m.drum({0, -14, 2}, 11.6f, 11.6f, 19, kStone, 24, false);
    m.part();
    m.drum({0, -14, 21}, 12.4f, 12.4f, 1.6f, kStone, 24);
    dome(m, {0, -14, 22.6f}, 11.6f, 10.5f, roof);
    m.ink({{0, -14, 33}, {0, -14, 38}}, 0.8f, 0);
    hole(m, Front, 22, 0, 2, 6.4f, 10, true, kDoor);
    for (const float x : {-7.4f, 7.4f}) hole(m, Front, 22, x, 5, 2.2f, 6.4f, true);
    const float y = 22.3f, z = 19.6f; // the sun, with its rays
    for (int i = 0; i < 12; ++i) {
        const float a = kPi / 6 * static_cast<float>(i), r = i % 2 ? 4.8f : 6;
        const auto at = [&](float turn, float far) {
            return V{far * std::cos(a + turn), y, z + far * std::sin(a + turn)};
        };
        m.part();
        m.face({at(-0.2f, 3), at(0, r), at(0.2f, 3)}, gilt);
    }
    m.part();
    Line face;
    for (int i = 0; i < 20; ++i) {
        const float a = kPi / 10 * static_cast<float>(i);
        face.push_back({3.2f * std::cos(a), y + 0.2f, z + 3.2f * std::sin(a)});
    }
    m.face(face, gilt);
}

void cityTemple(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    if (variant == 2) return sunTemple(m, roof);
    if (variant == 1) { // a dome over a square, with columns before the door
        steps(m, 20, 20, 0);
        m.part();
        m.box({-17, -17, 2}, {34, 34, 15}, kStone);
        m.part();
        m.box({-18, -18, 17}, {36, 36, 1.6f}, kStone);
        m.part();
        m.drum({0, 0, 18.6f}, 13, 13, 7, kStone, 24, false);
        for (int i = 0; i < 8; ++i) {
            m.at({0, 0, 0}, kPi / 4 * static_cast<float>(i));
            hole(m, Front, 12.9f, 0, 20, 2.4f, 4.2f, true);
        }
        m.at({0, 0, 0});
        dome(m, {0, 0, 25.6f}, 13.8f, 12, roof);
        m.part();
        m.drum({0, 0, 37}, 2, 2, 3.4f, kStone, 12);
        m.part();
        m.cone({0, 0, 40.4f}, 2.6f, 4, roof, 12);
        for (const float x : {-10.0f, 10.0f})
            for (const Side q : {Front, Right, Back, Left}) hole(m, q, 17, x, 6, 3, 7, true);
        hole(m, Front, 17, 0, 2, 6, 10, true, kDoor);
        portico(m, 9, 17, 2, 13, 4, roof);
        return;
    }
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

void cityShrine(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color), statue{Stuff::Stone, 0xd6cbb4};
    if (variant == 0) { // an open one, with a statue inside
        steps(m, 8, 8, 0);
        for (const float x : {-5.0f, 5.0f})
            for (const float y : {-5.0f, 5.0f}) {
                m.part();
                m.drum({x, y, 2}, 1.1f, 1, 9, kStone, 12);
            }
        m.part();
        m.box({-1.6f, -1.6f, 2}, {3.2f, 3.2f, 2}, kStone);
        m.part();
        m.drum({0, 0, 4}, 1.3f, 0.8f, 4, statue, 12);
        m.ball({0, 0, 8.6f}, {0.9f, 0.9f, 1}, statue);
        m.part();
        m.box({-6.4f, -6.4f, 11}, {12.8f, 12.8f, 1}, kStone);
        hip(m, 6, 6, 12.6f, 6.6f, roof);
        return;
    }
    // A round one by the road.
    m.part();
    m.drum({0, 0, 0}, 8, 8, 1.2f, kStone, 20);
    m.part();
    m.drum({0, 0, 1.2f}, 5.4f, 5.2f, 9, kPlaster, 20, false);
    m.part();
    m.cone({0, 0, 10.2f}, 6.8f, 8.4f, roof, 16);
    m.ink({{0, 0, 18.4f}, {0, 0, 21}}, 0.6f, 0);
    hole(m, Front, 5.4f, 0, 1.2f, 3.8f, 6.4f, true, kDark);
    for (const float x : {-3.0f, 3.0f}) { // offerings
        m.part();
        m.ball({x, 7.6f, 1.8f}, {0.9f, 0.9f, 0.8f}, {Stuff::Plain, x < 0 ? 0xc45a44U : 0xd9a23aU}, 0.2f);
    }
}

void cityGraveyard(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    const float x = 19, back = -14, front = 14;
    yardWall(m, x, back, front, 3, 3.6f, stone);
    for (int row = 0; row < 3; ++row)
        for (int i = 0; i < 6; ++i) {
            const float gx = -15 + 6 * static_cast<float>(i), gy = -9 + 8 * static_cast<float>(row);
            const int n = row * 6 + i;
            if (variant == 1 && gx > -4 && gx < 10 && row < 2) continue; // the tomb stands there
            if (variant == 0 && i == 5 && row == 0) continue;            // and here a tree
            if (m.chance(n + 20) < 0.12f) continue;
            gravestone(m, gx + 1.2f * m.chance(n), gy + 1.2f * m.chance(n + 50),
                       static_cast<int>(m.chance(n + 90) * 2.99f), stone);
        }
    if (variant == 0) {
        m.part(); // a bare old tree
        const Paint bark{Stuff::Wood, 0x6d5844};
        m.tube(bend({{14, -9, 0}, {14.4f, -9, 6}, {13.4f, -9, 11}}), {1.7f, 1.1f, 0.6f}, bark);
        for (const V tip : {V{8.6f, -10, 15}, V{18.6f, -7.6f, 15}, V{14.6f, -13, 17}, V{11.4f, -5, 14}})
            m.tube(bend({{14, -9, 7.6f}, {(14 + tip.x) / 2 + 0.6f, (tip.y - 9) / 2, 11}, tip}), {0.9f, 0.6f, 0.3f},
                   bark);
        return;
    }
    m.at({3, -5, 0}, kPi / 2);
    m.gable({-6, -5, 0}, {12, 10, 8}, 5, 0.9f, kStone, stone);
    m.at({3, -5, 0});
    hole(m, Front, 6, 0, 0, 3.6f, 5.6f, true, kDark);
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        m.drum({s * 3.4f, 7, 0}, 0.9f, 0.8f, 7, kStone, 12);
    }
    m.at({0, 0, 0});
}

void cityTownHall(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    const auto windows = [&m](float half, float off, float z, std::initializer_list<float> at) {
        for (const float t : at)
            for (const Side s : {Front, Back}) hole(m, s, off, half * t, z, 2.6f, 5, true);
    };
    if (variant == 0) { // a clock tower over the door
        m.part();
        m.box({-20, -11, 0}, {40, 22, 19}, kPlaster);
        m.part();
        m.box({-20.6f, -11.6f, 9.4f}, {41.2f, 23.2f, 1}, kStone);
        hip(m, 20, 11, 19.6f, 11, roof);
        windows(20, 11, 2.4f, {-0.75f, -0.42f, 0.42f, 0.75f});
        windows(20, 11, 12, {-0.75f, -0.42f, 0.42f, 0.75f});
        for (const float y : {-5.0f, 5.0f})
            for (const Side s : {Right, Left}) hole(m, s, 20, y, 12, 2.6f, 5, true);
        m.part();
        m.box({-5, 5, 0}, {10, 10, 34}, kStone);
        m.part();
        m.box({-5.7f, 4.3f, 34}, {11.4f, 11.4f, 1.4f}, kStone);
        m.at({0, 10, 0});
        hip(m, 4.8f, 4.8f, 36.4f, 13, roof);
        hole(m, Front, 5, 0, 0, 4.6f, 7.6f, true, kDoor);
        clockFace(m, 5.2f, 28, 3.2f);
        for (const Side s : {Right, Left, Back}) hole(m, s, 5, 0, 26, 2.6f, 5, true);
        m.ink({{0, 0, 49}, {0, 0, 53}}, 0.7f, 0);
        m.at({0, 0, 0});
        return;
    }
    // Columns before a stone hall, with a wing at each end.
    m.part();
    m.box({-22, -9, 0}, {44, 17, 15}, kStone);
    hip(m, 22, 8.5f, 15.6f, 8, roof);
    for (const float x : {-20.0f, 20.0f}) {
        m.at({x, 0, 0});
        m.part();
        m.box({-6.5f, -11, 0}, {13, 23, 18}, kStone);
        m.at({x, 0.5f, 0}, kPi / 2);
        hip(m, 11.5f, 6.5f, 18.6f, 8, roof);
        m.at({x, 0, 0});
        for (const float z : {2.4f, 10.4f}) {
            hole(m, Front, 12, 0, z, 3.4f, 5, true);
            for (const float y : {-5.0f, 5.0f}) hole(m, x < 0 ? Left : Right, 6.5f, y, z, 2.6f, 5, true);
        }
        m.at({0, 0, 0});
    }
    windows(20, 8, 3, {-0.42f, 0.42f});
    hole(m, Front, 8, 0, 2, 5, 8, true, kDoor);
    portico(m, 9, 8, 2, 12, 4, roof);
}

void cityKeep(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color), flagCloth{Stuff::Cloth, 0x9c3a2b};
    if (variant == 0) { // square, with a turret at each corner
        m.part();
        m.block({-14, -14, 0}, {28, 28, 34}, 0.8f, stone);
        m.teeth({-13.2f, -13.2f, 0}, {26.4f, 26.4f, 34}, 2.8f, 2.8f, stone);
        for (const float x : {-13.0f, 13.0f})
            for (const float y : {-13.0f, 13.0f}) {
                m.part();
                m.drum({x, y, 0}, 5.2f, 4.6f, 38, stone, 16, false);
                m.part();
                m.drum({x, y, 38}, 5.6f, 5.6f, 2, stone, 16);
                m.ringTeeth({x, y, 40}, 5.6f, 6, 2.6f, stone);
            }
        hole(m, Front, 13.9f, 0, 0, 5.4f, 9, true, kDoor);
        for (const Side s : {Front, Right, Back, Left}) {
            for (const float t : {-4.4f, 4.4f}) hole(m, s, 13.5f, t, 20, 2.2f, 5, true);
            if (s != Front) hole(m, s, 13.8f, 0, 9, 2, 4.4f, true);
        }
        flag(m, {0, 0, 34}, 13, flagCloth);
        return;
    }
    // Round, inside a wall of its own.
    const float r = 21;
    for (int i = 0; i < 8; ++i) {
        const auto at = [r](int k) {
            const float a = kPi / 4 * static_cast<float>(k) + kPi / 8;
            return V{r * std::cos(a), r * std::sin(a), 0};
        };
        if (i != 1) battlements(m, at(i), at(i + 1), 9, 3, stone);
        m.part();
        const V c = at(i);
        m.drum({c.x, c.y, 0}, 3.4f, 3.1f, 12, stone, 14);
    }
    m.part(); // the gate
    m.box({-8, r * 0.924f - 4.4f, 0}, {16, 8.8f, 12}, stone);
    m.teeth({-8, r * 0.924f - 4.4f, 0}, {16, 8.8f, 12}, 2.8f, 2.4f, stone);
    hole(m, Front, r * 0.924f + 4.4f, 0, 0, 5, 7.6f, true, kDoor);
    m.part();
    m.drum({0, -2, 0}, 11.4f, 10, 33, stone, 24, false);
    m.part();
    m.drum({0, -2, 33}, 11.2f, 11.2f, 2.4f, stone, 24);
    m.ringTeeth({0, -2, 35.4f}, 11.2f, 10, 3, stone);
    m.at({0, -2, 0});
    for (const Side s : {Front, Right, Back, Left}) hole(m, s, 10.5f, 0, 21, 2.2f, 5, true);
    flag(m, {0, 0, 35}, 13, flagCloth);
    m.at({0, 0, 0});
}

void dummy(Model& m, float x, float y) { // of straw, to practice on
    m.part();
    m.drum({x, y, 0}, 0.8f, 0.8f, 2.4f, kWood, 10);
    m.part();
    m.drum({x, y, 2.2f}, 1.5f, 1.2f, 3, kThatch, 12);
    m.ball({x, y, 6}, {1.1f, 1.1f, 1.1f}, kThatch, 0.1f);
}

void cityBarracks(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    const auto hall = [&](V at, float turn, float len) { // long and low, its doors to its own front
        m.at(at, turn);
        m.gable({-len / 2, -6.5f, 0}, {len, 13, 9}, 7.5f, 1.3f, kStone, roof);
        const int n = static_cast<int>(len / 7);
        for (int i = 0; i < n; ++i) {
            const float x = -len / 2 + len * (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
            hole(m, Front, 6.5f, x, i % 3 == 1 ? 0 : 3.6f, i % 3 == 1 ? 3 : 2.2f, i % 3 == 1 ? 5.6f : 3, i % 3 == 1,
                 i % 3 == 1 ? kDoor : kGlass);
            hole(m, Back, 6.5f, x, 3.6f, 2.2f, 3, false);
        }
        for (const Side s : {Right, Left}) hole(m, s, len / 2, 0, 8, 2.2f, 3.4f, true);
        m.at({0, 0, 0});
    };
    if (variant == 0) {
        hall({0, -6, 0}, 0, 40);
        for (const float x : {-12.0f, -5.0f, 2.0f}) dummy(m, x, 9);
        m.part(); // shields on a rack
        m.box({8, 7.6f, 0}, {11, 1.4f, 4.4f}, kWood);
        for (int i = 0; i < 3; ++i) {
            m.part();
            const float x = 10 + 3.6f * static_cast<float>(i);
            m.ball({x, 9.2f, 2.6f}, {1.5f, 0.4f, 1.5f}, {Stuff::Plain, i == 1 ? 0xc9b98aU : 0x9c3a2bU});
        }
        return;
    }
    hall({0, -14, 0}, 0, 42); // around a yard with a gate
    hall({-14.5f, 3, 0}, -kPi / 2, 22);
    hall({14.5f, 3, 0}, kPi / 2, 22);
    for (const float s : {-1.0f, 1.0f}) {
        wall(m, {s * 21, 15, 0}, {s * 4, 15, 0}, {6}, 1.6f, kStone);
        m.part();
        m.box({s * 4 - 1.8f, 13.2f, 0}, {3.6f, 3.6f, 9.4f}, kStone);
    }
    for (const float x : {-3.0f, 3.0f}) dummy(m, x, 2);
}

void bars(Model& m, Side s, float off, float at, float z) { // a small window with bars
    hole(m, s, off, at, z, 2.6f, 2.4f, false, kDark);
    const bool side = s == Right || s == Left, far = s == Back || s == Left;
    const float d = (far ? -1.0f : 1.0f) * (off + 0.3f);
    for (const float t : {-0.5f, 0.5f}) {
        const float a = at + t;
        m.ink({side ? V{d, a, z} : V{a, d, z}, side ? V{d, a, z + 2.4f} : V{a, d, z + 2.4f}}, 0.35f, 0, 0x8d8a84);
    }
}

void cityPrison(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    if (variant == 0) { // a heavy block with a flat roof
        m.part();
        m.block({-17, -12, 0}, {34, 24, 19}, 1, stone);
        m.teeth({-16, -11, 0}, {32, 22, 19}, 2.8f, 2.4f, stone);
        for (const float x : {-15.6f, 15.6f})
            for (const float y : {-10.6f, 10.6f}) {
                m.part();
                m.block({x - 3, y - 3, 0}, {6, 6, 23}, 0.5f, stone);
            }
        for (const float z : {6.6f, 13.0f}) {
            for (const float t : {-8.6f, 8.6f})
                for (const Side s : {Front, Back}) bars(m, s, 11.8f, t, z);
            for (const Side s : {Front, Back})
                if (z > 7 || s == Back) bars(m, s, 11.8f, 0, z);
            for (const float t : {-4.0f, 4.0f})
                for (const Side s : {Right, Left}) bars(m, s, 16.8f, t, z);
        }
        hole(m, Front, 12, 0, 0, 4.6f, 7, true, {Stuff::Wood, 0x4a3524});
        m.part();
        m.box({-3, -3, 19}, {6, 6, 0.6f}, kIron); // a grate over the yard
        return;
    }
    // A round tower with a guardhouse.
    m.at({-5, -2, 0});
    m.part();
    m.drum({0, 0, 0}, 11, 9.6f, 27, stone, 24, false);
    m.part();
    m.drum({0, 0, 27}, 10.6f, 10.6f, 2, stone, 24);
    m.ringTeeth({0, 0, 29}, 10.6f, 10, 2.8f, stone);
    for (const float z : {9.0f, 19.0f})
        for (const Side s : {Front, Right, Back, Left}) bars(m, s, z < 10 ? 10.7f : 10.2f, 0, z);
    body(m, {12, 3, 0}, {14, 14, 8, 6.5f, false, 0, kStone}, {Stuff::Tiles, 0x5f6a78});
    m.at({0, 0, 0});
}

void cityLibrary(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    m.part();
    m.box({-19, -10, 0}, {38, 20, 17}, kStone);
    m.part();
    m.box({-19.7f, -10.7f, 15.6f}, {39.4f, 21.4f, 1.4f}, kStone);
    hip(m, 19, 10, 17.8f, 9, roof);
    m.part(); // the reading room's dome
    m.drum({0, 0, 18}, 8, 8, 9.6f, kPlaster, 24, false);
    for (int i = 0; i < 8; ++i) {
        m.at({0, 0, 0}, kPi / 4 * static_cast<float>(i));
        hole(m, Front, 7.9f, 0, 23.4f, 2, 3.2f, true);
    }
    m.at({0, 0, 0});
    dome(m, {0, 0, 27.6f}, 8.8f, 7.6f, {Stuff::Plain, 0x7fa08c});
    for (const float t : {-15.0f, -9.6f, 9.6f, 15.0f}) hole(m, Front, 10, t, 3, 3, 10, true);
    for (const float t : {-14.0f, -7.0f, 0.0f, 7.0f, 14.0f}) hole(m, Back, 10, t, 3, 3, 10, true);
    for (const float t : {-4.4f, 4.4f})
        for (const Side s : {Right, Left}) hole(m, s, 19, t, 3, 3, 10, true);
    hole(m, Front, 10, 0, 1.4f, 4.4f, 7.6f, true, kDoor);
    portico(m, 6.4f, 10, 1.4f, 11, 4, roof);
}

void citySchool(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    const float top = body(m, {0, -7, 0}, {34, 14, 9, 8.5f, false, 7, kStone, false}, roof);
    m.at({0, -7, 0});
    for (const float t : {-13.0f, -8.0f, 8.0f, 13.0f}) hole(m, Front, 7, t, 3, 2.6f, 3.6f, false);
    hole(m, Front, 7, 0, 0, 4, 6.4f, true, kDoor);
    // A little tower for the bell.
    m.part();
    m.box({-2.6f, -2.6f, top - 3}, {5.2f, 5.2f, 7.4f}, kPlaster);
    for (const Side s : {Front, Right, Back, Left}) hole(m, s, 2.6f, 0, top + 0.2f, 2.4f, 3.4f, true);
    hip(m, 2.6f, 2.6f, top + 5, 6.6f, roof);
    m.at({0, 0, 0});
    yardWall(m, 17, 1, 15, 3, 3.4f, kStone);
    tree(m, 11, 8, 13);
}
// A palace: a tall middle with a spire, lower wings that come forward around a court, and a tower at every end.
void cityPalace(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color), pale{Stuff::Plaster, 0xe0dbcf}, trim{Stuff::Plaster, 0xc9c2b4};
    const auto hall = [&](V from, V size, float tall) { // with its windows left to the caller
        m.part();
        m.box(from, size, pale);
        m.part();
        m.box({from.x - 0.8f, from.y - 0.8f, size.z}, {size.x + 1.6f, size.y + 1.6f, 1.2f}, trim);
        m.at({from.x + size.x / 2, from.y + size.y / 2, 0});
        hip(m, size.x / 2 + 0.8f, size.y / 2 + 0.8f, size.z + 1.2f, tall, roof);
        m.at({0, 0, 0});
    };
    hall({-34, -14, 0}, {68, 18, 17}, 8);
    hall({-15, -17, 0}, {30, 24, 25}, 11);
    for (const float x : {-27.0f, -20.5f, 20.5f, 27.0f})
        for (const float z : {3.0f, 10.0f}) {
            hole(m, Front, 4, x, z, 2.4f, 4.6f, true);
            hole(m, Back, 14, -x, z, 2.4f, 4.6f, true);
        }
    for (const float x : {-10.0f, 10.0f}) hole(m, Front, 7, x, 4, 2.6f, 6, true);
    for (const float x : {-10.0f, -5.0f, 0.0f, 5.0f, 10.0f}) hole(m, Front, 7, x, 16, 2.4f, 5, true);
    for (const float side : {-1.0f, 1.0f}) { // the wings
        hall({side > 0 ? 24.0f : -36.0f, -2, 0}, {12, 24, 13}, 7);
        for (const float y : {3.0f, 9.0f, 15.0f}) {
            hole(m, Right, side > 0 ? 36.0f : -24.0f, -y, 4, 2.2f, 5, true);
            hole(m, Left, side > 0 ? -24.0f : 36.0f, y, 4, 2.2f, 5, true);
        }
        hole(m, Front, 22, side * 30, 3, 3, 6, true);
        roundTower(m, {side * 37, -13, 0}, 5, 24, 15, pale, roof);
        roundTower(m, {side * 30, 24, 0}, 4, 17, 12, pale, roof);
    }
    roundTower(m, {0, -6, 32}, 4.4f, 11, 15, pale, roof);
    hole(m, Front, 7, 0, 2, 6, 9, true, kDoor);
    steps(m, 9, 9, 3);
    portico(m, 9, 7, 2, 11, 4, roof);
    for (const float x : {-15.0f, 15.0f}) { // the court's hedges
        m.part();
        m.box({x - 4, 12, 0}, {8, 9, 1.8f}, kLeaf);
    }
}

// A bath house: an open court with a warm pool between columns, a hall behind it and a round one with a dome.
void cityBaths(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    m.part();
    m.box({-24, -15, 0}, {48, 34, 1.4f}, kStone);
    m.at({0, -9, 0});
    m.gable({-23, -5.5f, 1.4f}, {46, 11, 10}, 7, 1, kPlaster, roof);
    m.at({0, 0, 0});
    for (const float x : {-4.0f, 4.0f, 12.0f, 19.0f}) hole(m, Front, -3.4f, x, 3, 3, 6, true, x < 5 ? kDark : kGlass);
    m.part(); // the pool
    m.box({-7, 1, 1.4f}, {28, 14, 1}, kStone);
    m.part();
    m.face({{-5, 3, 2.5f}, {19, 3, 2.5f}, {19, 13, 2.5f}, {-5, 13, 2.5f}}, kWater);
    for (int i = 0; i < 4; ++i) {
        const float x = -1 + 5.6f * static_cast<float>(i), y = 5 + 2.6f * static_cast<float>(i % 3);
        m.ink({{x - 2, y, 2.7f}, {x, y + 0.5f, 2.7f}, {x + 2, y, 2.7f}}, 0.5f, 0.8f, 0xd4eaec);
    }
    for (int i = 0; i < 5; ++i) {
        m.part();
        m.drum({-7 + 7 * static_cast<float>(i), 17, 1.4f}, 1, 0.9f, 7, kStone, 10);
    }
    m.part();
    m.box({-8.4f, 15.8f, 8.4f}, {30.8f, 2.4f, 1.4f}, kStone);
    m.part(); // the round hall
    m.drum({-15, 8, 1.4f}, 8, 8, 9, kPlaster, 24, false);
    m.part();
    m.drum({-15, 8, 10.4f}, 8.6f, 8.6f, 1.2f, kStone, 24);
    dome(m, {-15, 8, 11.6f}, 8.2f, 6.6f, roof);
    m.at({-15, 8, 0});
    hole(m, Front, 7.9f, 0, 1.4f, 3.6f, 6, true, kDoor);
    for (const Side s : {Right, Left}) hole(m, s, 7.9f, 0, 4, 2, 4, true);
    m.at({0, 0, 0});
    for (int i = 0; i < 3; ++i) { // steam
        const float x = 1 + 6 * static_cast<float>(i);
        Line curl;
        for (int k = 0; k <= 10; ++k) {
            const float q = static_cast<float>(k) / 10;
            curl.push_back({x + 1.5f * std::sin(q * 6 + static_cast<float>(i)), 8, 3.5f + 10 * q});
        }
        m.ink(curl, 1.1f, 0.9f, 0xe9eeea);
    }
}

} // namespace

const std::vector<Stamp>& cityRule() {
    static const Model::Finish kSimple{false, 0, 0.7f, 1, 0, 0.75f, 20};
    static const std::vector<Stamp> all = {
        {"citytemple", "Temple", 3, 0x4a5d71, cityTemple, kSimple, nullptr},
        {"cityshrine", "Shrine", 2, 0x765238, cityShrine, kSimple, nullptr},
        {"citygraveyard", "Graveyard", 2, 0x89847c, cityGraveyard, kSimple, nullptr},
        {"citytownhall", "Town hall", 2, 0x4a5d71, cityTownHall, kSimple, nullptr},
        {"citykeep", "Keep", 2, 0x8e8578, cityKeep, kSimple, nullptr},
        {"citybarracks", "Barracks", 2, 0x744734, cityBarracks, kSimple, nullptr},
        {"cityprison", "Prison", 2, 0x706a64, cityPrison, kSimple, nullptr},
        {"citylibrary", "Library", 1, 0x535b65, cityLibrary, kSimple, nullptr},
        {"cityschool", "School", 1, 0x835137, citySchool, kSimple, nullptr},
        {"citypalace", "Palace", 1, 0x66788c, cityPalace, kSimple, nullptr},
        {"citybaths", "Bath house", 1, 0x8d5a44, cityBaths, kSimple, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
