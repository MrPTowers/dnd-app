// Pieces to build towns and harbors from (#261): houses, towers, walls, gates, bridges and piers. Flipped, a wall runs
// the other way.

#include "core/stamp_parts.h"
#include "core/stamp_pieces.h"

#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kWallTall = 13, kWallThick = 6;

// Posts in the water, two and two, along x.
void posts(Model& m, float from, float to, float wide, float top) {
    for (float x = from; x <= to; x += 11)
        for (const float y : {-wide / 2 + 0.8f, wide / 2 - 0.8f}) {
            m.part();
            m.tube({{x, y, -5}, {x, y, top + 1.6f}}, {1.1f}, kWood);
        }
}

void planks(Model& m, V corner, V size, bool acrossX, Paint wood) {
    m.part();
    m.box(corner, size, wood);
    const float z = corner.z + size.z + 0.05f, len = acrossX ? size.x : size.y;
    for (float d = 3.4f; d < len - 1; d += 3.4f)
        if (acrossX)
            m.ink({{corner.x + d, corner.y + 0.3f, z}, {corner.x + d, corner.y + size.y - 0.3f, z}}, 0.4f, 0);
        else
            m.ink({{corner.x + 0.3f, corner.y + d, z}, {corner.x + size.x - 0.3f, corner.y + d, z}}, 0.4f, 0);
}

} // namespace

void pieceHouse(Model& m, std::uint32_t color, int variant) {
    struct Shape {
        float len, deep, tall, roof;
        bool gable; // its gable faces left, not its long side
    };
    static constexpr Shape kAll[] = {
        {24, 16, 9, 10, false}, {24, 16, 9, 10, true}, {17, 16, 16, 11, false}, {33, 15, 8, 9, false}};
    const Shape& s = kAll[variant % 4];
    const Paint roof = mainOf(Stuff::Tiles, color);
    m.at({0, 0, 0}, s.gable ? kPi / 2 : 0);
    m.gable({-s.len / 2, -s.deep / 2, 0}, {s.len, s.deep, s.tall}, s.roof, 1.6f, kPlaster, roof);
    // Turned, its other long side shows.
    const float front = s.gable ? -s.deep / 2 - 0.24f : s.deep / 2;
    opening(m, 0, front, s.len * 0.14f, 0, 3.6f, 6, true);
    if (variant == 3) opening(m, 0, front, -s.len * 0.27f, 0, 3.6f, 6, true);
    opening(m, 1, s.len / 2, 0, s.tall * (variant == 2 ? 0.95f : 0.62f), 2.6f, 3.4f, false);
    if (variant == 2) opening(m, 0, s.deep / 2, -1, s.tall * 0.62f, 2.6f, 3.4f, false);
    m.at({0, 0, 0});
}

void pieceTower(Model& m, std::uint32_t color, int variant) {
    const Paint top = mainOf(Stuff::Tiles, color);
    if (variant == 0) { // round, with a pointed roof
        m.part();
        m.drum({0, 0, 0}, 9, 7.8f, 24, kStone, 20, false);
        m.part();
        m.drum({0, 0, 24}, 8, 9.6f, 3, kStone);
        m.part();
        m.cone({0, 0, 27}, 11, 15, top, 14);
        m.at({0, 0, 0}, -kPi / 4);
        opening(m, 0, 8.4f, 0, 13, 2.2f, 5, true);
        m.at({0, 0, 0});
    } else if (variant == 1) { // round, with battlements: for corners of a wall
        m.part();
        m.drum({0, 0, 0}, 9.4f, 8.2f, 20, kStone, 20, false);
        m.part();
        m.drum({0, 0, 20}, 9.8f, 9.8f, 2.6f, top);
        m.ringTeeth({0, 0, 22.6f}, 9.8f, 8, 3, top);
        m.at({0, 0, 0}, -kPi / 4);
        opening(m, 0, 8.8f, 0, 10, 2.2f, 5, true);
        m.at({0, 0, 0});
    } else { // square, with a hipped roof
        m.part();
        m.block({-8, -8, 0}, {16, 16, 26}, 0.7f, kStone);
        m.part();
        m.at({0, 0, 0}, kPi / 4);
        m.cone({0, 0, 26}, 13, 13, top, 4);
        m.at({0, 0, 0});
        opening(m, 0, 7.6f, 0, 14, 2.4f, 5, true);
        opening(m, 1, 7.6f, 0, 14, 2.4f, 5, true);
    }
}

