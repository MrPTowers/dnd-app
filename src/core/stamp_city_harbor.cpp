// Harbor and walls for city maps (#263): docks, shipyards, cranes, lighthouses, gatehouses, towers, bridges and canals.
// What stands at the water has it at its front; bridges and canals run from back to front.

#include "core/stamp_city_parts.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;
constexpr Paint kPlank{Stuff::Plain, 0xa9845a}, kPave{Stuff::Stone, 0xc4b69c};

// Boards between two corners, lying across y, or across x.
void boards(Model& m, float x0, float y0, float x1, float y1, float z, Paint p, bool acrossY = true) {
    m.part();
    m.box({x0, y0, z - 1.2f}, {x1 - x0, y1 - y0, 1.2f}, p);
    const float from = acrossY ? y0 : x0, to = acrossY ? y1 : x1;
    for (float d = from + 3; d < to - 1; d += 3)
        if (acrossY)
            m.ink({{x0 + 0.3f, d, z + 0.05f}, {x1 - 0.3f, d, z + 0.05f}}, 0.4f, 0);
        else
            m.ink({{d, y0 + 0.3f, z + 0.05f}, {d, y1 - 0.3f, z + 0.05f}}, 0.4f, 0);
}

void pile(Model& m, float x, float y, float top) { // a post in the water
    m.part();
    m.drum({x, y, -4}, 1.2f, 1.2f, top + 4, kWood, 10);
}

// A hull along y, its bow at the front. Its planks go up to `planked` of its height; above that, only ribs.
void hull(Model& m, float len, float wide, float tall, float z, float planked, Paint p) {
    constexpr int kAlong = 16, kAround = 10;
    const auto half = [&](float s) { // how wide it is at `s`, 0 at the stern to 1 at the bow
        return wide / 2 *
               (s < 0.4f ? 0.72f + 0.28f * std::sin(s / 0.4f * kPi / 2) : std::cos((s - 0.4f) / 0.6f * kPi / 2));
    };
    const auto spot = [&](float s, float t) { // t from -1 to 1, around from one side to the other
        const float a = t * kPi / 2, up = tall * (1 + 0.5f * (s - 0.4f) * (s - 0.4f));
        return V{(half(s) + 0.05f) * std::sin(a), len * (s - 0.5f), z + up * (1 - std::cos(a))};
    };
    const float edge = 2 / kPi * std::acos(1 - planked);
    std::vector<Line> rows;
    for (int i = 0; i <= kAlong; ++i) {
        Line row;
        for (int j = 0; j <= kAround; ++j)
            row.push_back(spot(static_cast<float>(i) / kAlong, edge * (2 * static_cast<float>(j) / kAround - 1)));
        rows.push_back(std::move(row));
    }
    m.part();
    m.sheet(rows, p);
    m.face(rows.front(), p); // the stern
    if (planked > 0.95f) return;
    for (int i = 0; i <= 5; ++i) {
        const float s = 0.02f + 0.17f * static_cast<float>(i);
        for (const float side : {-1.0f, 1.0f}) {
            Line rib;
            for (int j = 0; j <= 4; ++j) rib.push_back(spot(s, side * (edge + (1 - edge) * static_cast<float>(j) / 4)));
            m.part();
            m.tube(rib, {0.75f}, {Stuff::Wood, 0xb08a58});
        }
    }
}

void boat(Model& m, V at, float turn) {
    m.at(at, turn);
    hull(m, 15, 6, 3.2f, 0.2f, 1, {Stuff::Wood, 0x96663e});
    m.part();
    for (const float y : {-3.4f, 0.8f}) m.box({-2.5f, y, 1}, {5, 1.4f, 1.6f}, kPlank);
    m.at({0, 0, 0});
}

