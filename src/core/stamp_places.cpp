// The places among the stamps (#261), as models.

#include "core/stamp_city_lights.h"
#include "core/stamp_landmarks.h"
#include "core/stamp_parts.h"
#include "core/stamp_ranges.h"
#include "core/stamps.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f, kQuarter = kPi / 2;

// A windmill, its sails to the left.
void windmill(Model& m, float x, float y, float h, Paint cap) {
    m.part();
    m.drum({x, y, 0}, h * 0.27f, h * 0.17f, h * 0.7f, kPlaster, 8);
    m.part();
    m.cone({x, y, h * 0.7f}, h * 0.23f, h * 0.26f, cap, 8);
    opening(m, 0, y + h * 0.245f, x, 0, h * 0.11f, h * 0.2f, true);
    const V hub{x, y + h * 0.31f, h * 0.72f};
    m.part();
    m.tube({hub - V{0, h * 0.18f, 0}, hub + V{0, 0.5f, 0}}, {0.7f}, kWood);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.55f + kQuarter * static_cast<float>(i);
        const V d{std::cos(a), 0, std::sin(a)}, side{-d.z, 0, d.x};
        m.part();
        const V in = hub + d * (h * 0.07f), out = hub + d * (h * 0.52f), w = side * (h * 0.11f);
        m.face({in, out, out + w, in + w}, {Stuff::Cloth, 0xd8c9a2});
        m.ink({hub, out}, 1.1f, 0);
        for (const float t : {0.3f, 0.55f, 0.8f}) m.ink({in + (out - in) * t, in + (out - in) * t + w}, 0.3f, 0);
        m.ink({in + w * 0.5f, out + w * 0.5f}, 0.3f, 0);
    }
}

void well(Model& m, float x, float y) {
    m.part();
    m.drum({x, y, 0}, 2.2f, 2.2f, 1.9f, kStone, 14);
    m.part();
    m.drum({x, y, 1.92f}, 1.5f, 1.5f, 0.05f, kDark, 14);
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        m.tube({{x + 1.9f * s, y, 0}, {x + 1.9f * s, y, 4.6f}}, {0.35f}, kWood);
    }
    m.part();
    m.face({{x - 2.8f, y, 6.2f}, {x + 2.8f, y, 6.2f}, {x + 2.8f, y + 2, 4.4f}, {x - 2.8f, y + 2, 4.4f}}, kBrown);
    m.face({{x - 2.8f, y, 6.2f}, {x + 2.8f, y, 6.2f}, {x + 2.8f, y - 2, 4.4f}, {x - 2.8f, y - 2, 4.4f}}, kBrown);
}

// Rows of a crop.
void field(Model& m, float x, float y, float w, float d) {
    const auto n = static_cast<int>(d / 2.2f);
    for (int i = 0; i < n; ++i) {
        m.part();
        const float v = y + 2.2f * static_cast<float>(i);
        m.tube({{x, v, 0.2f}, {x + w * 0.5f, v + 0.2f, 0.35f}, {x + w, v, 0.2f}}, {1.0f}, {Stuff::Thatch, 0xb59a45},
               0.9f);
    }
}

// A chapel or church: nave along x, square tower at its far end.
void church(Model& m, float x, float y, float size, Paint roof, float spire) {
    const float k = size;
    m.at({x, y, 0}, 0, k);
    m.gable({-4, -7, 0}, {20, 12, 12}, 9, 0.8f, kStone, roof);
    for (const float t : {1.0f, 6.0f, 11.0f}) opening(m, 0, 5, t, 4, 1.7f, 6, true);
    opening(m, 1, 16, -1, 0, 3.2f, 6, true);
    m.part();
    m.block({-13, -7, 0}, {11, 11, 27}, 0.5f, kStone);
    m.part();
    m.box({-13.2f, -7.2f, 26}, {11.4f, 11.4f, 1.6f}, kStone);
    for (const int s : {0, 1})
        for (const float t : {-1.7f, 1.7f})
            opening(m, s, s == 0 ? 3.75f : -2.35f, (s == 0 ? -7.5f : -1.5f) + t, 18.5f, 1.8f, 5, true);
    if (spire > 0) {
        m.part();
        const V top = V{x, y, 0} + V{-7.5f, -1.5f, 27.6f} * k;
        m.at(top, kPi / 4, k);
        m.cone({0, 0, 0}, 8.6f, spire, roof, 4);
        m.at({0, 0, 0});
        m.ink({top + V{0, 0, (spire - 0.6f) * k}, top + V{0, 0, (spire + 3.4f) * k}}, 0.8f, 0);
    } else {
        m.teeth({-13.2f, -7.2f, 26}, {11.4f, 11.4f, 1.6f}, 1.7f, 1.8f, kStone);
        m.at({0, 0, 0});
    }
}

// A market town: gabled houses crowded around a church.
void townOne(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    const float q = kPi / 2;
    const House all[] = {
        {-38, -12, q, 11, 8, 6, 6, kSlate, kPlaster, false, false},
        {13, -39, q, 11, 8, 6, 6, kThatch, kPlaster, false, false},
        {-27, -15, 0, 14, 10, 7, 7.5f, kBrown, kPlaster, true, true},
        {-10, -29, q, 13, 10, 8, 7, red, kPlaster, false, true},
        {-32, 5, q, 13, 10, 7.5f, 7, red, kPlaster, true, false},
        {11, -25, 0, 15, 10, 7, 7, kSlate, kPlaster, true, true},
        {-20, 23, 0, 14, 11, 8, 8, red, kPlaster, true, true},
        {27, -9, q, 14, 10, 8, 7.5f, red, kPlaster, false, true},
        {-2, 27, q, 14, 10, 7, 7, kBrown, kPlaster, true, false},
        {16, 20, 0, 15, 11, 8.5f, 8, red, kPlaster, true, true},
        {33, 7, q, 11, 9, 6.5f, 6.5f, kThatch, kPlaster, false, false},
        {6, 37, q, 9, 8, 5.5f, 5.5f, kThatch, kPlaster, false, false},
    };
    int n = 0;
    for (const House& h : all) house(m, h, n++);
    // The church: a nave with a square tower and a tall spire.
    m.at({0, 0, 0});
    m.gable({-4, -7, 0}, {20, 12, 12}, 9, 0.8f, kStone, kSlate);
    for (const float x : {1.0f, 6.0f, 11.0f}) opening(m, 0, 5, x, 4, 1.7f, 6, true);
    opening(m, 1, 16, -1, 0, 3.2f, 6, true);
    m.part();
    m.block({-13, -7, 0}, {11, 11, 27}, 0.5f, kStone);
    m.part();
    m.box({-13.2f, -7.2f, 26}, {11.4f, 11.4f, 1.6f}, kStone);
    for (const float s : {0.0f, 1.0f}) {
        opening(m, static_cast<int>(s), s == 0 ? 3.75f : -2.35f, s == 0 ? -9.2f : -3.2f, 18.5f, 1.8f, 5, true);
        opening(m, static_cast<int>(s), s == 0 ? 3.75f : -2.35f, s == 0 ? -5.8f : 0.2f, 18.5f, 1.8f, 5, true);
    }
    m.part();
    m.at({-7.5f, -1.5f, 27.6f}, kPi / 4);
    m.cone({0, 0, 0}, 8.6f, 22, kSlate, 4);
    m.at({0, 0, 0});
    m.ink({{-7.5f, -1.5f, 49}, {-7.5f, -1.5f, 53}}, 0.8f, 0);
    bush(m, -24, 37, 3);
    bush(m, 33, 21, 3.2f);
    bush(m, -40, -6, 3);
    bush(m, 24, -22, 3);
    bush(m, -17, 8, 3.6f);
    bush(m, -21, 3, 2.6f);
}