// Walls run along x, down to the right. A pillar at each end hides where two of them meet.
void pieceWall(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    const float half = variant == 1 ? 13.0f : 26.0f, back = -kWallThick / 2;
    if (variant == 2) { // broken down
        wall(m, {-half, 0, 0}, {half, 0, 0}, {13, 13, 11, 12, 7, 5, 3, 4, 6, 10, 12, 13}, kWallThick, stone);
        for (int i = 0; i < 6; ++i)
            boulder(m, {-2 + 3.4f * static_cast<float>(i), 6 + 4 * m.chance(i), 0}, 1.3f + 1.2f * m.chance(i + 9), i,
                    stone);
    } else {
        m.part();
        m.box({-half, back, 0}, {half * 2, kWallThick, kWallTall}, stone);
        const int n = variant == 1 ? 3 : 6;
        const float each = half * 2 / static_cast<float>(n);
        for (int i = 0; i < n; ++i)
            m.box({-half + each * (static_cast<float>(i) + 0.22f), -back - 1.8f, kWallTall}, {each * 0.56f, 1.8f, 3},
                  stone);
    }
    for (const float x : {-half, half}) {
        m.part();
        m.box({x - 2.2f, back - 1, 0}, {4.4f, kWallThick + 2, kWallTall + 3.6f}, stone);
    }
}

void pieceGate(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Stone, color);
    m.part();
    m.box({-9, -4, 0}, {18, 8, 19}, stone);
    m.teeth({-9, -4, 0}, {18, 8, 19}, 2.6f, 2.8f, stone);
    opening(m, 0, 4, 0, 0, 9, 13, true, variant ? Paint{Stuff::Wood, 0x6b4a2e} : kDark);
    if (variant) m.ink({{0, 4.3f, 0}, {0, 4.3f, 13}}, 0.6f, 0); // closed: two leaves
    for (const float x : {-12.0f, 12.0f}) {
        m.part();
        m.drum({x, 1, 0}, 6, 5.2f, 23, stone, 16, false);
        m.part();
        m.drum({x, 1, 23}, 6.4f, 6.4f, 2.2f, stone, 16);
        m.ringTeeth({x, 1, 25.2f}, 6.4f, 6, 2.6f, stone);
    }
}

void pieceBridge(Model& m, std::uint32_t color, int variant) {
    if (variant) { // of wood, on posts
        posts(m, -22, 22, 11, 7);
        m.part();
        m.box({-28, -5.5f, 6}, {56, 11, 1.6f}, mainOf(Stuff::Plain, color));
        for (float x = -24; x < 28; x += 4) m.ink({{x, -5, 7.7f}, {x, 5, 7.7f}}, 0.4f, 0);
        for (const float y : {-5.2f, 5.2f}) {
            m.part();
            m.tube({{-28, y, 11.6f}, {28, y, 11.6f}}, {0.7f}, kWood);
        }
        return;
    }
    const Paint stone = mainOf(Stuff::Stone, color); // arches of stone, humped
    const auto hump = [](float x) { return 7 + 6 * std::cos(x / 28 * kPi / 2); };
    constexpr int kSteps = 28;
    m.part();
    for (const float y : {-6.0f, 6.0f})
        for (int i = 0; i < kSteps; ++i) {
            const float a = -28 + 2 * static_cast<float>(i), b = a + 2;
            const auto under = [&](float x) { // two arches
                const float t = (std::fabs(x) - 12) / 8.5f;
                return std::fabs(t) < 1 ? 7.5f * std::sqrt(1 - t * t) : -1.5f;
            };
            m.face({{a, y, hump(a) + 2.4f}, {b, y, hump(b) + 2.4f}, {b, y, under(b)}, {a, y, under(a)}}, stone);
        }
    m.part();
    for (int i = 0; i < kSteps; ++i) {
        const float a = -28 + 2 * static_cast<float>(i), b = a + 2;
        m.face({{a, -5, hump(a)}, {b, -5, hump(b)}, {b, 5, hump(b)}, {a, 5, hump(a)}}, {Stuff::Plain, 0xb9a98c});
    }
    for (const float y : {-6.0f, 5.0f}) { // its sides
        m.part();
        for (int i = 0; i < kSteps; ++i) {
            const float a = -28 + 2 * static_cast<float>(i), b = a + 2;
            m.face({{a, y, hump(a) + 2.4f},
                    {b, y, hump(b) + 2.4f},
                    {b, y + 1, hump(b) + 2.4f},
                    {a, y + 1, hump(a) + 2.4f}},
                   stone);
            if (y < 0)
                m.face(
                    {{a, y + 1, hump(a) + 2.4f}, {b, y + 1, hump(b) + 2.4f}, {b, y + 1, hump(b)}, {a, y + 1, hump(a)}},
                    stone);
        }
    }
}

void piecePier(Model& m, std::uint32_t color, int variant) {
    const Paint wood = mainOf(Stuff::Plain, color);
    const float half = variant == 1 ? 11.5f : 23.0f;
    const auto way = [&] {
        posts(m, -half + 1.5f, half, 10, 4);
        planks(m, {-half, -5, 3}, {half * 2, 10, 1.4f}, true, wood);
    };
    if (variant < 2) return way();
    // A head across its end: the near one, or the far one for a sea that lies above.
    const bool far = variant == 3;
    const float at = far ? -half - 8.8f : half - 0.2f;
    if (!far) way();
    for (const float y : {-13.0f, 13.0f}) {
        m.part();
        m.tube({{at + 7, y, -5}, {at + 7, y, 5.6f}}, {1.1f}, kWood);
    }
    planks(m, {at, -15, 3.05f}, {9, 30, 1.4f}, false, wood);
    if (far) way();
}

} // namespace dnd::stamps