void cityDock(Model& m, std::uint32_t color, int variant) {
    const Paint main = mainOf(variant == 2 ? Stuff::Stone : Stuff::Plain, color);
    if (variant == 2) { // a stone quay with stairs down to the water
        const Paint stone{Stuff::Stone, 0xb5a792};
        m.part();
        m.box({-26, -8, -3}, {52, 16, 7}, stone);
        m.part();
        m.box({-26.6f, -8.6f, 4}, {53.2f, 17.2f, 0.8f}, stone);
        for (int i = 0; i < 4; ++i) {
            m.part();
            const auto k = static_cast<float>(i);
            m.box({4 + 3 * k, 8, -3}, {3, 4.6f, 7 - 1.7f * k}, kPave);
        }
        for (const float x : {-22.0f, -8.0f, 22.0f}) { // posts to tie ships to
            m.part();
            m.drum({x, 5.6f, 4.8f}, 1.3f, 1, 2.6f, kIron, 12);
        }
        crates(m, -15, -3, 4.8f, 6);
        crates(m, 14, -4, 4.8f, 3);
        boat(m, {-15, 13, 0}, kPi / 2);
        return;
    }
    const float end = variant == 1 ? 22 : 26;
    for (float y = -22; y <= end; y += 11)
        for (const float x : {-5.2f, 5.2f}) pile(m, x, std::min(y, end - 1), 6);
    boards(m, -5.4f, -26, 5.4f, end, 4.4f, main);
    if (variant == 1) { // with a cross piece at its end
        for (const float x : {-19.0f, -8.0f, 8.0f, 19.0f}) pile(m, x, 31, 6);
        boards(m, -20.6f, 20.6f, 20.6f, 31.4f, 4.6f, main, false);
        crates(m, -13, 25, 4.6f, 5);
        boat(m, {12.6f, 10, 0}, 0);
        return;
    }
    crates(m, 1.6f, 15, 4.4f, 3);
    boat(m, {-10.6f, 4, 0}, kPi);
}

void cityShipyard(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color), timber{Stuff::Wood, 0xa57f55};
    // The slipway, down to the water at its front.
    m.part();
    m.face({{-11, -26, 2.4f}, {11, -26, 2.4f}, {11, 32, 0.4f}, {-11, 32, 0.4f}}, kPlank);
    for (const float x : {-11.0f, 11.0f}) m.face({{x, -26, 2.4f}, {x, 32, 0.4f}, {x, 32, 0}, {x, -26, 0}}, kWood);
    m.face({{-11, 32, 0.4f}, {11, 32, 0.4f}, {11, 32, 0}, {-11, 32, 0}}, kWood);
    m.face({{-11, -26, 2.4f}, {11, -26, 2.4f}, {11, -26, 0}, {-11, -26, 0}}, kWood);
    for (float y = -22; y < 31; y += 4) {
        const float z = 2.45f - (y + 26) * 2 / 58;
        m.ink({{-10.6f, y, z}, {10.6f, y, z}}, 0.4f, 0);
    }
    if (variant == 0) { // a ship half done, and the workshop beside it
        hull(m, 46, 17, 13, 3, 0.55f, timber);
        m.at({26, -9, 0}, kPi / 2);
        m.gable({-13, -8, 0}, {26, 16, 8}, 7, 1.3f, kWood, roof);
        for (const float x : {-6.0f, 5.0f}) hole(m, Front, 8, x, 0, 5.4f, 6, false, kDark);
        for (const Side s : {Right, Left}) hole(m, s, 13, 0, 0, 5, 6, true, kDoor);
        m.at({0, 0, 0});
        for (int i = 0; i < 5; ++i) { // timber, stacked
            m.part();
            const auto k = static_cast<float>(i % 3);
            const float lift = i < 3 ? 0.0f : 2.1f;
            const float x = 21 + 2.5f * k + (i < 3 ? 0.0f : 1.2f);
            m.tube({{x, 9, 1.2f + lift}, {x, 23, 1.2f + lift}}, {1.2f}, timber);
        }
        return;
    }
    // Under a long roof on posts, the bow looking out.
    hull(m, 44, 16, 11, 3, 0.75f, timber);
    for (const float y : {-26.0f, -11.0f, 4.0f})
        for (const float x : {-13.0f, 13.0f}) post(m, x, y, 17, 2);
    m.part();
    m.box({-14, -28, 0}, {28, 1.4f, 17}, kWood);
    m.at({0, -11, 0}, kPi / 2);
    m.gable({-17, -14, 16.4f}, {33, 28, 1}, 11, 1.6f, kWood, roof);
    m.at({0, 0, 0});
    crates(m, 18, 6, 0, 4);
}