// A town around a square with a fountain and a belfry.
void townTwo(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    const House all[] = {
        {-30, -20, 0, 13, 9, 8, 7, red, kPlaster, true, true},
        {-14, -32, kQuarter, 13, 9, 9, 7, kSlate, kPlaster, false, true},
        {1, -36, kQuarter, 11, 9, 7, 6, red, kPlaster, true, false},
        {16, -30, 0, 13, 9, 8, 7, kBrown, kPlaster, true, true},
        {30, -18, kQuarter, 13, 9, 7.5f, 7, red, kPlaster, false, true},
        {-36, -3, kQuarter, 12, 9, 7.5f, 7, kBrown, kPlaster, true, false},
        {34, 0, 0, 12, 9, 7, 6.5f, red, kPlaster, true, true},
        {-31, 14, 0, 12, 9, 7, 6.5f, red, kPlaster, false, true},
        {-15, 28, kQuarter, 13, 9, 7, 6.5f, kSlate, kPlaster, true, true},
        {0, 35, 0, 12, 9, 6.5f, 6, kThatch, kPlaster, false, false},
        {17, 28, kQuarter, 13, 10, 7.5f, 7, red, kPlaster, true, true},
        {31, 17, 0, 11, 9, 6.5f, 6, kThatch, kPlaster, false, false},
    };
    int n = 20;
    for (const House& h : all) house(m, h, n++);
    // The town hall with its tall belfry.
    m.gable({-16, -17, 0}, {24, 13, 12}, 9, 0.9f, kStone, kSlate);
    for (const float t : {-12.0f, -7.0f, 3.0f}) opening(m, 0, -4, t, 3, 1.8f, 6, true);
    m.part();
    m.block({-6, -9, 0}, {8, 8, 30}, 0.4f, kStone);
    m.part();
    m.box({-6.6f, -9.6f, 29}, {9.2f, 9.2f, 2}, kStone);
    opening(m, 0, -1.2f, -2, 0, 3, 5.5f, true);
    m.part();
    m.face({{-3.6f, -1, 24.6f}, {-0.4f, -1, 24.6f}, {-0.4f, -1, 21.4f}, {-3.6f, -1, 21.4f}},
           {Stuff::Plain, 0xe8d9a8}); // a clock
    m.at({-2, -5, 31}, kPi / 4);
    m.part();
    m.cone({0, 0, 0}, 6.6f, 12, red, 4);
    m.at({0, 0, 0});
    flag(m, {-2, -5, 42}, 6, red);
    // The square: a fountain and stalls.
    m.part();
    m.drum({-7, 6, 0}, 4.6f, 4.6f, 1.5f, kStone, 18);
    m.part();
    m.drum({-7, 6, 1.52f}, 3.7f, 3.7f, 0.05f, {Stuff::Plain, 0x5f93a0}, 18);
    m.part();
    m.drum({-7, 6, 0}, 0.8f, 0.6f, 4.6f, kStone, 10);
    m.part();
    m.drum({-7, 6, 4.2f}, 0.8f, 1.9f, 0.9f, kStone, 14);
    for (const V a : {V{-19, 1, 0}, V{-18, 10, 0}, V{14, -7, 0}}) {
        for (const float dx : {-2.0f, 2.0f})
            for (const float dy : {-1.5f, 1.5f}) m.ink({a + V{dx, dy, 0}, a + V{dx, dy, 3.4f}}, 0.5f, 0);
        m.part();
        m.box(a - V{1.8f, 1.2f, 0}, {3.6f, 2.4f, 1.6f}, kWood);
        m.part();
        m.gable(a + V{-2.4f, -1.9f, 3.2f}, {4.8f, 3.8f, 0.2f}, 1.5f, 0.3f, {Stuff::Cloth, 0xd8c9a2},
                mainOf(Stuff::Cloth, color));
    }
    bush(m, -41, 8, 2.6f);
    bush(m, 41, 10, 2.8f);
    bush(m, 9, 40, 2.4f);
}

// A market town on a small hill road: long rows of houses and a chapel at the end.
void townThree(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    int n = 40;
    // Two rows with a street between, along x.
    const float len[] = {12, 10, 13, 11, 12, 10};
    const Paint back[] = {red, kSlate, red, kBrown, red, red}, front[] = {kBrown, red, kThatch, red, kSlate, red};
    float x = -40;
    for (int i = 0; i < 6; ++i) {
        const float w = len[i];
        const bool gabled = i % 2 == 1;
        house(m,
              {x + w / 2, -20.0f + static_cast<float>(i % 3), gabled ? kQuarter : 0, gabled ? 13 : w,
               gabled ? w - 1 : 11, 7.5f + static_cast<float>(i % 2) * 2, 7, back[i], kPlaster, !gabled, i != 1},
              n++);
        x += w + 1.6f;
    }
    church(m, 18, -1, 0.92f, kSlate, 24);
    x = -42;
    for (int i = 0; i < 4; ++i) {
        const float w = len[i + 1];
        const bool gabled = i % 2 == 0;
        house(m,
              {x + w / 2, 3.0f + static_cast<float>(i % 2), gabled ? kQuarter : 0, gabled ? 12 : w, gabled ? w - 1 : 10,
               7, 6.5f, front[i], kPlaster, i != 1, i % 3 != 2},
              n++);
        x += w + 1.8f;
    }
    x = -30;
    for (int i = 0; i < 5; ++i) {
        const float w = len[5 - i] - 1;
        const bool gabled = i % 2 == 1;
        house(m,
              {x + w / 2, 24.0f - static_cast<float>(i % 2), gabled ? kQuarter : 0, gabled ? 11 : w, gabled ? w - 1 : 9,
               6.5f, 6, front[5 - i], kPlaster, i % 2 == 0, i % 2 == 0},
              n++);
        x += w + 2.2f;
    }
    bush(m, -44, 14, 2.8f);
    bush(m, 32, 30, 2.8f);
    tree(m, 42, 16, 9);
}

// A castle: a curtain wall with round towers, a gatehouse and a keep.
void castleOne(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    const float s = 25;
    const auto side = [&](V c, V size) {
        m.part();
        m.box(c, size, kStone);
        m.teeth(c, size, 1.9f, 1.9f, kStone);
    };
    roundTower(m, {-s, -s, 0}, 6, 25, 14, kStone, red);
    side({-s, -s - 1.6f, 0}, {2 * s, 3.2f, 14});
    side({-s - 1.6f, -s, 0}, {3.2f, 2 * s, 14});
    // Keep and hall.
    m.part();
    m.block({-15, -15, 0}, {19, 19, 33}, 0.8f, kStone);
    m.part();
    m.box({-15.6f, -15.6f, 31}, {20.2f, 20.2f, 3}, kStone);
    m.teeth({-15.6f, -15.6f, 31}, {20.2f, 20.2f, 3}, 2.1f, 2.2f, kStone);
    for (const float z : {14.0f, 22.0f})
        for (const float t : {-10.5f, -1.0f}) {
            opening(m, 0, 3.6f, t, z, 1.5f, 4, true);
            opening(m, 1, 3.6f, t, z, 1.5f, 4, true);
        }
    roundTower(m, {4, -14, 26}, 3.6f, 13, 10, kStone, red);
    m.at({0, 0, 0});
    m.gable({6, -12, 0}, {14, 15, 11}, 8, 0.8f, kPlaster, red);
    m.gable({-14, 7, 0}, {18, 9, 9}, 6, 0.8f, kPlaster, red);
    roundTower(m, {s, -s, 0}, 6, 25, 14, kStone, red);
    roundTower(m, {-s, s, 0}, 6, 25, 14, kStone, red);
    side({s - 1.6f, -s, 0}, {3.2f, 2 * s, 14});
    side({-s, s - 1.6f, 0}, {2 * s, 3.2f, 14});
    // The gatehouse, in the wall on the left.
    m.part();
    m.box({-7.5f, s - 4, 0}, {15, 9, 19}, kStone);
    m.teeth({-7.5f, s - 4, 0}, {15, 9, 19}, 1.9f, 2, kStone);
    opening(m, 0, s + 5, 0, 0, 6.4f, 9.5f, true);
    m.part();
    for (int i = -1; i <= 1; ++i)
        m.ink({{static_cast<float>(i) * 1.7f, s + 5.3f, 0}, {static_cast<float>(i) * 1.7f, s + 5.3f, 9}}, 0.5f, 0,
              0x8c6a44);
    for (const float x : {-4.6f, 4.6f}) opening(m, 0, s + 5, x, 12, 1.1f, 3, true);
    roundTower(m, {s, s, 0}, 6.4f, 27, 15, kStone, red);
    flag(m, {s, s, 0}, 27 + 5.1f + 15 + 7, red);
    flag(m, {-s, s, 0}, 25 + 4.8f + 14 + 7, red);
    // Rocks at the foot.
    for (int i = 0; i < 14; ++i) {
        m.part();
        const float t = m.chance(i) * 2 - 1, r = 1.2f + 1.6f * m.chance(i + 40);
        const V c = i % 2 ? V{t * s, s + 3.5f, 0} : V{s + 3.5f, t * s, 0};
        if (i % 2 && std::fabs(t) < 0.4f) continue;
        m.ball(c, {r * 1.3f, r, r}, {Stuff::Rock, 0x8f877a}, 0.5f);
    }
}

// A castle on a crag: a tall keep with a round tower at each side, close together.
void castleTwo(Model& m, std::uint32_t color) {
    const Paint red = mainOf(Stuff::Tiles, color);
    ground(
        m, 44,
        [](float x, float y) {
            const float d = std::hypot(x, y) + (paint::fbm(301, x / 9, y / 9) - 0.5f) * 13;
            return std::min(13.0f + (paint::noise(302, x / 7, y / 7) - 0.5f) * 1.2f,
                            (38 - d) * 1.9f + (paint::fbm(303, x / 3, y / 3) - 0.5f) * 5);
        },
        [](V a) { return a.z > 11.6f ? Paint{Stuff::Leaf, 0x7a8347} : kRock; });
    const float z = 12;
    roundTower(m, {-20, -15, z}, 5, 30, 14, kStone, red);
    roundTower(m, {16, -20, z}, 4.6f, 24, 12, kStone, red);
    battlements(m, {-20, -15, z}, {16, -20, z}, 14, 3, kStone);
    m.part();
    m.block({-13, -14, z}, {21, 17, 30}, 0.7f, kStone);
    m.part();
    m.box({-13.5f, -14.5f, z + 28}, {22, 18, 2.6f}, kStone);
    m.teeth({-13.5f, -14.5f, z + 28}, {22, 18, 2.6f}, 2, 2, kStone);
    for (const float h : {12.0f, 20.0f}) {
        for (const float t : {-8.5f, -2.5f, 3.5f}) opening(m, 0, 2.6f, t, z + h, 1.4f, 4, true);
        for (const float t : {-9.0f, -2.5f}) opening(m, 1, 7.6f, t, z + h, 1.4f, 4, true);
    }
    m.gable({-9, -11, z + 30}, {13, 11, 4}, 9, 0.6f, kStone, red);
    battlements(m, {-20, -15, z}, {-17, 17, z}, 12, 3, kStone);
    battlements(m, {16, -20, z}, {21, 10, z}, 12, 3, kStone);
    house(m, {13, 6, 0, 0.1f, 0.1f, 0.1f, 0.1f, red, kStone, false, false}, 1);
    m.gable({8, 2, z}, {9, 10, 8}, 6, 0.6f, kPlaster, red);
    battlements(m, {-17, 17, z}, {21, 10, z}, 11, 3, kStone);
    roundTower(m, {21, 10, z}, 5, 19, 12, kStone, red);
    // The gate, between two small towers.
    for (const float x : {-4.5f, 4.5f}) roundTower(m, {x, 15.2f - x * 0.18f, z}, 2.8f, 16, 7, kStone, red);
    opening(m, 0, 16.6f, 0, z, 4.4f, 7, true);
    roundTower(m, {-17, 17, z}, 5, 19, 12, kStone, red);
    flag(m, {-3, -5.5f, z + 43}, 9, red);
}