void load(Model& m, V tip, float down) { // a rope with a crate on it
    m.ink({tip, tip + V{0, 0, -down}}, 0.5f, 0);
    m.ink({tip + V{0, 0, -down + 2.4f}, tip + V{-1.6f, 0, -down}}, 0.4f, 0);
    m.ink({tip + V{0, 0, -down + 2.4f}, tip + V{1.6f, 0, -down}}, 0.4f, 0);
    m.part();
    m.box({tip.x - 2, tip.y - 2, tip.z - down - 4}, {4, 4, 4}, {Stuff::Wood, 0xb08a58});
}

void cityCrane(Model& m, std::uint32_t color, int variant) {
    if (variant == 0) { // a big one in a house that turns, with a wheel to walk in
        const Paint roof = mainOf(Stuff::Tiles, color);
        m.part();
        m.drum({0, 0, 0}, 11, 10, 8, kStone, 24);
        hole(m, Front, 10.8f, 0, 0, 3.4f, 5.6f, true, kDoor);
        m.at({0, 0, 0}, kPi / 2);
        m.gable({-9, -6.5f, 8}, {18, 13, 13}, 8, 1.2f, kWood, roof);
        m.at({0, 0, 0});
        wheel(m, 6.7f, 14.4f, 7, 3, 3, 0.4f);
        m.part();
        m.tube({{0, 4, 17}, {0, 24, 33}}, {1.5f, 1.1f}, {Stuff::Wood, 0xa57f55});
        m.part();
        m.tube({{0, 9, 12}, {0, 17, 27}}, {1}, {Stuff::Wood, 0xa57f55});
        load(m, {0, 24, 32.4f}, 19);
        return;
    }
    // A mast with an arm, on a wooden floor.
    const Paint beam = mainOf(Stuff::Wood, color);
    boards(m, -7, -7, 7, 7, 1.8f, kPlank);
    m.part();
    m.box({-1.4f, -1.4f, 1.8f}, {2.8f, 2.8f, 24}, beam);
    m.part();
    m.tube({{0, -5, 21}, {0, 17, 25.6f}}, {1.3f, 1}, beam);
    m.part();
    m.tube({{0, 0, 11}, {0, 9, 23.6f}}, {0.9f}, beam);
    m.part();
    m.box({-2.4f, -7, 17.6f}, {4.8f, 4, 4.4f}, kStone); // the counterweight
    m.part();
    m.drum({4.4f, 2, 1.8f}, 1.6f, 1.6f, 3.4f, kWood, 12);
    load(m, {0, 17, 25}, 15);
}

void lantern(Model& m, float z, float r, Paint roof) { // a light under a roof of its own
    m.part();
    m.drum({0, 0, z}, r * 1.7f, r * 1.7f, 1.2f, kStone, 24);
    m.part();
    m.drum({0, 0, z + 1.2f}, r, r, 6.2f, {Stuff::Plain, 0xf6cf62, false, m.lit ? 1.0f : 0.0f}, 12, false);
    for (int i = 0; i < 8; ++i) {
        const float a = kPi / 4 * static_cast<float>(i);
        const V p{(r + 0.1f) * std::cos(a), (r + 0.1f) * std::sin(a), z + 1.2f};
        m.ink({p, p + V{0, 0, 6.2f}}, 0.5f, 0);
    }
    m.part();
    m.cone({0, 0, z + 7.2f}, r * 1.5f, r * 1.7f, roof, 16);
}

void cityLighthouse(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color);
    if (variant == 0) { // round and banded
        m.part();
        m.drum({0, 0, 0}, 13, 12.4f, 4, kStone, 28);
        constexpr float kTall = 40, kLow = 7.4f, kHigh = 4.8f;
        for (int i = 0; i < 5; ++i) {
            const float a = static_cast<float>(i) / 5, b = static_cast<float>(i + 1) / 5;
            m.part();
            m.drum({0, 0, 4 + kTall * a}, kLow + (kHigh - kLow) * a, kLow + (kHigh - kLow) * b, kTall / 5,
                   i % 2 ? mainOf(Stuff::Plaster, color) : Paint{Stuff::Plaster, 0xe6dcc6}, 24, false);
        }
        hole(m, Front, 7.4f, 0, 4, 3.8f, 6.6f, true, kDoor);
        for (const Side s : {Front, Right, Back, Left}) hole(m, s, 5.9f, 0, 27, 1.9f, 3.6f, true);
        lantern(m, 4 + kTall, 3.6f, roof);
        return;
    }
    // Square, of stone in steps, with the keeper's house at its side.
    body(m, {15, 1, 0}, {15, 13, 7, 6.5f}, roof);
    m.at({0, 0, 0});
    m.part();
    m.block({-9, -9, 0}, {18, 18, 20}, 1, kStone);
    m.part();
    m.block({-6.4f, -6.4f, 20}, {12.8f, 12.8f, 17}, 0.8f, kStone);
    hole(m, Front, 8.9f, 0, 0, 4, 7, true, kDoor);
    for (const Side s : {Front, Right, Back, Left}) hole(m, s, 6.2f, 0, 26, 2, 4, true);
    lantern(m, 37, 4.2f, roof);
}

void portcullis(Model& m, Side s, float off, float w, float h) { // a dark way through, with its grate half up
    hole(m, s, off, 0, 0, w, h, true, kDark);
    const float d = (s == Back ? -1.0f : 1.0f) * (off + 0.4f);
    for (int i = 0; i < 4; ++i) {
        const float x = w * (static_cast<float>(i) - 1.5f) * 0.22f;
        m.ink({{x, d, h * 0.45f}, {x, d, h * 0.86f}}, 0.45f, 0, 0x8d8a84);
    }
    m.ink({{-w * 0.42f, d, h * 0.6f}, {w * 0.42f, d, h * 0.6f}}, 0.45f, 0, 0x8d8a84);
}

void cityGatehouse(Model& m, std::uint32_t color, int variant) {
    if (variant == 0) { // between two round towers
        const Paint stone = mainOf(Stuff::Stone, color);
        m.part();
        m.box({-10, -8, 0}, {20, 16, 19}, stone);
        m.teeth({-10, -8, 0}, {20, 16, 19}, 2.8f, 2.6f, stone);
        for (const float x : {-14.0f, 14.0f}) {
            m.at({x, 0, 0});
            m.part();
            m.drum({0, 0, 0}, 8.4f, 7.6f, 26, stone, 24, false);
            m.part();
            m.drum({0, 0, 26}, 8.6f, 8.6f, 2, stone, 24);
            m.ringTeeth({0, 0, 28}, 8.6f, 8, 2.8f, stone);
            for (const Side s : {Front, Back, x < 0 ? Left : Right}) hole(m, s, 8, 0, 13, 1.9f, 4.4f, true);
            flag(m, {0, 0, 28}, 9, {Stuff::Cloth, 0x9c3a2b});
        }
        m.at({0, 0, 0});
        for (const Side s : {Front, Back}) portcullis(m, s, 8, 8.6f, 12);
        return;
    }
    const Paint stone = mainOf(Stuff::Stone, color); // one tall tower with a roof, a lower part at each side
    m.part();
    m.box({-15, -6, 0}, {30, 12, 14}, stone);
    m.teeth({-15, -6, 0}, {30, 12, 14}, 2.6f, 2.4f, stone);
    m.part();
    m.box({-9, -8.5f, 0}, {18, 17, 25}, stone);
    m.part();
    m.box({-9.8f, -9.3f, 25}, {19.6f, 18.6f, 6}, kPlaster);
    hip(m, 9.8f, 9.3f, 31.6f, 12, kSlate);
    for (const Side s : {Front, Back}) {
        portcullis(m, s, 8.5f, 8, 11.6f);
        for (const float x : {-4.0f, 4.0f}) hole(m, s, 8.5f, x, 17, 2, 4.4f, true);
        for (const float x : {-5.0f, 0.0f, 5.0f}) hole(m, s, 9.3f, x, 26.6f, 2.2f, 3, false);
    }
    for (const Side s : {Right, Left})
        for (const float y : {-4.0f, 4.0f}) hole(m, s, 9.8f, y, 26.6f, 2.2f, 3, false);
}