void village(Model& m, std::uint32_t color, int v) {
    const Paint red = mainOf(Stuff::Tiles, color);
    std::vector<House> all;
    if (v == 0) {
        all = {{-17, -16, 0, 14, 10, 6.5f, 7.5f, red, kPlaster, true, true},
               {9, -20, kQuarter, 14, 10, 6.5f, 7.5f, kThatch, kPlaster, false, true},
               {-22, 13, kQuarter, 14, 10, 6.5f, 7.5f, kThatch, kPlaster, true, false},
               {20, 4, 0, 13, 10, 6.5f, 7, red, kPlaster, true, true},
               {4, 24, 0, 14, 10, 6.5f, 7.5f, kThatch, kPlaster, true, true}};
    } else if (v == 1) {
        all = {{-20, 2, 0, 14, 10, 6.5f, 7.5f, kThatch, kPlaster, true, true},
               {14, 12, kQuarter, 14, 10, 6.5f, 7.5f, red, kPlaster, true, true},
               {-6, 24, 0, 13, 10, 6, 7, kThatch, kPlaster, false, true}};
    } else {
        all = {{-20, -10, kQuarter, 13, 10, 6.5f, 7, kThatch, kPlaster, true, false},
               {-24, 12, 0, 13, 9, 6, 7, red, kPlaster, true, true},
               {23, 4, kQuarter, 13, 10, 6.5f, 7, red, kPlaster, false, true},
               {4, 25, kQuarter, 13, 10, 6, 7, kThatch, kPlaster, true, false}};
    }
    if (v == 1) {
        windmill(m, 4, -15, 34, red);
        field(m, -31, 12, 15, 15);
    }
    if (v == 2) church(m, 6, -10, 0.66f, red, 20);
    int n = 60 + v * 10;
    for (House h : all) {
        h.x *= 0.84f, h.y *= 0.84f; // close together
        house(m, h, n++);
    }
    if (v == 0) {
        well(m, -1, 5);
        tree(m, -5, -26, 13);
        tree(m, 27, 12, 11);
        bush(m, 24, 21, 2.6f);
        field(m, -26, 24, 15, 11);
    } else if (v == 1) {
        tree(m, 24, -4, 13);
        bush(m, 21, 21, 2.6f);
        bush(m, -27, -3, 2.8f);
    } else {
        tree(m, 27, -12, 12);
        fir(m, -27, -1, 14);
        fir(m, 14, 19, 12);
        bush(m, -8, 24, 2.6f);
    }
}

// A walled city: rings of roofs around a cathedral, or around a palace with domes.
void city(Model& m, std::uint32_t color, int v) {
    const Paint red = mainOf(Stuff::Tiles, color), dome{Stuff::Tiles, 0x4e7f86};
    constexpr int kSides = 9;
    const float r = 45;
    const auto corner = [&](int i) {
        const float a = 0.42f + 2 * kPi * static_cast<float>(i % kSides) / kSides;
        return V{r * std::cos(a), r * std::sin(a), 0};
    };
    const auto tower = [&](int i) { roundTower(m, corner(i), 3.6f, 15, i % 2 ? 8.0f : 0.0f, kStone, red); };
    const auto facing = [&](int i) { // whether the wall from this corner to the next one is on the viewer's side
        const V a = corner(i) + corner(i + 1);
        return a.x + a.y > 0;
    };
    for (int i = 0; i < kSides; ++i)
        if (!facing(i)) battlements(m, corner(i), corner(i + 1), 10, 2.6f, kStone);
    for (int i = 0; i < kSides; ++i) tower(i);
    // Houses on two rings, smaller towards the wall, with streets between.
    const Paint tops[] = {red, red, kBrown, red, kSlate, red, kThatch, red, red, kSlate};
    int n = 100 + 60 * v;
    for (const float ring : {35.0f, 24.5f}) {
        const int count = ring > 30 ? 19 : 12;
        for (int i = 0; i < count; ++i, ++n) {
            const float a = 2 * kPi * (static_cast<float>(i) + 0.3f * m.chance(n)) / static_cast<float>(count),
                        d = ring + (m.chance(n + 500) - 0.5f) * 3;
            if (ring < 30 && v == 1 && std::cos(a - 0.8f) > 0.94f) continue;
            house(m,
                  {d * std::cos(a), d * std::sin(a), m.chance(n + 900) < 0.5f ? 0.0f : kQuarter, 8.4f, 6.6f,
                   5.4f + 2.4f * m.chance(n + 700), 5, tops[n % 10], kPlaster, false, m.chance(n + 800) < 0.4f},
                  n);
        }
    }
    if (v == 0)
        church(m, 0, 1, 1.1f, kSlate, 26);
    else {
        m.part();
        m.box({-14, -14, 0}, {27, 27, 13}, kStone);
        m.teeth({-14, -14, 0}, {27, 27, 13}, 1.8f, 1.6f, kStone);
        for (const float t : {-10.0f, -5.0f, 4.0f, 9.0f}) {
            opening(m, 0, 13, t, 3, 1.8f, 6, true);
            opening(m, 1, 13, t, 3, 1.8f, 6, true);
        }
        opening(m, 0, 13, -0.5f, 0, 4, 8, true);
        const auto domed = [&](V a, float w, float h) {
            m.part();
            m.drum(a, w, w, h, kStone);
            m.part();
            m.drum(a + V{0, 0, h}, w * 1.12f, w * 1.12f, 0.9f, kStone);
            m.part();
            std::vector<Line> rows;
            for (int i = 0; i <= 10; ++i) {
                const float t = static_cast<float>(i) / 10, b = t * 1.57f, q = w * 1.08f * std::pow(std::cos(b), 0.8f);
                Line row;
                for (int j = 0; j <= 20; ++j) {
                    const float c = 2 * kPi * static_cast<float>(j % 20) / 20;
                    row.push_back(a + V{q * std::cos(c), q * std::sin(c), h + 0.9f + w * 1.3f * std::sin(b)});
                }
                rows.push_back(row);
            }
            m.sheet(rows, dome);
            m.ink({a + V{0, 0, h + w * 1.3f}, a + V{0, 0, h + w * 1.3f + 4.5f}}, 0.7f, 0);
        };
        for (const V a : {V{-11, -11, 0}, V{10, -11, 0}, V{-11, 10, 0}}) domed(a, 3.4f, 22);
        domed({-0.5f, -0.5f, 0}, 9, 21);
        domed({10, 10, 0}, 3.4f, 22);
    }
    for (int i = 0; i < kSides; ++i)
        if (facing(i)) battlements(m, corner(i), corner(i + 1), 10, 2.6f, kStone);
    // The gate, in the wall that faces the viewer.
    const V g = (corner(0) + corner(1)) * 0.5f;
    m.at(g, std::atan2(corner(1).y - corner(0).y, corner(1).x - corner(0).x) + kPi);
    m.part();
    m.box({-6, -3, 0}, {12, 7, 15}, kStone);
    m.teeth({-6, -3, 0}, {12, 7, 15}, 1.7f, 1.7f, kStone);
    opening(m, 0, 4, 0, 0, 5.4f, 8.5f, true);
    m.at({0, 0, 0});
}

void towerStamp(Model& m, std::uint32_t color, int v) {
    const Paint red = mainOf(Stuff::Tiles, color);
    if (v == 0) { // tall and round, under a pointed roof
        roundTower(m, {0, 0, 0}, 11, 52, 27, kStone, red);
        m.at({0, 0, 0}, -kPi / 4);
        opening(m, 0, 12.9f, 0, 0, 6, 10, true);
        m.at({0, 0, 0});
        for (const float z : {24.0f, 38.0f}) opening(m, 0, 10.6f, -1, z, 2.2f, 5, true);
        opening(m, 1, 10.7f, 0, 30, 2.2f, 5, true);
        for (int i = 0; i < 9; ++i)
            boulder(m,
                    {(13 + 2 * m.chance(i)) * std::cos(0.7f * static_cast<float>(i)),
                     (13 + 2 * m.chance(i + 9)) * std::sin(0.7f * static_cast<float>(i)), 0},
                    2.4f, i);
        bush(m, 15, 5, 3.4f);
        flag(m, {0, 0, 80}, 11, red);
    } else if (v == 1) { // a square watchtower
        m.part();
        m.block({-12, -12, 0}, {24, 24, 12}, 1.6f, kStone);
        m.part();
        m.block({-10.2f, -10.2f, 12}, {20.4f, 20.4f, 33}, 0.7f, kStone);
        m.part();
        m.block({-11.8f, -11.8f, 44}, {23.6f, 23.6f, 6}, -0.6f, kStone);
        m.teeth({-12.4f, -12.4f, 44}, {24.8f, 24.8f, 6}, 2.8f, 3.2f, kStone);
        opening(m, 0, 11.4f, 0, 0, 5.4f, 9.5f, true);
        for (const float z : {19.0f, 32.0f})
            for (const float t : {-4.5f, 4.5f}) {
                opening(m, 0, 10, t, z, 1.8f, 5, true);
                opening(m, 1, 10, t, z, 1.8f, 5, true);
            }
        m.at({0, 0, 50}, kPi / 4);
        m.part();
        m.cone({0, 0, 0}, 11, 13, red, 4);
        m.at({0, 0, 0});
        flag(m, {0, 0, 62}, 12, red);
        for (int i = 0; i < 7; ++i)
            boulder(m,
                    i % 2 ? V{14, -10 + 4.0f * static_cast<float>(i), 0} : V{-10 + 4.0f * static_cast<float>(i), 14, 0},
                    2.0f, i + 20);
    } else { // a wizard's tower, leaning turrets on a crag
        ground(
            m, 26,
            [](float x, float y) {
                const float d = std::hypot(x, y) + (paint::fbm(311, x / 6, y / 6) - 0.5f) * 10;
                return std::min(11.0f, (20 - d) * 1.6f + (paint::fbm(312, x / 3, y / 3) - 0.5f) * 4);
            },
            [](V a) { return a.z > 9.4f ? Paint{Stuff::Leaf, 0x6d7a42} : kRock; });
        roundTower(m, {0, 0, 9}, 7.6f, 42, 27, kStone, red);
        m.part();
        m.tube(bend({{6, 4, 30}, {9, 5, 33}, {11, 6, 38}}), {1.6f, 3.6f}, kStone);
        roundTower(m, {11, 6, 37}, 3.6f, 12, 15, kStone, red);
        m.part();
        m.tube(bend({{-3, 6, 21}, {-5, 9, 24}, {-6, 10.5f, 28}}), {1.4f, 3.2f}, kStone);
        roundTower(m, {-6, 10.5f, 27}, 3.2f, 10, 12, kStone, red);
        opening(m, 0, 7.9f, 1, 9, 4, 7.5f, true);
        for (const float z : {36.0f, 45.0f}) opening(m, 0, 7.4f, 2, z, 2.2f, 4.6f, true, {Stuff::Plain, 0xe3b04a});
        for (int i = 0; i < 6; ++i)
            m.box({-0.8f, 9.0f + 2.2f * static_cast<float>(i), 7.6f - 1.5f * static_cast<float>(i)}, {4, 2.4f, 1.6f},
                  kStone); // steps
        fir(m, -14, 8, 12);
    }
}

// A boat at its mooring.
void boat(Model& m, V at, float turn, float size, Paint sail) {
    m.at(at, turn, size);
    std::vector<Line> rows;
    for (int i = 0; i <= 8; ++i) {
        const float s = static_cast<float>(i) / 4 - 1;
        Line row;
        for (int j = 0; j <= 12; ++j) {
            const float t = static_cast<float>(j) / 12,
                        w = 3.4f * std::pow(std::max(0.0f, std::sin(kPi * (0.16f + 0.84f * t))), 0.6f);
            row.push_back({-10 + 20 * t, w * std::sin(s * 1.5708f),
                           3.6f + 1.6f * (2 * t - 1) * (2 * t - 1) - 4 * std::cos(s * 1.5708f)});
        }
        rows.push_back(row);
    }
    m.part();
    m.sheet(rows, kWood);
    m.part();
    m.tube({{0, 0, 0}, {0, 0, 20}}, {0.6f, 0.4f}, kWood);
    m.part();
    m.tube({{0, 0, 6}, {0.3f, 0, 11}, {0, 0, 17}}, {1.0f, 1.5f, 0.6f}, sail); // furled
    m.ink({{0, 0, 20}, {9.6f, 0, 5}}, 0.3f, 0);
    m.ink({{0, 0, 20}, {-9.6f, 0, 5}}, 0.3f, 0);
    m.at({0, 0, 0});
    for (const float s : {-1.0f, 1.0f}) {
        const V d{std::cos(turn), std::sin(turn), 0}, w{-d.y * s, d.x * s, 0};
        m.ink({at + d * (-9 * size) + w * (3 * size), at + w * (4.6f * size), at + d * (9 * size) + w * (3 * size)},
              0.8f, 0.4f, 0xd8ebe6);
    }
}

// A pier on posts, from the quay out over the water; along y, or along x.
void pier(Model& m, V from, float len, bool alongX) {
    const float w = 5;
    const auto put = [&](float a, float b, float z) {
        return alongX ? V{from.x + a, from.y + b, z} : V{from.x + b, from.y + a, z};
    };
    for (float a = 3; a <= len; a += 6)
        for (const float b : {0.4f, w - 0.4f}) {
            m.part();
            m.tube({put(a, b, -4), put(a, b, 4.4f)}, {0.6f}, kWood);
            const V c = put(a, b, -4);
            m.ink({c + V{-1.4f, 1.0f, 0}, c + V{0.2f, 1.6f, 0}, c + V{1.6f, 0.6f, 0}}, 0.5f, 0.3f, 0xd8ebe6);
        }
    m.part();
    const V a = put(0, 0, 2), b = put(len, w, 3);
    m.box({std::min(a.x, b.x), std::min(a.y, b.y), 2}, {std::fabs(b.x - a.x), std::fabs(b.y - a.y), 1},
          {Stuff::Wood, 0x8f6a45});
    for (float d = 1.6f; d < len; d += 1.6f) m.ink({put(d, 0.2f, 3.05f), put(d, w - 0.2f, 3.05f)}, 0.25f, 0);
}

// A harbor: warehouses on a stone quay, piers and boats before it. One faces left, the other right.
void port(Model& m, std::uint32_t color, int v) {
    const Paint red = mainOf(Stuff::Tiles, color), sail{Stuff::Cloth, 0xe2d3ac};
    if (v == 0) {
        m.part();
        m.box({-40, -26, -4}, {76, 30, 7}, kStone);
        const auto up = [&](const House& h) { // on the quay
            m.at({h.x, h.y, 3}, h.turn);
            m.gable({-h.len / 2, -h.deep / 2, 0}, {h.len, h.deep, h.tall}, h.roof, 0.9f, h.wall, h.top);
            const bool turned = h.turn > 0.7f;
            for (const float t : {-0.26f, 0.26f}) opening(m, 0, h.deep / 2, h.len * t, 3.4f, 1.3f, 1.9f, false);
            opening(m, 0, h.deep / 2, 0, 0, 3, 5, true);
            if (turned)
                opening(m, 1, -h.len / 2 - 0.24f, 0, 0, 3.2f, 5.2f, true),
                    opening(m, 1, -h.len / 2 - 0.24f, 0, 7, 1.6f, 2, false);
            else
                opening(m, 1, h.len / 2, 0, 3, 1.4f, 2, false);
            m.at({0, 0, 0});
        };
        up({-28, -14, 0, 17, 12, 8, 8, red, kPlaster, false, false});
        up({-9, -15, kQuarter, 16, 11, 9, 8, kSlate, kStone, false, false});
        up({7, -14, kQuarter, 15, 11, 8, 8, red, kPlaster, false, false});
        up({25, -15, 0, 15, 11, 8, 7.5f, kBrown, kPlaster, false, false});
        pier(m, {-26, 4, 0}, 32, false);
        pier(m, {8, 4, 0}, 32, false);
        boat(m, {-11, 22, -4}, kQuarter, 1.15f, sail);
        boat(m, {24, 20, -4}, kQuarter, 1.0f, sail);
        crates(m, -20, -4, 3, 1);
        crates(m, 16, -4, 3, 7);
        // A crane.
        m.part();
        m.tube({{-1, 1, 3}, {-1, 1, 17}}, {0.8f}, kWood);
        m.part();
        m.tube({{-1, -3, 13}, {-1, 9, 21}}, {0.6f}, kWood);
        m.ink({{-1, 9, 21}, {-1, 9, 10}}, 0.35f, 0);
        m.part();
        m.box({-2, 8, 8}, {2, 2, 2}, {Stuff::Wood, 0xa27a4c});
        flag(m, {33, -22, 3}, 20, red);
    } else {
        m.part();
        m.box({-26, -40, -4}, {30, 74, 7}, kStone);
        const House all[] = {{-14, -28, kQuarter, 17, 12, 8, 8, red, kPlaster, false, false},
                             {-14, -9, 0, 14, 12, 8, 8, kSlate, kStone, false, false},
                             {-14, 9, kQuarter, 15, 12, 8, 8, red, kPlaster, false, false}};
        for (const House& h : all) {
            m.at({h.x, h.y, 3}, h.turn);
            m.gable({-h.len / 2, -h.deep / 2, 0}, {h.len, h.deep, h.tall}, h.roof, 0.9f, h.wall, h.top);
            const bool turned = h.turn > 0.7f;
            const float side = turned ? -h.deep / 2 - 0.24f : h.deep / 2, end = turned ? -h.len / 2 - 0.24f : h.len / 2;
            for (const float t : {-0.26f, 0.0f, 0.26f})
                opening(m, 0, turned ? side : h.deep / 2, h.len * t, t == 0 ? 0 : 3.2f, t == 0 ? 3.0f : 1.3f,
                        t == 0 ? 5.0f : 1.9f, t == 0);
            if (turned)
                opening(m, 0, h.deep / 2, 0, 3, 1.4f, 2, false), opening(m, 1, end, 0, 0, 3, 5, true);
            else
                opening(m, 1, end, 0, 0, 3.2f, 5, true), opening(m, 1, end, 0, 7, 1.6f, 2, false);
        }
        m.at({0, 0, 0});
        // A small light at the quay's end.
        m.part();
        m.drum({-14, 27, 3}, 4.4f, 3.2f, 19, kPlaster);
        m.part();
        m.drum({-14, 27, 22}, 4.2f, 4.2f, 1.2f, kStone);
        m.part();
        m.drum({-14, 27, 23.2f}, 2.2f, 2.2f, 4, {Stuff::Plain, 0xf0c65a});
        m.part();
        m.cone({-14, 27, 27.2f}, 3.6f, 5, red);
        pier(m, {4, -26, 0}, 32, true);
        pier(m, {4, 8, 0}, 32, true);
        boat(m, {21, -10, -4}, 0, 1.15f, sail);
        boat(m, {20, 25, -4}, 0, 1.0f, sail);
        crates(m, -3, -4, 3, 3);
        crates(m, -3, 18, 3, 11);
    }
}