void cityTower(Model& m, std::uint32_t color, int variant) {
    if (variant == 0) { // round, open at the top
        const Paint stone = mainOf(Stuff::Stone, color);
        m.part();
        m.drum({0, 0, 0}, 8.6f, 7.6f, 23, stone, 24, false);
        m.part();
        m.drum({0, 0, 23}, 8.8f, 8.8f, 2, stone, 24);
        m.ringTeeth({0, 0, 25}, 8.8f, 8, 2.8f, stone);
        for (const Side s : {Front, Right, Back, Left}) hole(m, s, 8, 0, 11, 1.9f, 4.4f, true);
        return;
    }
    if (variant == 1) { // round, under a pointed roof
        roundTower(m, {0, 0, 0}, 7.6f, 22, 14, mainOf(Stuff::Stone, color), kSlate);
        for (const Side s : {Front, Right, Back, Left}) hole(m, s, 7.6f, 0, 12, 1.9f, 4.4f, true);
        return;
    }
    const Paint stone = mainOf(Stuff::Stone, color); // square
    m.part();
    m.block({-8, -8, 0}, {16, 16, 23}, 0.5f, stone);
    m.part();
    m.box({-8.4f, -8.4f, 23}, {16.8f, 16.8f, 2}, stone);
    m.teeth({-8.4f, -8.4f, 23}, {16.8f, 16.8f, 2}, 2.8f, 2.8f, stone);
    for (const Side s : {Front, Right, Back, Left}) hole(m, s, 7.8f, 0, 12, 1.9f, 4.4f, true);
}

// Stone arches along y, `wide` from side to side, its road rising by `rise` in the middle.
void arches(Model& m, float half, float wide, float low, float rise, Paint stone) {
    constexpr int kSteps = 28;
    const float x = wide / 2, step = 2 * half / kSteps;
    const auto road = [&](float y) { return low + rise * std::cos(y / half * kPi / 2); };
    const auto under = [&](float y) {
        const float t = (std::fabs(y) - half * 0.43f) / (half * 0.31f);
        return std::fabs(t) < 1 ? (low + rise * 0.55f - 1.4f) * std::sqrt(1 - t * t) : -2;
    };
    for (const float s : {-1.0f, 1.0f}) {
        m.part();
        for (int i = 0; i < kSteps; ++i) {
            const float a = -half + step * static_cast<float>(i), b = a + step;
            const float ta = road(a) + 2.6f, tb = road(b) + 2.6f, in = s * (x - 1.4f);
            m.face({{s * x, a, ta}, {s * x, b, tb}, {s * x, b, under(b)}, {s * x, a, under(a)}}, stone);
            m.face({{s * x, a, ta}, {s * x, b, tb}, {in, b, tb}, {in, a, ta}}, stone);
            m.face({{in, a, ta}, {in, b, tb}, {in, b, road(b)}, {in, a, road(a)}}, stone);
        }
    }
    m.part();
    for (int i = 0; i < kSteps; ++i) {
        const float a = -half + step * static_cast<float>(i), b = a + step;
        m.face({{-x + 1.4f, a, road(a)}, {-x + 1.4f, b, road(b)}, {x - 1.4f, b, road(b)}, {x - 1.4f, a, road(a)}},
               kPave);
    }
}

void cityBridge(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    if (variant == 0) {
        arches(m, 27, 14, 2, 8, stone);
        return;
    }
    // With houses along both sides, a street between them.
    arches(m, 29, 34, 5, 1.6f, stone);
    static constexpr std::uint32_t kRoofs[] = {0xa8482a, 0x9c5530, 0x8a4a30};
    for (int i = 0; i < 6; ++i) {
        if (i == 5) continue; // a gap to look out over the water
        const float side = i % 2 ? 1.0f : -1.0f, y = -18.4f + 18.4f * std::floor(static_cast<float>(i) / 2);
        body(m, {side * 11.4f, y, 5.8f}, {16, 10, 6.4f, 6.5f, false, i % 3 == 0 ? 5.5f : 0.0f},
             {Stuff::Tiles, kRoofs[i % 3]}, side * kPi / 2);
    }
    m.at({0, 0, 0});
}

void cityWoodBridge(Model& m, std::uint32_t color, int) {
    for (const float y : {-16.0f, 0.0f, 16.0f})
        for (const float x : {-5.4f, 5.4f}) pile(m, x, y, 4);
    boards(m, -6, -27, 6, 27, 5, mainOf(Stuff::Plain, color));
    for (const float x : {-5.6f, 5.6f}) wall(m, {x, -27, 5}, {x, 27, 5}, {2.6f}, 0.8f, {Stuff::Wood, 0x96704a});
}

// An old drawbridge along y that stays down: piles and planks, and toward the front two winch towers whose chains
// hang slack to the far end of the leaf.
void cityDrawbridge(Model& m, std::uint32_t color, int) {
    const Paint planks = mainOf(Stuff::Plain, color), rail{Stuff::Wood, 0x7c5c40};
    constexpr float kHalf = 9, kEnd = 40, kTowers = 20, kTip = -12, kDeck = 5;
    for (const float y : {-34.0f, -23.0f, -13.5f, 33.0f})
        for (const float x : {-kHalf + 0.8f, kHalf - 0.8f}) pile(m, x, y, kDeck - 1);
    // The fixed parts, and the leaf between them, which is a little narrower and lies in iron edges.
    boards(m, -kHalf, -kEnd, kHalf, kTip - 0.6f, kDeck, planks);
    boards(m, -kHalf, kTowers - 2, kHalf, kEnd, kDeck, planks);
    boards(m, -kHalf + 0.8f, kTip + 0.4f, kHalf - 0.8f, kTowers - 2.6f, kDeck, mainOf(Stuff::Plain, color));
    for (const float y : {kTip - 0.2f, kTowers - 2.4f}) {
        m.part();
        m.box({-kHalf, y - 0.6f, kDeck - 1}, {2 * kHalf, 1.2f, 1.2f}, kIron);
    }
    for (const float x : {-kHalf + 0.4f, kHalf - 0.4f})
        for (const auto& [from, to] : {std::pair{-kEnd, kTip - 1}, std::pair{kTowers + 5, kEnd}}) {
            wall(m, {x, from, kDeck + 1.8f}, {x, to, kDeck + 1.8f}, {1}, 0.7f, rail);
            for (float y = from + 0.6f; y <= to; y += (to - from - 1.2f) / 3) post(m, x, y, kDeck + 3.6f, 1);
        }
    for (const float side : {-1.0f, 1.0f}) { // the towers, on stone in the water
        const float x = side * (kHalf + 4.4f);
        m.part();
        m.block({x - 5, kTowers - 5, -4}, {10, 10, 11}, 0.6f, kStone);
        m.part();
        m.box({x - 3.8f, kTowers - 3.8f, 7}, {7.6f, 7.6f, 12}, {Stuff::Wood, 0x80644a});
        m.at({x, kTowers, 0});
        hole(m, Back, 3.8f, 0, 11, 2.2f, 4.4f, false);
        hole(m, Front, 3.8f, 0, 11, 2.2f, 4.4f, false);
        hole(m, side < 0 ? Left : Right, 3.8f, 0, 11, 2.2f, 4.4f, false);
        hip(m, 5, 5, 19, 7, kSlate);
        m.at({0, 0, 0});
    }
    m.part();
    m.box({-kHalf - 1, kTowers - 1, 16}, {2 * kHalf + 2, 2, 2}, kWood); // the beam between them
    for (const float x : {-kHalf + 1.6f, kHalf - 1.6f}) {
        m.part();
        Line chain;
        for (int i = 0; i <= 14; ++i) {
            const float t = static_cast<float>(i) / 14, y = kTowers - 1 + (kTip + 2 - kTowers + 1) * t;
            chain.push_back({x, y, std::max(kDeck + 0.5f, 16 + (kDeck - 15.5f) * t - 15 * t * (1 - t))});
        }
        m.ink(chain, 1.1f, 0, 0x6e4630); // rusted
        m.part();
        m.box({x - 0.7f, kTip + 1.4f, kDeck}, {1.4f, 1.4f, 1.2f}, kIron);
    }
}