void column(Model& m, V at, float r, float h, float top = 1) {
    m.part();
    m.box({at.x - r * 1.4f, at.y - r * 1.4f, at.z}, {r * 2.8f, r * 2.8f, r * 0.7f}, kStone);
    m.part();
    m.drum(at + V{0, 0, r * 0.7f}, r, r * 0.86f, h, {Stuff::Plaster, 0xcfc3ab}, 14);
    if (top <= 0) return;
    m.part();
    m.box({at.x - r * 1.35f, at.y - r * 1.35f, at.z + r * 0.7f + h}, {r * 2.7f, r * 2.7f, r * 0.8f}, kStone);
}

void temple(Model& m, std::uint32_t color, int v) {
    const Paint red = mainOf(Stuff::Tiles, color), pale{Stuff::Plaster, 0xcfc3ab};
    if (v == 0) { // long, with columns all around
        for (int i = 0; i < 3; ++i) {
            const float s = 3.0f * static_cast<float>(2 - i);
            m.part();
            m.box({-32 - s, -19 - s, 2.2f * static_cast<float>(i)}, {64 + 2 * s, 38 + 2 * s, 2.2f}, pale);
        }
        m.part();
        m.box({-24, -11, 6.6f}, {48, 22, 20}, kStone);
        opening(m, 1, 24, 0, 6.6f, 6, 13, false);
        for (int i = 0; i < 7; ++i) column(m, {-28.5f + 9.5f * static_cast<float>(i), 15.5f, 6.6f}, 1.7f, 17);
        for (int i = 0; i < 4; ++i) column(m, {28.5f, -15.5f + 10.3f * static_cast<float>(i), 6.6f}, 1.7f, 17);
        m.part();
        m.box({-31.5f, -18.5f, 26.2f}, {63, 37, 3.6f}, pale);
        m.gable({-31.6f, -18.6f, 23}, {63.2f, 37.2f, 6.8f}, 13, 1.2f, pale, red);
        m.part();
        m.at({32.2f, 0, 34.5f});
        m.face({{0, -2.6f, 2.6f}, {0, 2.6f, 2.6f}, {0, 2.6f, -1.8f}, {0, -2.6f, -1.8f}}, {Stuff::Plain, 0xd9b45a});
        m.at({0, 0, 0});
        for (const float y : {-22.0f, 22.0f}) { // fire bowls
            m.part();
            m.drum({37, y, 0}, 1.0f, 1.0f, 6, kStone, 10);
            m.part();
            m.drum({37, y, 6}, 1.0f, 2.4f, 1.6f, kStone, 12);
            m.part();
            m.ball({37, y, 8.6f}, {1.5f, 1.5f, 2.4f}, {Stuff::Plain, 0xe08a35}, 0.4f);
        }
    } else { // round, under a dome
        for (int i = 0; i < 3; ++i) {
            m.part();
            m.drum({0, 0, 2.2f * static_cast<float>(i)}, 33 - 3.0f * static_cast<float>(i),
                   33 - 3.0f * static_cast<float>(i), 2.2f, pale, 32);
        }
        m.part();
        m.drum({0, 0, 6.6f}, 17, 17, 19, kStone, 28);
        m.at({0, 0, 0}, -kPi / 4);
        opening(m, 0, 17.2f, 0, 6.6f, 7, 13, true);
        m.at({0, 0, 0});
        for (int i = 0; i < 12; ++i) {
            const float a = 2 * kPi * (static_cast<float>(i) + 0.5f) / 12;
            column(m, {22.3f * std::cos(a), 22.3f * std::sin(a), 6.6f}, 1.7f, 16);
        }
        m.part();
        m.drum({0, 0, 25}, 26, 26, 3.2f, pale, 32);
        m.part();
        m.drum({0, 0, 28.2f}, 26, 19, 3, red, 32);
        m.part();
        m.drum({0, 0, 31}, 17.5f, 17.5f, 4, pale, 28);
        std::vector<Line> rows;
        for (int i = 0; i <= 12; ++i) {
            const float t = static_cast<float>(i) / 12 * 1.52f;
            Line row;
            for (int j = 0; j <= 28; ++j) {
                const float a = 2 * kPi * static_cast<float>(j % 28) / 28;
                row.push_back(
                    {17.5f * std::cos(t) * std::cos(a), 17.5f * std::cos(t) * std::sin(a), 35 + 15 * std::sin(t)});
            }
            rows.push_back(row);
        }
        m.part();
        m.sheet(rows, red);
        m.part();
        m.drum({0, 0, 49}, 2.2f, 2.2f, 3, pale, 12);
        m.part();
        m.cone({0, 0, 52}, 3, 4.5f, {Stuff::Plain, 0xd9b45a}, 12);
    }
}

const Paint kOld{Stuff::Stone, 0x9f988a};

void ruins(Model& m, std::uint32_t color, int v) {
    // The main color is what grows on them.
    const Paint moss = mainOf(Stuff::Leaf, color);
    const auto ivy = [&](V at, float r) {
        m.part();
        for (int i = 0; i < 6; ++i) {
            const float a = static_cast<float>(i) * 2.1f,
                        q = r * (0.35f + 0.25f * m.chance(i + static_cast<int>(at.x * 7)));
            m.ball(at + V{std::cos(a) * r * 0.5f, std::cos(a) * r * 0.1f, std::sin(a) * r * 0.8f}, {q, q, q}, moss,
                   0.2f);
        }
    };
    const auto rubble = [&](float spread, int count, int salt) {
        for (int i = 0; i < count; ++i) {
            const float a = 2 * kPi * m.chance(i + salt), d = spread * (0.35f + 0.65f * m.chance(i + salt + 70));
            const float s = 1.2f + 1.8f * m.chance(i + salt + 140);
            m.part();
            m.at({d * std::cos(a), d * std::sin(a), 0}, 3 * m.chance(i + salt + 210));
            m.box({-s, -s * 0.7f, 0}, {2 * s, 1.4f * s, s * 0.9f}, kOld);
            m.at({0, 0, 0});
        }
    };
    if (v == 0) { // what is left of a keep
        wall(m, {-24, -20, 0}, {16, -20, 0}, {26, 28, 21, 23, 14, 16, 9, 6}, 3.4f, kOld);
        wall(m, {-24, -20, 0}, {-24, 20, 0}, {26, 22, 24, 15, 17, 10, 12, 5}, 3.4f, kOld);
        for (const float x : {-14.0f, -3.0f}) opening(m, 0, -18.2f, x, 8, 3, 8, true);
        for (int i = 0; i < 14; ++i) { // a broken round tower at the corner, open at the top
            const float a = 2 * kPi * static_cast<float>(i) / 14, b = 2 * kPi * static_cast<float>(i + 1) / 14;
            const float h = 40 - 13 * std::fabs(std::sin(a * 0.5f - 0.3f)) - 5 * m.chance(i),
                        g = 40 - 13 * std::fabs(std::sin(b * 0.5f - 0.3f)) - 5 * m.chance(i + 1);
            const V p{-24 + 8.5f * std::cos(a), -20 + 8.5f * std::sin(a), 0},
                q{-24 + 8.5f * std::cos(b), -20 + 8.5f * std::sin(b), 0};
            m.face({p + V{0, 0, h}, q + V{0, 0, g}, q, p}, kOld);
        }
        wall(m, {-24, 20, 0}, {-4, 20, 0}, {5, 9, 6, 11, 13, 4}, 3.4f, kOld);
        wall(m, {16, -20, 0}, {16, 4, 0}, {6, 9, 12, 8, 3}, 3.4f, kOld);
        // A gate that still stands.
        m.part();
        m.box({4, 18, 0}, {3.6f, 4, 13}, kOld);
        m.box({14, 18, 0}, {3.6f, 4, 13}, kOld);
        wall(m, {3, 20, 13}, {19, 20, 13}, {3, 6, 5, 7, 2}, 4, kOld);
        ivy({-12, -17.6f, 5}, 5);
        ivy({12, 22.6f, 12}, 3.6f);
        rubble(26, 20, 10);
        bush(m, 24, 12, 3);
        bush(m, -30, 27, 2.8f);
    } else if (v == 1) { // fallen columns of a temple
        m.part();
        m.box({-28, -20, 0}, {56, 40, 2.4f}, {Stuff::Plaster, 0xb7ad99});
        m.part();
        m.box({-24, -16, 2.4f}, {48, 32, 2}, {Stuff::Plaster, 0xc0b6a2});
        const float tall[] = {21, 21, 21, 13, 7, 17, 4};
        for (int i = 0; i < 6; ++i)
            column(m, {-20.0f + 8 * static_cast<float>(i), -12, 4.4f}, 1.8f, i < 4 ? 21.0f : tall[i],
                   i < 4 ? 1.0f : 0.0f);
        m.part();
        wall(m, {-23, -12, 28}, {7, -12, 28}, {4, 6, 5, 7, 3}, 4, kOld);
        for (int i = 0; i < 4; ++i)
            column(m, {20, -4.0f + 6 * static_cast<float>(i), 4.4f}, 1.8f, tall[i + 3], i == 2 ? 1.0f : 0.0f);
        for (int i = 0; i < 3; ++i)
            column(m, {-20.0f + 13 * static_cast<float>(i), 12, 4.4f}, 1.8f, tall[6 - i] + 2, 0);
        const auto fallen = [&](V a, V b) {
            m.part();
            m.tube({a, a + (b - a) * 0.6f}, {1.9f}, {Stuff::Plaster, 0xc4b9a3});
            m.part();
            m.tube({a + (b - a) * 0.68f, b}, {1.9f}, {Stuff::Plaster, 0xc4b9a3});
        };
        fallen({-12, -2, 6}, {10, 3, 6});
        fallen({24, 25, 1.8f}, {2, 29, 1.8f});
        ivy({-4, -9.8f, 10}, 4);
        ivy({20, 10, 8}, 3.6f);
        rubble(30, 14, 400);
        bush(m, -30, 18, 3.2f);
    } else { // a broken arch and a stair to nowhere
        wall(m, {-26, -8, 0}, {-12, -8, 0}, {9, 14, 18, 18}, 5, kOld);
        wall(m, {10, -8, 0}, {25, -8, 0}, {18, 18, 11, 6}, 5, kOld);
        std::vector<Line> front(2), under(2);
        for (int i = 0; i <= 12; ++i) {
            const float a = kPi * static_cast<float>(i) / 12, c = std::cos(a), s = std::sin(a);
            front[0].push_back({-1 - 16 * c, -5.5f, 18 + 15 * s});
            front[1].push_back({-1 - 11 * c, -5.5f, 18 + 10 * s});
            under[0].push_back({-1 - 11 * c, -5.5f, 18 + 10 * s});
            under[1].push_back({-1 - 11 * c, -10.5f, 18 + 10 * s});
        }
        m.part();
        m.sheet(front, kOld);
        for (Line& l : front)
            for (V& a : l) a.y = -10.5f;
        std::vector<Line> top = {front[0], front[0]};
        for (V& a : top[1]) a.y = -5.5f;
        m.sheet(top, kOld);
        m.part();
        m.sheet(under, kOld);
        for (int i = 0; i < 7; ++i) {
            m.part();
            m.box({12, 14.0f - 3 * static_cast<float>(i), 0}, {9, 3, 2.0f + 2 * static_cast<float>(i)}, kOld);
        }
        wall(m, {-24, 18, 0}, {-6, 18, 0}, {3, 7, 5, 8, 2}, 3.4f, kOld);
        ivy({-20, -5, 9}, 4.6f);
        ivy({16, -5, 14}, 4.4f);
        rubble(26, 18, 800);
        bush(m, 27, 4, 3.2f);
        tree(m, -30, 4, 13);
    }
}

// A rocky hill, steep where it faces the viewer; `front` is how far the face stands out.
void outcrop(Model& m, float radius, float tall, float front, std::uint32_t seed, Paint rock) {
    ground(
        m, radius + 8,
        [=](float x, float y) {
            const float wx = x + (paint::fbm(seed, x / 8, y / 8) - 0.5f) * 9,
                        wy = y + (paint::fbm(seed + 3, x / 8, y / 8) - 0.5f) * 9;
            const float d = std::hypot(wx * 0.95f, wy) / radius, out = (x + y) * 0.7071f;
            float h = tall * (1 - std::pow(d, 1.7f)) * (0.82f + 0.36f * paint::fbm(seed + 5, x / 10, y / 10));
            const float crag = paint::cells(seed + 7, x / 9, y / 9).edge;
            h += std::min(crag, 0.5f) * 7 - 2;
            const float face = front + (paint::fbm(seed + 9, (x - y) / 6, 0) - 0.5f) * 5;
            return std::min(h, (face - out) * 5);
        },
        [=](V a) {
            return a.z > tall * 0.55f && paint::fbm(seed + 11, a.x / 6, a.y / 6) > 0.5f ? Paint{Stuff::Leaf, 0x6d7a42}
                                                                                        : rock;
        });
}

// A dark mouth in the face of an outcrop, looking straight at the viewer.
void mouth(Model& m, float front, float w, float h) {
    const V side{0.7071f, -0.7071f, 0}, at{front * 0.7071f, front * 0.7071f, 0};
    m.part();
    Line l;
    const float jag[] = {0, 0.06f, -0.05f, 0.04f, 0.07f, -0.04f, 0.05f, -0.03f, 0};
    for (int i = 0; i <= 8; ++i) {
        const float a = kPi * static_cast<float>(i) / 8, k = 1 + jag[i] * 2;
        l.push_back(at + side * (-w / 2 * std::cos(a) * k) + V{0, 0, h * 0.35f + h * 0.65f * std::sin(a) * k});
    }
    l.push_back(at + side * (w / 2));
    l.push_back(at - side * (w / 2));
    m.face(l, kDark);
}

void cave(Model& m, std::uint32_t color, int v) {
    const Paint rock = mainOf(Stuff::Rock, color);
    const V side{0.7071f, -0.7071f, 0}, out{0.7071f, 0.7071f, 0};
    const float front = 13, w = v ? 25.0f : 20.0f, h = v ? 17.0f : 20.0f;
    outcrop(m, v ? 34.0f : 38.0f, v ? 43.0f : 34.0f, front, v ? 540 : 520, rock);
    mouth(m, front + 3.4f, w, h);
    // Rocks around the mouth.
    for (int i = 0; i <= 10; ++i) {
        const float a = kPi * static_cast<float>(i) / 10, c = std::cos(a), s = std::sin(a);
        boulder(m, out * (front + 3.2f) + side * (-(w / 2 + 1.6f) * c) + V{0, 0, h * 0.3f + (h * 0.7f + 1.2f) * s - 1},
                3.4f, i + 30, rock);
    }
    if (v) // teeth of stone, above and below
        for (int i = 0; i < 7; ++i) {
            const float t = (static_cast<float>(i) - 3) / 3.4f, top = h * (0.35f + 0.65f * std::sqrt(1 - t * t)),
                        len = 3.0f + 3.5f * m.chance(i + 44);
            const V a = out * (front + 4.4f) + side * (t * w / 2);
            m.part();
            m.tube({a + V{0, 0, top + 1}, a + V{0, 0, top - len}}, {1.5f, 0.1f}, rock);
            if (i % 2) {
                m.part();
                m.tube({a + V{0, 0, -0.5f}, a + V{0, 0, len * 0.8f}}, {1.6f, 0.1f}, rock);
            }
        }
    for (int i = 0; i < 9; ++i) {
        const float t = m.chance(i + 60) * 2 - 1;
        if (std::fabs(t) < 0.42f) continue;
        boulder(m, out * (front + 7 + 6 * m.chance(i + 70)) + side * (t * 26), 2.2f + 1.6f * m.chance(i + 80), i + 90,
                rock);
    }
    if (!v)
        for (const float s : {-1.0f, 1.0f}) { // torches
            const V a = out * (front + 8) + side * (s * 13.5f);
            m.part();
            m.tube({a, a + V{0, 0, 7}}, {0.6f}, kWood);
            m.part();
            m.ball(a + V{0, 0, 8.6f}, {1.1f, 1.1f, 2.0f}, {Stuff::Plain, 0xe8963a}, 0.3f);
        }
    if (v) {
        fir(m, -16, 31, 15);
        fir(m, -10, 35, 11);
        bush(m, 31, -9, 3.4f);
    } else {
        bush(m, -14, 30, 3.4f);
        fir(m, 33, -14, 14);
    }
}

// A ridge tent, open towards the left or the right.
void tent(Model& m, V at, float turn, float len, float wide, float tall, Paint cloth) {
    m.at(at, turn);
    const float x = len / 2, y = wide / 2;
    m.part();
    for (const float s : {-1.0f, 1.0f}) {
        std::vector<Line> rows;
        for (int i = 0; i <= 5; ++i) {
            const float t = static_cast<float>(i) / 5;
            Line row;
            for (int j = 0; j <= 6; ++j) {
                const float u = static_cast<float>(j) / 3 - 1;
                row.push_back({u * x, s * y * (t - 0.10f * std::sin(kPi * t)),
                               tall * (1 - t) - 0.09f * tall * (1 - u * u) * (1 - t)});
            }
            rows.push_back(row);
        }
        m.sheet(rows, cloth);
    }
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        m.face({{s * x, 0, tall}, {s * x, y * 0.96f, 0}, {s * x, -y * 0.96f, 0}}, cloth);
        m.part();
        m.face({{s * (x + 0.15f), 0, tall * 0.86f}, {s * (x + 0.15f), y * 0.36f, 0}, {s * (x + 0.15f), -y * 0.36f, 0}},
               kDark);
        m.ink({{s * x, 0, tall}, {s * (x + 4), 0, 0}}, 0.35f, 0);
    }
    for (const float s : {-1.0f, 1.0f})
        for (const float u : {-0.9f, 0.0f, 0.9f})
            m.ink({{u * x, s * y * 0.7f, tall * 0.34f}, {u * x, s * (y + 2), 0}}, 0.3f, 0);
    m.at({0, 0, 0});
}