// Water between stone edges, along a line; `half` is half its width.
// Its water belongs to the part that's open, so pools can run into it without a line.
constexpr Paint kCanalWater{Stuff::Water, 0x368ab8}; // comes out as the canals that are drawn with the Streets tool

void channel(Model& m, const Line& left, const Line& right, Paint stone) {
    for (std::size_t i = 0; i + 1 < left.size(); ++i)
        m.face({left[i], left[i + 1], right[i + 1], right[i]}, kCanalWater);
    for (const Line* edge : {&left, &right}) {
        const Line& other = edge == &left ? right : left;
        m.part();
        const V up{0, 0, 1.8f};
        const auto out = [&](std::size_t i) { return (*edge)[i] + unit((*edge)[i] - other[i]) * 2.6f; };
        for (std::size_t i = 0; i + 1 < edge->size(); ++i) {
            const V a = (*edge)[i], b = (*edge)[i + 1], c = out(i + 1), d = out(i);
            m.face({a + up, b + up, c + up, d + up}, stone);
            m.face({a, b, b + up, a + up}, stone);
            m.face({d, c, c + up, d + up}, stone);
        }
    }
}

void ripple(Model& m, float x, float y, float long_) {
    m.ink({{x - long_ / 2, y, 0.1f}, {x, y + 0.7f, 0.1f}, {x + long_ / 2, y, 0.1f}}, 0.5f, 0.8f, 0xcfe6ea);
}