void campfire(Model& m, float x, float y) {
    for (int i = 0; i < 9; ++i)
        boulder(m, {x + 3 * std::cos(0.7f * static_cast<float>(i)), y + 3 * std::sin(0.7f * static_cast<float>(i)), 0},
                0.8f, i + 130);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.4f + 1.57f * static_cast<float>(i);
        m.part();
        m.tube({{x + 2 * std::cos(a), y + 2 * std::sin(a), 0.4f}, {x, y, 2.4f}}, {0.45f}, kWood);
    }
    for (const auto& [r, h, c] : {std::tuple{1.7f, 6.0f, 0xdd6f2au}, std::tuple{1.0f, 4.2f, 0xf6c34au}}) {
        m.part();
        m.tube(bend({{x + (r < 1.5f ? 0.9f : 0), y + (r < 1.5f ? 0.9f : 0), 0.8f},
                     {x + 0.4f, y + 0.4f, h * 0.5f},
                     {x + 0.2f, y - 0.2f, h}}),
               {r, r * 0.8f, 0.1f}, {Stuff::Plain, c});
    }
}

// A round pavilion with a banner.
void pavilion(Model& m, float x, float y, float r, Paint cloth) {
    m.part();
    m.drum({x, y, 0}, r, r * 0.94f, r * 0.75f, {Stuff::Cloth, 0xdccba2}, 12, false);
    m.part();
    m.cone({x, y, r * 0.72f}, r * 1.16f, r * 1.0f, cloth, 12);
    m.at({x, y, 0}, -kPi / 4);
    opening(m, 0, r * 0.99f, 0, 0, r * 0.5f, r * 0.66f, false);
    m.at({0, 0, 0});
    flag(m, {x, y, r * 1.68f}, 6, cloth);
}

void camp(Model& m, std::uint32_t color, int v) {
    const Paint cloth = mainOf(Stuff::Cloth, color), plain{Stuff::Cloth, 0xd3c199};
    if (v == 0) {
        tent(m, {-13, -13, 0}, 0, 17, 13, 10.5f, cloth);
        tent(m, {13, -16, 0}, kQuarter, 16, 13, 10.5f, plain);
        tent(m, {-19, 10, 0}, 0, 15, 12, 9.5f, plain);
        campfire(m, 3, 7);
        tent(m, {20, 7, 0}, kQuarter, 15, 12, 9.5f, cloth);
        for (const V a : {V{-6, 12, 0}, V{8, 16, 0}}) { // logs to sit on
            m.part();
            m.tube({a, a + V{6, a.x < 0 ? 3.0f : -2.0f, 0}}, {1.1f}, kWood);
        }
        crates(m, -5, -4, 0, 21);
        fir(m, -27, -6, 15);
        fir(m, 28, -7, 14);
        fir(m, 2, -29, 16);
        bush(m, -9, 23, 2.6f);
    } else {
        pavilion(m, 0, -12, 12, cloth);
        for (const V a : {V{-26, -10, 0}, V{-25, 6, 0}, V{-16, 21, 0}}) tent(m, a, 0, 12, 10, 8, plain);
        for (const V a : {V{22, -14, 0}, V{25, 2, 0}, V{20, 17, 0}}) tent(m, a, kQuarter, 12, 10, 8, plain);
        campfire(m, 0, 12);
        // A palisade of sharpened stakes, open in front.
        for (int i = 0; i < 74; ++i) {
            const float a = kPi / 4 + 0.32f + (2 * kPi - 0.64f) * static_cast<float>(i) / 73, r = 39;
            const V at{r * std::cos(a), r * std::sin(a), 0};
            const float h = 6.4f + 1.4f * m.chance(i + 160);
            m.part();
            m.drum(at, 1.25f, 1.15f, h, kWood, 7, false);
            m.cone(at + V{0, 0, h}, 1.15f, 2, {Stuff::Wood, 0xb08a5c}, 7);
        }
        flag(m, {15.5f, 35, 0}, 16, cloth);
        flag(m, {35, 15.5f, 0}, 16, cloth);
    }
}

void mine(Model& m, std::uint32_t color) {
    const Paint rock = mainOf(Stuff::Rock, color);
    const V side{0.7071f, -0.7071f, 0}, out{0.7071f, 0.7071f, 0};
    const float front = 10;
    outcrop(m, 37, 34, front, 560, rock);
    mouth(m, front + 3.6f, 13, 15);
    // The timber frame.
    const auto beam = [&](V a, V b, float r) {
        m.part();
        m.tube({a, b}, {r}, {Stuff::Wood, 0x8f6a45});
    };
    for (const float d : {4.4f, 9.5f}) {
        const V c = out * (front + d);
        beam(c - side * 7.4f, c - side * 6.4f + V{0, 0, 15}, 1.2f);
        beam(c + side * 7.4f, c + side * 6.4f + V{0, 0, 15}, 1.2f);
        beam(c - side * 9 + V{0, 0, 15.6f}, c + side * 9 + V{0, 0, 15.6f}, 1.3f);
    }
    for (const float s : {-6.4f, 0.0f, 6.4f})
        beam(out * (front + 3) + side * s + V{0, 0, 17}, out * (front + 11.5f) + side * s + V{0, 0, 17}, 0.9f);
    // Rails and a cart of ore.
    for (float d = 5; d < 31; d += 2.6f)
        beam(out * (front + d) - side * 3.4f + V{0, 0, 0.2f}, out * (front + d) + side * 3.4f + V{0, 0, 0.2f}, 0.5f);
    for (const float s : {-2.2f, 2.2f}) {
        m.part();
        m.tube({out * (front + 2) + side * s + V{0, 0, 0.9f}, out * (front + 32) + side * s + V{0, 0, 0.9f}}, {0.4f},
               {Stuff::Plain, 0x77706a});
    }
    m.at(out * (front + 20), kPi / 4);
    for (const float x : {-2.6f, 2.6f})
        for (const float y : {-2.6f, 2.6f}) {
            m.part();
            m.ball({x, y, 1.9f}, {1.2f, 0.5f, 1.2f}, {Stuff::Plain, 0x5d5751});
        }
    m.part();
    m.block({-4.2f, -3.2f, 2.4f}, {8.4f, 6.4f, 4.6f}, -0.8f, kWood);
    const Paint ore{Stuff::Rock, 0xd0a23e};
    for (int i = 0; i < 9; ++i) {
        const int row = i / 3;
        m.part();
        m.ball({-3.0f + 3 * static_cast<float>(i % 3), -2.0f + 2 * static_cast<float>(row), 7.4f + (i == 4 ? 1.4f : 0)},
               {1.7f, 1.5f, 1.5f}, ore, 0.5f);
    }
    m.at({0, 0, 0});
    // A heap, tools and a lantern by the entrance.
    for (int i = 0; i < 12; ++i) {
        const float a = 2.4f * static_cast<float>(i), d = 5.5f * std::sqrt(static_cast<float>(i) / 12);
        boulder(m,
                out * (front + 17) + side * -19 + V{d * std::cos(a), d * std::sin(a), std::max(0.0f, 3.2f - d * 0.6f)},
                2.1f, i + 230, i % 4 ? rock : ore);
    }
    crates(m, 30, 2, 0, 33);
    const V post = out * (front + 13) + side * 10.5f;
    beam(post, post + V{0, 0, 8}, 0.5f);
    m.part();
    m.ball(post + V{0.4f, 0.4f, 8.6f}, {1.1f, 1.1f, 1.4f}, {Stuff::Plain, 0xf0c050});
    fir(m, -8, 30, 13);
}

void stones(Model& m, std::uint32_t color, int v) {
    const Paint rock = mainOf(Stuff::Rock, color), grass{Stuff::Leaf, 0x6d7a42};
    const auto menhir = [&](V at, float turn, float w, float h, int n) {
        m.at(at, turn);
        m.part();
        Line low, mid, top;
        const auto ring = [&](float k, float z, float shift) {
            Line l;
            for (int i = 0; i <= 8; ++i) {
                const float a = 2 * kPi * static_cast<float>(i % 8) / 8 + 0.39f,
                            r = 1 + 0.22f * (m.chance(n * 9 + i % 8 + static_cast<int>(z)) - 0.5f);
                l.push_back({w * k * r * std::cos(a) + shift, w * 0.55f * k * r * std::sin(a),
                             z + (z > h * 0.8f ? (m.chance(n + i % 8) - 0.5f) * h * 0.04f : 0)});
            }
            return l;
        };
        const float lean = (m.chance(n + 700) - 0.5f) * h * 0.12f;
        const Line crown = ring(0.74f, h, lean);
        m.sheet({crown, ring(0.94f, h * 0.55f, lean * 0.5f), ring(1.06f, 0, 0)}, rock, true);
        m.face(Line(crown.begin(), crown.end() - 1), rock);
        m.at({0, 0, 0});
    };
    if (v == 0) {                         // a ring, some of it still capped
        static constexpr int kCount = 12; // static: MSVC wants it captured otherwise
        const auto spot = [](int i) {
            const float a = 0.26f + 2 * kPi * static_cast<float>(i) / kCount;
            return V{33 * std::cos(a), 33 * std::sin(a), 0};
        };
        for (int i = 0; i < kCount; ++i) {
            const float a = 0.26f + 2 * kPi * static_cast<float>(i) / kCount;
            if (i == 2) { // one has fallen
                m.part();
                m.tube({spot(i) + V{-6, 4, 1.6f}, spot(i) + V{8, 1, 1.6f}}, {2.6f, 2.8f, 2.0f}, rock, 0.7f);
                continue;
            }
            menhir(spot(i), a + kQuarter, 4, 17 + (i > 4 && i < 10 ? 0.0f : 3 * m.chance(i)) - (i == 11 ? 7.0f : 0.0f),
                   i);
        }
        for (int i = 5; i < 9; ++i) { // lintels
            const V a = spot(i), b = spot(i + 1), mid = (a + b) * 0.5f;
            m.at(mid + V{0, 0, 16.6f}, std::atan2(b.y - a.y, b.x - a.x));
            m.part();
            m.box({-9.4f, -2.4f, 0}, {18.8f, 4.8f, 4}, rock);
            m.at({0, 0, 0});
        }
        for (const float s : {-1.0f, 1.0f})
            menhir({-9.0f - 1 * s, 7.5f * s - 6, 0}, kQuarter, 3.6f, 20, 30 + static_cast<int>(s));
        m.part();
        m.box({-13, -17, 20}, {6.5f, 23, 4.4f}, rock);
        m.part();
        m.box({0, -3, 0}, {13, 7, 3.6f}, rock); // the altar
    } else {                                    // three great ones on a mound, with marks cut in them
        ground(
            m, 34,
            [](float x, float y) {
                return 7 * (1 - (x * x + y * y) / 700) + (paint::fbm(330, x / 6, y / 6) - 0.5f) * 2;
            },
            [=](V) { return grass; });
        menhir({-13, -4, 3.5f}, -0.5f, 7, 33, 50);
        menhir({6, -12, 3.5f}, 0.2f, 6.4f, 27, 60);
        menhir({9, 9, 3.5f}, -0.9f, 6, 21, 70);
        const Paint mark{Stuff::Plain, 0x6fc3b4};
        for (const V a : {V{-10.2f, 1.6f, 22}, V{9.4f, -6.6f, 19}, V{13.6f, 13, 15}}) {
            const V u{0.7071f, -0.7071f, 0}, z{0, 0, 1};
            Line loop;
            for (int i = 0; i <= 14; ++i) {
                const float t = static_cast<float>(i) * 0.7f, r = 2.2f * (1 - static_cast<float>(i) / 16);
                loop.push_back(a + u * (r * std::cos(t)) + z * (r * std::sin(t)));
            }
            m.ink(loop, 0.7f, 0.2f, mark.color);
            m.ink({a + u * 2.2f - z * 0.2f, a + u * 2.4f - z * 3, a + u * 2.1f - z * 6.5f}, 0.7f, 0.3f, mark.color);
        }
        for (int i = 0; i < 8; ++i)
            boulder(m, {25 * std::cos(0.8f * static_cast<float>(i)), 25 * std::sin(0.8f * static_cast<float>(i)), 0},
                    2.2f, i + 260, rock);
        bush(m, -24, 14, 3);
    }
}

// Nothing is lighter than a pale stone in the sun (#548): the lightest spots come down, the rest stay as they are.
void soften(std::vector<std::uint8_t>& rgba) {
    constexpr float kFrom = 145, kLess = 0.58f;
    for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
        const float high = static_cast<float>(std::max({rgba[i], rgba[i + 1], rgba[i + 2]}));
        if (high <= kFrom) continue;
        const float k = (kFrom + (high - kFrom) * kLess) / high;
        for (std::size_t q = 0; q < 3; ++q)
            rgba[i + q] = static_cast<std::uint8_t>(std::lround(static_cast<float>(rgba[i + q]) * k));
    }
}

} // namespace

Model::Picture Stamp::draw(float scale, bool parchment, std::uint32_t c, int variant, bool above, float turn,
                           const Dress& dress) const {
    if (paint || onGround || dressed) {
        Model::Picture p = paint      ? paint(scale, parchment, c, variant)
                           : onGround ? onGround(scale, parchment, c, variant, dress.ground)
                                      : dressed(scale, parchment, c, variant, dress);
        if (!parchment && dress.light == Model::Finish::Light::No) soften(p.rgba);
        return p;
    }
    Model m(11 + 7 * static_cast<std::uint32_t>(variant));
    m.lit = dress.night;
    m.fromAbove = above;
    build(m, c, variant);
    if (dress.lantern) doorLanterns(m, dress.lantern);
    Model::Finish f = finish;
    f.weather = dress.weather;
    if (dress.bare) f.ground = 0;
    f.light = dress.light;
    f.windows = dress.windows;
    f.parchment = parchment;
    f.above = above;
    f.turn = turn;
    Model::Picture p = m.draw(scale, f);
    if (!parchment && f.light == Model::Finish::Light::No) soften(p.rgba);
    return p;
}

Model::Box Stamp::bounds(int variant, bool above, float turn) const {
    if (!build) return {};
    Model m(11 + 7 * static_cast<std::uint32_t>(variant));
    build(m, color, variant);
    Model::Finish f = finish;
    f.above = above;
    f.turn = turn;
    return m.bounds(f);
}

Model::Box Stamp::plan(int variant) const {
    if (!build) return {};
    Model m(11 + 7 * static_cast<std::uint32_t>(variant));
    build(m, color, variant);
    return m.plan();
}

const std::vector<Stamp>& places() {
    static const std::vector<Stamp> all = {
        {"village", "Village", 3, 0x8d4934, [](Model& m, std::uint32_t c, int v) { village(m, c, v); }, {}, nullptr},
        {"town",
         "Town",
         3,
         0x8d4934,
         [](Model& m, std::uint32_t c, int v) { v == 0   ? townOne(m, c)
                                                : v == 1 ? townTwo(m, c)
                                                         : townThree(m, c); },
         {},
         nullptr},
        {"city", "City", 2, 0x8d4934, [](Model& m, std::uint32_t c, int v) { city(m, c, v); }, {}, nullptr},
        {"castle",
         "Castle",
         2,
         0x3d6965,
         [](Model& m, std::uint32_t c, int v) { v == 0 ? castleOne(m, c) : castleTwo(m, c); },
         {},
         nullptr},
        {"tower", "Tower", 3, 0x4c597e, [](Model& m, std::uint32_t c, int v) { towerStamp(m, c, v); }, {}, nullptr},
        {"port",
         "Port",
         2,
         0x8d4934,
         [](Model& m, std::uint32_t c, int v) { port(m, c, v); },
         {false, 0, 0, 1, 0},
         nullptr},
        {"temple", "Temple", 2, 0x8d5340, [](Model& m, std::uint32_t c, int v) { temple(m, c, v); }, {}, nullptr},
        {"ruins", "Ruins", 3, 0x58613a, [](Model& m, std::uint32_t c, int v) { ruins(m, c, v); }, {}, nullptr},
        {"cave",
         "Cave entrance",
         2,
         0x787269,
         [](Model& m, std::uint32_t c, int v) { cave(m, c, v); },
         {false, 1.5f, 1, 1, 0},
         nullptr},
        {"camp", "Camp", 2, 0x883f35, [](Model& m, std::uint32_t c, int v) { camp(m, c, v); }, {}, nullptr},
        {"mine",
         "Mine",
         1,
         0x786f63,
         [](Model& m, std::uint32_t c, int) { mine(m, c); },
         {false, 1.5f, 1, 1, 0},
         nullptr},
        {"stones",
         "Standing stones",
         2,
         0x7e7a72,
         [](Model& m, std::uint32_t c, int v) { stones(m, c, v); },
         {false, 1, 1, 1, 0},
         nullptr},
        // For the maps of a whole realm (#555).
        {"walledtown", "Walled town", 2, 0x944537, nullptr, {}, nullptr, nullptr, walledTown},
        {"palisadetown", "Palisade town", 2, 0x9b3c42, nullptr, {}, nullptr, nullptr, palisadeTown},
        {"towercity", "Towered city", 2, 0xa8683a, nullptr, {}, nullptr, nullptr, towerCity},
        {"spirecastle", "Spired castle", 2, 0x475d8a, nullptr, {}, nullptr, nullptr, spireCastle},
        {"darkcastle", "Dark castle", 2, 0x543e71, nullptr, {}, nullptr, nullptr, darkCastle},
        {"hamlet", "Hamlet", 3, 0x8e4a3c, nullptr, {}, nullptr, nullptr, hamlet},
        {"farmstead", "Farmstead", 2, 0x4c6e50, nullptr, {}, nullptr, nullptr, farmstead},
        {"bogvillage", "Bog village", 2, 0x814f3b, nullptr, {}, nullptr, nullptr, bogVillage},
        {"hutvillage", "Huts", 3, 0xaf8943, nullptr, {}, nullptr, nullptr, hutVillage},
        {"loggingtown", "Logging town", 2, 0x694535, nullptr, {}, nullptr, nullptr, loggingTown},
        {"domedtown", "Domed town", 2, 0x425486, nullptr, {}, nullptr, nullptr, domedTown},
        {"opencrater", "Open crater", 2, 0x74624f, nullptr, {}, nullptr, nullptr, openCrater},
        {"paletower", "Pale tower", 2, 0x556d9b, nullptr, {}, nullptr, nullptr, paleTower},
        {"jungleruins", "Jungle ruins", 3, 0x8a8a6a, nullptr, {}, nullptr, nullptr, jungleRuins},
        {"lostcity", "Lost city", 3, 0x9a7a56, nullptr, {}, nullptr, nullptr, lostCity},
        {"brokenkeep", "Broken keep", 2, 0x77756f, nullptr, {}, nullptr, nullptr, brokenKeep},
        {"dragonbones", "Dragon bones", 2, 0xb4b1a7, dragonBones, {}, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