void cityCanal(Model& m, std::uint32_t color, int variant) {
    constexpr float kHalf = 7, kLong = 22, kOver = 26; // drawn past its ends, where it's cut off (`Finish::square`)
    const Paint stone = mainOf(Stuff::Stone, color);
    if (variant == 1) { // around a corner, from the front to the right
        Line in{{kHalf, kOver, 0}}, out{{-kHalf, kOver, 0}};
        for (int i = 0; i <= 10; ++i) {
            const float a = kPi / 2 * static_cast<float>(i) / 10, c = std::cos(a), s = std::sin(a);
            in.push_back({kLong - (kLong - kHalf) * c, kLong - (kLong - kHalf) * s, 0});
            out.push_back({kLong - (kLong + kHalf) * c, kLong - (kLong + kHalf) * s, 0});
        }
        in.push_back({kOver, kHalf, 0}), out.push_back({kOver, -kHalf, 0});
        m.part();
        channel(m, in, out, stone);
        ripple(m, 0, 12, 5);
        ripple(m, 7, 2, 4);
        return;
    }
    if (variant == 2) { // a basin at its end, with stairs and a boat
        m.part();
        m.face({{-15.4f, -17.2f, 0}, {15.4f, -17.2f, 0}, {15.4f, 6, 0}, {-15.4f, 6, 0}}, kCanalWater);
        channel(m, {{-kHalf, 6, 0}, {-kHalf, kOver, 0}}, {{kHalf, 6, 0}, {kHalf, kOver, 0}}, stone);
        m.part();
        m.box({-18, -19.8f, 0}, {36, 2.6f, 1.8f}, stone);
        for (const float s : {-1.0f, 1.0f}) {
            m.part();
            m.box({s > 0 ? 15.4f : -18.0f, -17.2f, 0}, {2.6f, 23.2f, 1.8f}, stone);
            m.part();
            m.box({s > 0 ? kHalf : -18.0f, 6, 0}, {11, 2.6f, 1.8f}, stone);
        }
        for (int i = 0; i < 3; ++i) {
            m.part();
            const auto k = static_cast<float>(i);
            m.box({-15.4f + 2.2f * k, -14, 0}, {2.2f, 8, 1.5f - 0.5f * k}, kPave);
        }
        boat(m, {8, -8, 0}, 0);
        ripple(m, -3, -2, 5);
        ripple(m, 1, 13, 5);
        return;
    }
    m.part();
    channel(m, {{-kHalf, -kOver, 0}, {-kHalf, kOver, 0}}, {{kHalf, -kOver, 0}, {kHalf, kOver, 0}}, stone);
    if (variant == 3) { // a lock: two gates across it, lower water before them
        for (const float y : {-9.0f, 9.0f})
            for (const float s : {-1.0f, 1.0f}) {
                m.part();
                wall(m, {s * kHalf, y, 0}, {0, y - 3, 0}, {3.4f}, 1.2f, {Stuff::Wood, 0x96704a});
                m.part();
                m.tube({{s * 1.5f, y - 2.4f, 4}, {s * 13, y + 2.4f, 4}}, {0.8f},
                       {Stuff::Wood, 0xb08a58}); // to push it with
            }
        ripple(m, 1, 0, 5);
        return;
    }
    for (const float y : {-14.0f, -2.0f, 11.0f}) ripple(m, y > 0 ? -2.0f : 1.5f, y, 5);
}

} // namespace

const std::vector<Stamp>& cityHarbor() {
    static const Model::Finish kSimple{false, 0, 0.7f, 1, 0, 0.75f, 20}, kWet{false, 0, 0.5f, 1, 4, 0.75f, 20},
        kPiece{false, 0, 0.7f, 1, 0, 0.75f, 20, false, 22.1f};
    static const std::vector<Stamp> all = {
        {"citydock", "Dock", 3, 0x8e7456, cityDock, kWet, nullptr},
        {"cityshipyard", "Shipyard", 2, 0x744734, cityShipyard, kWet, nullptr},
        {"citycrane", "Crane", 2, 0x694938, cityCrane, kSimple, nullptr},
        {"citylighthouse", "Lighthouse", 2, 0x8d4036, cityLighthouse, kSimple, nullptr},
        {"citygatehouse", "Gatehouse", 2, 0x8e8578, cityGatehouse, kSimple, nullptr},
        {"citytower", "Wall tower", 3, 0x8e8578, cityTower, kSimple, nullptr},
        {"citybridge", "Stone bridge", 2, 0x988e7f, cityBridge, kWet, nullptr},
        {"citywoodbridge", "Wooden bridge", 1, 0x8e7456, cityWoodBridge, kWet, nullptr},
        {"citydrawbridge", "Drawbridge", 1, 0x86705a, cityDrawbridge, kWet, nullptr},
        {"citycanal", "Canal", 4, 0x988e7f, cityCanal, kPiece, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
