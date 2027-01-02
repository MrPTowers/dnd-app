// Towns, castles and villages for the maps of a whole realm (#555). x runs right and nearer, y left and nearer.

#include "core/stamp_landmarks.h"

#include "core/stamp_parts.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f, kQuarter = kPi / 2;

float smooth01(float t) { return t * t * (3 - 2 * t); }

// A tower as thin as a needle, with a roof as high as you like.
void needle(Model& m, V foot, float r, float h, float spire, Paint stone, Paint top) {
    roundTower(m, foot, r, h, spire, stone, top);
}

// A square tower: `roof` 0 gives battlements.
void squareTower(Model& m, V foot, float half, float h, float roof, Paint stone, Paint top) {
    m.part();
    m.block(foot + V{-half, -half, 0}, {2 * half, 2 * half, h}, half * 0.08f, stone);
    m.part();
    const V c = foot + V{-half * 1.12f, -half * 1.12f, h};
    m.box(c, {half * 2.24f, half * 2.24f, 1.8f}, stone);
    for (const int side : {0, 1})
        for (const float t : {0.45f, 0.78f})
            opening(m, side, (side == 0 ? foot.y : foot.x) + half, side == 0 ? foot.x : foot.y, foot.z + h * t,
                    half * 0.42f, h * 0.12f, true);
    if (roof > 0) {
        m.at({foot.x, foot.y, foot.z + h + 1.8f}, kPi / 4);
        m.part();
        m.cone({0, 0, 0}, half * 1.62f, roof, top, 4);
        m.at({0, 0, 0});
        m.ink({foot + V{0, 0, h + 1.4f + roof}, foot + V{0, 0, h + 4.4f + roof}}, 0.6f, 0);
    } else
        m.teeth(c, {half * 2.24f, half * 2.24f, 1.8f}, 1.5f, 1.6f, stone);
}

// A fence of stakes through these spots, with a gap at `gate` (a part of its length, or below 0).
void stakes(Model& m, const Line& way, float gate, float high) {
    float total = 0;
    for (std::size_t i = 0; i + 1 < way.size(); ++i)
        total += std::hypot(way[i + 1].x - way[i].x, way[i + 1].y - way[i].y);
    float gone = 0;
    int n = 0;
    for (std::size_t i = 0; i + 1 < way.size(); ++i) {
        const V d = way[i + 1] - way[i];
        const float len = std::hypot(d.x, d.y);
        for (float t = 0; t < len; t += 2.3f, ++n) {
            if (gate >= 0 && std::fabs((gone + t) / total - gate) < 4.0f / total) continue;
            const V at = way[i] + d * (t / len);
            const float h = high * (0.9f + 0.25f * m.chance(n + 500));
            m.part();
            m.drum(at, 1.2f, 1.1f, h, {Stuff::Wood, 0x8a5c3a}, 6, false);
            m.cone(at + V{0, 0, h}, 1.1f, 1.8f, {Stuff::Wood, 0xb08a5c}, 6);
        }
        gone += len;
    }
}

// Roofs stacked on roofs, each a little smaller.
void pagoda(Model& m, V foot, float half, int floors, Paint top) {
    V at = foot;
    float r = half;
    for (int i = 0; i < floors; ++i) {
        const float h = r * (i ? 0.62f : 0.8f);
        m.part();
        m.box(at + V{-r * 0.78f, -r * 0.78f, 0}, {r * 1.56f, r * 1.56f, h}, {Stuff::Plaster, 0xc9a678});
        for (const int side : {0, 1})
            for (const float t : {-0.4f, 0.1f, 0.6f})
                opening(m, side, (side == 0 ? at.y : at.x) + r * 0.78f, (side == 0 ? at.x : at.y) + r * (t - 0.1f),
                        at.z + h * 0.1f, r * 0.22f, h * 0.6f, true);
        m.at({at.x, at.y, at.z + h}, kPi / 4);
        m.part();
        m.drum({0, 0, 0}, r * 1.6f, r * 0.8f, r * 0.55f, top, 4);
        m.at({0, 0, 0});
        at.z += h + r * 0.5f;
        r *= 0.72f;
    }
    m.at({at.x, at.y, at.z}, kPi / 4);
    m.part();
    m.cone({0, 0, 0}, r * 1.3f, r * 2.4f, top, 4);
    m.at({0, 0, 0});
    m.ink({at + V{0, 0, r * 2.2f}, at + V{0, 0, r * 2.2f + 4}}, 0.8f, 0);
}

void dome(Model& m, V at, float r, Paint p) {
    m.part();
    m.ball(at, {r, r, r * 1.05f}, p);
    m.part();
    m.cone(at + V{0, 0, r * 0.9f}, r * 0.22f, r * 0.9f, p, 8);
}

} // namespace

void walledTown(Model& m, std::uint32_t color, int variant) {
    const Paint red = mainOf(Stuff::Tiles, color);
    if (variant == 0) { // a square of dark walls, halls within, a great tower at the far corner
        const Paint dark{Stuff::Stone, 0x5f6e68};
        const float a = 36, b = 25;
        battlements(m, {-a, -b, 0}, {a, -b, 0}, 11, 3.4f, dark);
        battlements(m, {-a, -b, 0}, {-a, b, 0}, 11, 3.4f, dark);
        int n = 0;
        for (const House& h : {House{-4, -15, 0, 22, 10, 9, 8, red, kPlaster, false, true},
                               House{18, -14, kQuarter, 14, 11, 9, 8, red, kPlaster, true, true},
                               House{-22, 2, kQuarter, 20, 10, 8, 7.5f, red, kPlaster, false, false},
                               House{2, 3, 0, 20, 12, 11, 10, red, kPlaster, true, true},
                               House{24, 7, kQuarter, 18, 10, 8, 7.5f, red, kPlaster, false, true},
                               House{-10, 16, 0, 15, 8, 6.5f, 6, kBrown, kPlaster, true, false},
                               House{11, 16, 0, 12, 8, 6.5f, 6, red, kPlaster, true, false}})
            house(m, h, n++);
        squareTower(m, {-27, -16, 0}, 7, 34, 20, dark, red);
        for (const V c : {V{-33, -9, 0}, V{-21, -22, 0}, V{-20, -9, 0}}) needle(m, c, 2.4f, 31, 12, dark, red);
        battlements(m, {a, -b, 0}, {a, b, 0}, 11, 3.4f, dark);
        battlements(m, {-a, b, 0}, {a, b, 0}, 11, 3.4f, dark);
        for (const V c : {V{-a, -b, 0}, V{a, -b, 0}, V{a, b, 0}, V{-a, b, 0}, V{0, -b, 0}, V{a, 0, 0}})
            needle(m, c, 4, 15, 10, dark, red);
        for (const float x : {-6.5f, 6.5f}) needle(m, {x, b, 0}, 3.4f, 17, 10, dark, red);
        opening(m, 0, b + 1.8f, 0, 0, 6, 8.5f, true);
        flag(m, {-27, -16, 55}, 7, red);
        return;
    }
    // Houses packed around tall towers with battlements.
    const Paint sand{Stuff::Stone, 0xc2a377};
    int n = 30;
    for (int ring = 0; ring < 2; ++ring)
        for (int i = 0; i < (ring ? 13 : 7); ++i) {
            const float t = 2 * kPi * (static_cast<float>(i) + 0.4f * m.chance(i + ring * 40)) / (ring ? 13.0f : 7.0f),
                        r = ring ? 32.0f : 17.0f;
            const float len = 11 + 3 * m.chance(i + 80 + ring * 40);
            house(m,
                  {r * std::cos(t), r * 0.9f * std::sin(t), i % 2 ? kQuarter : 0, len, 9.5f, ring ? 7.0f : 9.5f, 7,
                   i % 5 == 3 ? kBrown : red, i % 3 ? kPlaster : sand, i % 3 == 1, i % 2 == 0},
                  n++);
        }
    for (const auto& [c, h, r] : {std::tuple{V{-15, -16, 0}, 44.0f, 4.6f}, std::tuple{V{6, -19, 0}, 50.0f, 4.8f},
                                  std::tuple{V{20, -5, 0}, 40.0f, 4.4f}, std::tuple{V{-3, -3, 0}, 37.0f, 4.6f},
                                  std::tuple{V{-24, 5, 0}, 34.0f, 4.2f}}) {
        needle(m, c, r, h, 0, sand, red);
        flag(m, c + V{0, 0, h}, 9, red);
    }
    m.gable({-4, 8, 0}, {18, 12, 14}, 10, 0.9f, sand, red);
    for (const float x : {0.0f, 5.0f, 10.0f}) opening(m, 0, 20, x, 4, 2, 7, true);
}

void palisadeTown(Model& m, std::uint32_t color, int variant) {
    const Paint red = mainOf(Stuff::Tiles, color), blue{Stuff::Tiles, 0x4a78a0}, mud{Stuff::Plaster, 0xc79a68};
    const auto post = [&](V c, float h, Paint top) { // a watchtower of the fence
        m.part();
        m.drum(c, 2.8f, 2.4f, h, {Stuff::Wood, 0x9a6a44}, 10, false);
        m.part();
        m.cone(c + V{0, 0, h - 0.4f}, 4.2f, 6.5f, top, 10);
    };
    if (variant == 0) { // around a red pagoda
        Line ring;
        for (int i = 0; i <= 10; ++i) {
            const float a = kPi * 0.25f + 2 * kPi * static_cast<float>(i) / 10;
            ring.push_back({37 * std::cos(a), 34 * std::sin(a), 0});
        }
        stakes(m, ring, 0.02f, 7);
        pagoda(m, {-4, -6, 0}, 15, 3, red);
        int n = 0;
        for (const House& h : {House{-25, 8, kQuarter, 12, 9, 6, 6, blue, mud, false, false},
                               House{-9, 20, 0, 12, 8, 6, 6, red, mud, false, false},
                               House{20, 8, kQuarter, 12, 9, 6, 6, red, mud, false, false},
                               House{9, 22, 0, 10, 8, 5.5f, 5.5f, blue, mud, false, false},
                               House{22, -11, 0, 11, 9, 6, 6, blue, mud, false, false},
                               House{3, -26, 0, 12, 8, 6, 6, red, mud, false, false}})
            house(m, h, n++);
        for (std::size_t i = 0; i < 10; ++i) post(ring[i], 12, red);
        return;
    }
    // A square of them around a stepped hill of green stone.
    const Line ring = {{34, 30, 0}, {-34, 30, 0}, {-34, -30, 0}, {34, -30, 0}, {34, 30, 0}};
    stakes(m, ring, 0.14f, 7);
    for (int i = 0; i < 5; ++i) {
        const float r = 19 - 3.7f * static_cast<float>(i);
        m.part();
        m.block({-9 - r, -5 - r, 4.4f * static_cast<float>(i)}, {2 * r, 2 * r, 4.4f}, 0.7f, {Stuff::Stone, 0x8d9a52});
    }
    for (int i = 0; i < 9; ++i) { // its stair
        m.part();
        m.box({-12, 14 - 1.75f * static_cast<float>(i), 0}, {6, 1.8f, 2.3f * static_cast<float>(i + 1)},
              {Stuff::Stone, 0xa9ae76});
    }
    m.part();
    m.box({-12, -8, 22}, {6, 6, 5}, {Stuff::Stone, 0x9aa35e});
    opening(m, 0, -2, -9, 22, 2.4f, 3.8f, false);
    int n = 20;
    for (const House& h : {House{22, -18, 0, 11, 9, 6, 6, red, mud, false, false},
                           House{22, -3, kQuarter, 11, 9, 6, 6, red, mud, false, false},
                           House{20, 15, 0, 11, 9, 6, 6, red, mud, false, false},
                           House{-25, 21, 0, 10, 8, 5.5f, 5.5f, red, mud, false, false},
                           House{8, 21, kQuarter, 10, 8, 5.5f, 5.5f, red, mud, false, false}})
        house(m, h, n++);
    for (const V c :
         {V{34, 30, 0}, V{-34, 30, 0}, V{-34, -30, 0}, V{34, -30, 0}, V{0, -30, 0}, V{34, 0, 0}, V{-34, 0, 0}})
        post(c, 14, red);
}

void spireCastle(Model& m, std::uint32_t color, int variant) {
    const Paint blue = mainOf(Stuff::Tiles, color), pale{Stuff::Stone, 0xcfc4ae}, warm{Stuff::Tiles, 0xb0532f};
    int n = 0;
    if (variant == 0) { // on the left two needles, on the right a hall with a dome, a small town at its foot
        for (const House& h : {House{-26, 17, 0, 11, 9, 7, 7, warm, kPlaster, true, true},
                               House{-11, 25, kQuarter, 11, 9, 7, 7, warm, kPlaster, false, true},
                               House{4, 28, 0, 11, 9, 7, 7, blue, kPlaster, true, false},
                               House{19, 24, kQuarter, 11, 9, 7, 7, warm, kPlaster, true, true},
                               House{30, 12, 0, 11, 9, 7, 7, blue, kPlaster, false, true},
                               House{-33, 1, kQuarter, 11, 9, 7, 7, warm, kPlaster, false, false}})
            house(m, h, n++);
        needle(m, {-20, -14, 0}, 5.2f, 46, 26, pale, blue);
        needle(m, {-27, -4, 0}, 3.4f, 32, 17, pale, warm);
        needle(m, {-13, -2, 0}, 3.2f, 28, 16, pale, blue);
        m.gable({-10, -14, 0}, {32, 16, 22}, 14, 0.9f, pale, blue);
        for (const float x : {-4.0f, 3.0f, 10.0f, 17.0f}) opening(m, 0, 2, x, 7, 2.2f, 11, true);
        m.part();
        m.drum({14, -18, 0}, 7, 7, 31, pale);
        dome(m, {14, -18, 31}, 7.6f, blue);
        m.ink({{14, -18, 44}, {14, -18, 50}}, 0.7f, 0);
        needle(m, {24, -12, 0}, 3.4f, 30, 15, pale, blue), needle(m, {24, 4, 0}, 3, 21, 12, pale, warm),
            needle(m, {4, -26, 0}, 3.4f, 36, 18, pale, blue);
        battlements(m, {-22, 11, 0}, {24, 11, 0}, 9, 3, pale);
        opening(m, 0, 12.6f, 2, 0, 5, 7, true);
        for (const V c : {V{-22, 11, 0}, V{24, 11, 0}}) needle(m, c, 3.4f, 14, 10, pale, blue);
    } else { // one great tower among smaller ones, all in a ring
        squareTower(m, {0, -6, 0}, 9, 42, 0, pale, blue);
        needle(m, {0, -6, 42}, 5, 12, 22, pale, blue);
        for (int i = 0; i < 9; ++i) {
            const float a = 2 * kPi * (static_cast<float>(i) + 0.5f) / 9, r = i % 2 ? 20.0f : 25.0f;
            const V c{r * std::cos(a), -4 + r * std::sin(a), 0};
            needle(m, c, 3.8f, 20 + 9 * m.chance(i + 7) + (c.x + c.y < 0 ? 9.0f : 0.0f), 15, pale,
                   i % 4 == 1 ? warm : blue);
        }
        m.part();
        m.drum({0, -4, 0}, 21, 21, 13, pale, 9);
        m.ringTeeth({0, -4, 13}, 20.4f, 26, 1.8f, pale);
        for (const House& h : {House{-22, 24, 0, 12, 9, 7, 7, warm, kPlaster, true, true},
                               House{-5, 30, kQuarter, 11, 9, 7, 7, blue, kPlaster, false, true},
                               House{11, 29, 0, 11, 9, 7, 7, warm, kPlaster, true, false},
                               House{26, 20, kQuarter, 12, 9, 7, 7, warm, kPlaster, false, true},
                               House{34, 5, 0, 11, 9, 7, 7, blue, kPlaster, true, true},
                               House{-35, 10, kQuarter, 11, 9, 7, 7, blue, kPlaster, true, false}})
            house(m, h, n++);
    }
}

void darkCastle(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color), dark{Stuff::Stone, 0x6b6374}, wallp{Stuff::Plaster, 0x8d8292};
    int n = 0;
    if (variant == 0) { // a wall of needles behind its town
        for (const auto& [x, y, r, h, s] :
             {std::tuple{-22.0f, -16.0f, 3.6f, 38.0f, 22.0f}, std::tuple{-9.0f, -21.0f, 4.6f, 50.0f, 28.0f},
              std::tuple{6.0f, -20.0f, 3.8f, 42.0f, 24.0f}, std::tuple{17.0f, -25.0f, 3.2f, 33.0f, 20.0f},
              std::tuple{-29.0f, -4.0f, 3.2f, 26.0f, 17.0f}, std::tuple{20.0f, -12.0f, 3.2f, 25.0f, 17.0f}})
            needle(m, {x, y, 0}, r, h, s, dark, roof);
        m.gable({-19, -17, 0}, {34, 15, 20}, 16, 0.9f, dark, roof);
        for (const float x : {-13.0f, -6.0f, 1.0f, 8.0f}) opening(m, 0, -2, x, 6, 2, 11, true);
        for (const House& h : {House{-27, 11, kQuarter, 13, 10, 8, 9, roof, wallp, false, true},
                               House{-11, 11, 0, 13, 10, 8, 9, roof, wallp, true, false},
                               House{6, 10, kQuarter, 13, 10, 8, 9, roof, wallp, false, true},
                               House{23, 4, 0, 13, 10, 8, 9, roof, wallp, true, false},
                               House{-16, 27, 0, 12, 9, 7, 8, roof, wallp, false, true},
                               House{2, 27, kQuarter, 12, 9, 7, 8, roof, wallp, true, false},
                               House{18, 22, 0, 12, 9, 7, 8, roof, wallp, false, false},
                               House{33, 17, kQuarter, 11, 9, 7, 8, roof, wallp, false, true}})
            house(m, h, n++);
        return;
    }
    // On a black crag.
    const Paint crag{Stuff::Rock, 0x57505c};
    ground(
        m, 42,
        [](float x, float y) {
            const float d = std::hypot(x, y) + (paint::fbm(711, x / 8, y / 8) - 0.5f) * 15;
            return std::min(17.0f, (35 - d) * 2.1f + (paint::fbm(712, x / 3, y / 3) - 0.5f) * 7);
        },
        [crag](V) { return crag; });
    const float z = 16;
    squareTower(m, {-6, -6, z}, 7.5f, 34, 24, dark, roof);
    for (const auto& [x, y, r, h, s] :
         {std::tuple{-19.0f, -13.0f, 3.4f, 32.0f, 20.0f}, std::tuple{6.0f, -18.0f, 3.6f, 36.0f, 22.0f},
          std::tuple{17.0f, -8.0f, 3.2f, 23.0f, 16.0f}, std::tuple{-15.0f, 9.0f, 3.2f, 20.0f, 15.0f},
          std::tuple{14.0f, 11.0f, 3.8f, 18.0f, 15.0f}})
        needle(m, {x, y, z}, r, h, s, dark, roof);
    m.gable({2, -7, z}, {14, 12, 12}, 11, 0.8f, dark, roof);
    battlements(m, {-15, 9, z}, {14, 11, z}, 10, 3, dark);
    battlements(m, {17, -8, z}, {14, 11, z}, 10, 3, dark);
    opening(m, 0, 11.9f, 0, z, 4.6f, 7, true);
    flag(m, {-6, -6, z + 59}, 7, roof);
}

void bogVillage(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Thatch, color), mud{Stuff::Plaster, 0x8f7c5c};
    const auto hut = [&](float x, float y, float r, int n) { // low and round, a deep roof, on a mound
        m.part();
        m.drum({x, y, 0}, r * 1.5f, r * 1.25f, 1, {Stuff::Leaf, 0x6b6b38});
        m.part();
        m.drum({x, y, 1}, r, r * 0.95f, r * 0.72f, mud, 12, false);
        opening(m, n % 2, (n % 2 ? x : y) + r * 0.98f, n % 2 ? y : x, 1, r * 0.55f, r * 0.62f, true);
        m.part();
        m.cone({x, y, 1 + r * 0.6f}, r * 1.35f, r * 0.95f, roof, 12);
        m.part();
        m.drum({x, y, 1 + r * 1.42f}, r * 0.2f, r * 0.16f, r * 0.35f, kDark, 8);
    };
    const auto raised = [&](float x, float y, float turn, float len, int n) { // a long one on legs
        const bool turned = turn > 0;
        for (const float a : {-0.4f, 0.0f, 0.4f})
            for (const float b : {-0.38f, 0.38f}) {
                const float u = a * len, v = b * 9;
                m.part();
                m.drum({x + (turned ? v : u), y + (turned ? u : v), 0}, 0.7f, 0.7f, 5, kWood, 6);
            }
        m.at({x, y, 4.4f}, turn);
        m.part();
        m.box({-len / 2 - 1.5f, -5.5f, 0}, {len + 3, 11, 0.9f}, kWood);
        m.gable({-len / 2, -4.4f, 0.9f}, {len, 8.8f, 5}, 5.5f, 1.3f, {Stuff::Wood, 0x86623f}, roof);
        opening(m, 0, 4.4f, len * 0.1f, 0.9f, 2.2f, 3.8f, false);
        opening(m, 1, turned ? -len / 2 - 0.24f : len / 2, 0, 0.9f, 2.2f, 3.8f, false);
        m.at({0, 0, 0});
        m.part();
        m.face({{x + 2, y + (turned ? 9.0f : 5.5f), 5},
                {x + 4.5f, y + (turned ? 9.0f : 5.5f), 5},
                {x + 4.5f, y + 12, 0},
                {x + 2, y + 12, 0}},
               kWood); // a ramp
        (void)n;
    };
    const auto pool = [&](float x, float y, float r) {
        m.part();
        m.drum({x, y, 0}, r, r, 0.3f, {Stuff::Water, 0x4d5c44}, 16);
        for (int i = 0; i < 9; ++i) { // reeds
            const float a = 2.4f * static_cast<float>(i), q = r * (0.85f + 0.3f * m.chance(i + 300));
            m.ink({{x + q * std::cos(a), y + q * std::sin(a), 0},
                   {x + q * std::cos(a) + 0.5f, y + q * std::sin(a), 3 + 2.5f * m.chance(i + 320)}},
                  0.6f, 0.7f, 0x5e6b2e);
        }
    };
    if (variant == 0) {
        raised(-5, -20, 0, 17, 0);
        raised(-24, 4, kQuarter, 16, 1);
        hut(18, -14, 7, 0), hut(23, 7, 6.2f, 1), hut(6, 22, 6.6f, 2), hut(-13, 24, 5.4f, 0);
        pool(1, 3, 9);
    } else {
        hut(0, -4, 9, 0);
        hut(-23, -9, 6, 0), hut(-20, 13, 6.4f, 2), hut(21, -12, 6, 1), hut(19, 12, 6.4f, 1);
        pool(-2, 21, 8), pool(3, -25, 6);
    }
    for (int i = 0; i < 26; ++i) { // a low fence of driftwood, with gaps
        const float a = 2 * kPi * static_cast<float>(i) / 26, r = 35;
        if (m.chance(i + 50) < 0.25f || std::fabs(a - kPi * 0.25f) < 0.3f) continue;
        const V p{r * std::cos(a), r * 0.95f * std::sin(a), 0};
        m.part();
        m.tube({p, p + V{0.6f, 0, 3.6f + 2 * m.chance(i + 90)}}, {0.7f, 0.4f}, kWood);
        m.ink({p + V{0, 0, 2.2f}, {r * std::cos(a + 0.24f), r * 0.95f * std::sin(a + 0.24f), 2}}, 0.8f, 0, 0x6b4a30);
    }
    bush(m, -33, -14, 3.4f, {Stuff::Leaf, 0x6a6a2e}), bush(m, 33, -3, 3, {Stuff::Leaf, 0x6a6a2e});
}

void hutVillage(Model& m, std::uint32_t color, int variant) {
    const Paint straw = mainOf(Stuff::Thatch, color);
    const auto hut = [&](float x, float y, float r, int n) {
        m.part();
        m.drum({x, y, 0}, r * 0.98f, r * 0.94f, r * 0.95f, {Stuff::Plaster, 0xa87c50}, 14, false);
        opening(m, n % 2, (n % 2 ? x : y) + r * 0.96f, n % 2 ? y : x, 0, r * 0.6f, r * 0.8f, true);
        m.part(); // a dome of straw, in layers
        for (int i = 0; i < 4; ++i) {
            const float a = kPi / 2 * static_cast<float>(i) / 4, b = kPi / 2 * (static_cast<float>(i) + 1) / 4;
            m.drum({x, y, r * (0.72f + 0.95f * std::sin(a))}, r * 1.2f * std::cos(a) + 0.25f,
                   r * 1.2f * std::cos(b) + 0.05f, r * 0.95f * (std::sin(b) - std::sin(a)), straw, 18, i == 3);
        }
        for (int i = 0; i < 12; ++i) {
            const float a = 2 * kPi * (static_cast<float>(i) + 0.5f * m.chance(i + n * 20)) / 12, q = r * 1.22f;
            m.ink({{x + q * std::cos(a), y + q * std::sin(a), r * 0.74f},
                   {x + q * 0.9f * std::cos(a), y + q * 0.9f * std::sin(a), r * 1.2f}},
                  0.5f, 0.6f);
        }
        m.part();
        m.cone({x, y, r * 1.62f}, r * 0.2f, r * 0.45f, kWood, 8);
    };
    const auto fire = [&](float x, float y) {
        for (int i = 0; i < 7; ++i)
            boulder(m,
                    {x + 2.6f * std::cos(0.9f * static_cast<float>(i)),
                     y + 2.6f * std::sin(0.9f * static_cast<float>(i)), 0},
                    0.8f, i + 30);
        m.part();
        m.cone({x, y, 0}, 1.5f, 4, {Stuff::Plain, 0xe08a35}, 7);
    };
    if (variant == 0) {
        hut(-14, -10, 10, 0), hut(15, -11, 7.6f, 1), hut(7, 14, 8.2f, 0);
        fire(-9, 12);
    } else if (variant == 1) {
        hut(-9, -6, 9, 0), hut(13, 6, 7.6f, 1);
        crates(m, -8, 13, 0, 4);
    } else {
        for (const auto& [x, y, r] :
             {std::tuple{0.0f, -22.0f, 9.5f}, std::tuple{-23.0f, -8.0f, 7.5f}, std::tuple{23.0f, -12.0f, 7.8f},
              std::tuple{-20.0f, 15.0f, 8.0f}, std::tuple{24.0f, 11.0f, 7.2f}, std::tuple{3.0f, 25.0f, 7.8f}})
            hut(x, y, r, static_cast<int>(x + 40));
        fire(1, 2);
        for (const V a : {V{-9, 4, 0}, V{9, 9, 0}}) {
            m.part();
            m.tube({a, a + V{5, 2, 0}}, {1}, kWood);
        }
    }
}

void openCrater(Model& m, std::uint32_t color, int variant) {
    // The floor is free, for a town or whatever stands in it.
    const Paint earth = mainOf(Stuff::Rock, color), floor{Stuff::Rock, 0x6f6152};
    const float high = variant ? 11.0f : 7.0f;
    const std::uint32_t seed = variant ? 751 : 741;
    const auto height = [=](float x, float y) {
        const float a = std::atan2(y, x), d = std::hypot(x, y) + (paint::fbm(seed, x / 9, y / 9) - 0.5f) * 6;
        const float rim = high + (paint::fbm(seed + 1, std::cos(a) * 4 + 9, std::sin(a) * 4 + 9) - 0.5f) * 8;
        if (d > 34) return rim * std::pow(std::max(0.0f, 1 - std::max(0.0f, d - 35) / 17), 1.6f) - 0.8f;
        return 1 + (rim - 1) * smooth01(std::clamp((d - 27) / 7, 0.0f, 1.0f));
    };
    ground(m, 56, height, [=](V a) { return std::hypot(a.x, a.y) < 28 ? floor : earth; });
    for (int i = 0; i < 30; ++i) { // cracks that run out from it
        const float a = 2 * kPi * (static_cast<float>(i) + 0.7f * m.chance(i)) / 30;
        const float from = i % 3 ? 35.0f : 28.0f, to = i % 3 ? 43 + 11 * m.chance(i + 40) : 33.0f;
        Line l;
        for (int k = 0; k <= 5; ++k) {
            const float d = from + (to - from) * static_cast<float>(k) / 5,
                        b = a + 0.07f * std::sin(static_cast<float>(k * 2 + i));
            l.push_back(
                {d * std::cos(b), d * std::sin(b), std::max(0.0f, height(d * std::cos(b), d * std::sin(b))) + 0.4f});
        }
        m.ink(l, 0.8f, 0.8f);
    }
    for (int i = 0; i < 7; ++i) { // and across its floor
        const float a = 2.4f * static_cast<float>(i), d = 4 + 14 * m.chance(i + 120), turn = a + 1 + m.chance(i + 130);
        Line l;
        for (int k = 0; k <= 4; ++k) {
            const float t = 2.6f * static_cast<float>(k), side = 1.2f * (m.chance(i * 5 + k + 140) - 0.5f);
            l.push_back({d * std::cos(a) + t * std::cos(turn) - side * std::sin(turn),
                         d * std::sin(a) + t * std::sin(turn) + side * std::cos(turn), 1.4f});
        }
        m.ink(l, 0.6f, 0.8f);
    }
    for (int i = 0; i < 12; ++i) {
        const float a = 2.4f * static_cast<float>(i), d = 39 + 12 * m.chance(i + 70);
        boulder(m, {d * std::cos(a), d * std::sin(a), 0}, 1.2f + 1.5f * m.chance(i + 90), i, earth);
    }
}

void domedTown(Model& m, std::uint32_t color, int variant) {
    const Paint blue = mainOf(Stuff::Tiles, color), pale{Stuff::Stone, 0xb9b0a2};
    int n = 0;
    for (const House& h : {House{-20, -3, kQuarter, 11, 9, 7, 7, blue, kPlaster, false, true},
                           House{-10, 11, 0, 11, 9, 7, 7, blue, kPlaster, true, false},
                           House{6, 15, kQuarter, 11, 9, 7, 7, blue, kPlaster, false, true},
                           House{18, 5, 0, 11, 9, 7, 7, blue, kPlaster, false, false},
                           House{-4, -20, 0, 11, 9, 7, 7, blue, kPlaster, true, true},
                           House{20, -9, kQuarter, 10, 8, 6.5f, 6.5f, blue, kPlaster, true, false}})
        house(m, h, n++);
    needle(m, {-10, -11, 0}, 4, variant ? 30.0f : 21.0f, 14, pale, blue);
    needle(m, {12, -13, 0}, 3.6f, variant ? 25.0f : 18.0f, 12, pale, blue);
    if (variant == 0) {
        m.part();
        m.drum({1, -3, 0}, 7, 7, 13, pale);
        dome(m, {1, -3, 13}, 7.4f, blue);
        m.part();
        m.drum({-20, 9, 0}, 3.6f, 3.6f, 7, pale);
        dome(m, {-20, 9, 7}, 3.9f, blue);
    } else
        needle(m, {1, -3, 0}, 6, 40, 22, pale, blue);
}

void loggingTown(Model& m, std::uint32_t color, int variant) {
    const Paint roof = mainOf(Stuff::Tiles, color), logs{Stuff::Wood, 0x9a7048}, bark{Stuff::Wood, 0x7a5232},
                cut{Stuff::Plain, 0xd9b27a}, iron{Stuff::Plain, 0x9a9da0};
    const auto trunk = [&](V a, V b, float r) { // a felled one, its ends pale
        m.part();
        m.tube({a, b}, {r}, bark);
        const V d = unit(b - a), side = unit(V{-d.y, d.x, 0});
        Line end;
        for (int i = 0; i < 10; ++i) {
            const float t = 2 * kPi * static_cast<float>(i) / 10;
            end.push_back(b + d * 0.1f + side * (r * std::cos(t)) + V{0, 0, r * std::sin(t)});
        }
        m.part();
        m.face(end, cut);
    };
    const auto pile = [&](float x, float y, bool turned, float len, int rows) { // logs stacked up
        for (int row = 0; row < rows; ++row)
            for (int i = 0; i < rows - row; ++i) {
                const float off = (static_cast<float>(i) - static_cast<float>(rows - row - 1) / 2) * 3.5f,
                            z = 1.7f + 3 * static_cast<float>(row);
                const V a = turned ? V{x + off, y - len / 2, z} : V{x - len / 2, y + off, z},
                        b = turned ? V{x + off, y + len / 2, z} : V{x + len / 2, y + off, z};
                trunk(a, b, 1.7f);
            }
    };
    const auto stump = [&](float x, float y, float r) {
        m.part();
        m.drum({x, y, 0}, r * 1.3f, r, 2.4f, bark, 10, false);
        m.part();
        m.drum({x, y, 2.4f}, r, r, 0.1f, cut, 10);
    };
    const auto cabin = [&](float x, float y, bool turned, float len, int n) { // built of logs
        house(m, {x, y, turned ? kQuarter : 0, len, 9.5f, 6.5f, 6.5f, roof, logs, false, n % 3 != 2}, n);
        for (int i = 1; i < 4; ++i) { // the seams between them
            const float z = 1.6f * static_cast<float>(i), front = (turned ? len : 9.5f) / 2 + 0.15f,
                        half = (turned ? 9.5f : len) / 2;
            m.ink({{x - half, y + front, z}, {x + half, y + front, z}}, 0.35f, 0);
            m.ink({{x + half + 0.15f, y - front, z}, {x + half + 0.15f, y + front, z}}, 0.35f, 0);
        }
    };
    const auto sawmill = [&](float x, float y) { // a roof on posts over the saw
        const float a = 13, b = 7.5f;
        for (const float u : {-a, 0.0f, a})
            for (const float v : {-b, b}) {
                m.part();
                m.box({x + u - 0.8f, y + v - 0.8f, 0}, {1.6f, 1.6f, 11}, kWood);
            }
        m.part();
        m.box({x - a - 1, y - b - 0.4f, 0}, {2 * a + 2, 0.8f, 11}, logs); // closed behind
        for (const float s : {-1.0f, 1.0f}) {
            m.part();
            m.face({{x - a - 2, y, 20},
                    {x + a + 2, y, 20},
                    {x + a + 2, y + s * (b + 2.5f), 10.4f},
                    {x - a - 2, y + s * (b + 2.5f), 10.4f}},
                   roof);
        }
        m.part();
        m.face({{x + a, y - b, 11}, {x + a, y + b, 11}, {x + a, y, 19}}, logs);
        m.part();
        m.box({x - a + 2, y + 1.5f, 0}, {2 * a + 4, 3.4f, 3}, kWood); // the bench
        trunk({x - 6, y + 3.2f, 4.5f}, {x + a + 7, y + 3.2f, 4.5f}, 1.5f);
        Line blade;
        for (int i = 0; i < 20; ++i) {
            const float t = 2 * kPi * static_cast<float>(i) / 20, r = i % 2 ? 4.0f : 4.6f;
            blade.push_back({x + 5 + r * std::cos(t), y + 5.1f, 4.5f + r * std::sin(t)});
        }
        m.part();
        m.face(blade, iron);
    };
    if (variant == 0) { // around the sawmill
        sawmill(-4, -6);
        cabin(-27, -14, true, 13, 0), cabin(-25, 9, true, 12, 1), cabin(18, -23, false, 13, 2),
            cabin(29, -8, true, 12, 3), cabin(-9, 27, false, 13, 4);
        pile(12, 15, false, 15, 3), pile(28, 11, true, 12, 2);
        for (const V s : {V{-12, 14, 0}, V{1, 24, 0}, V{9, 28, 0}, V{27, 24, 0}, V{-31, 22, 0}}) stump(s.x, s.y, 1.7f);
        crates(m, -14, 8, 0, 3);
        for (const V t : {V{-38, -4, 19}, V{-34, -27, 22}, V{-16, -32, 21}, V{3, -35, 23}, V{35, -24, 20},
                          V{-38, 17, 17}, V{-24, 32, 16}, V{38, 4, 17}})
            fir(m, t.x, t.y, t.z);
    } else { // cabins along a yard full of timber
        cabin(-24, -16, false, 14, 5), cabin(-6, -19, true, 13, 6), cabin(11, -18, false, 14, 7),
            cabin(28, -14, true, 12, 8), cabin(-31, 3, true, 12, 9), cabin(-25, 22, false, 13, 10);
        pile(-9, 3, false, 17, 4), pile(13, 2, false, 14, 3), pile(3, 21, true, 14, 3);
        m.part(); // a hoist over the largest pile
        m.tube({{-20, 9, 0}, {-15, 3, 21}}, {1, 0.8f}, kWood);
        m.tube({{-20, -3, 0}, {-15, 3, 21}}, {1, 0.8f}, kWood);
        m.tube({{-17, 3, 17}, {-3, 3, 23}}, {0.9f, 0.6f}, kWood);
        m.ink({{-3, 3, 23}, {-3, 3, 12}}, 0.5f, 0);
        for (const V s : {V{18, 17, 0}, V{26, 10, 0}, V{22, 27, 0}, V{-10, 27, 0}, V{32, 21, 0}}) stump(s.x, s.y, 1.8f);
        for (const V t : {V{-36, -24, 21}, V{-15, -32, 22}, V{1, -34, 20}, V{20, -32, 23}, V{38, -3, 18},
                          V{-40, 14, 18}, V{-37, 29, 16}})
            fir(m, t.x, t.y, t.z);
    }
}

void paleTower(Model& m, std::uint32_t color, int variant) {
    const Paint blue = mainOf(Stuff::Tiles, color), white{Stuff::Stone, 0xe2e2e0};
    const float h = variant ? 50.0f : 58.0f;
    m.part();
    m.drum({0, 0, 0}, 13, 9.5f, 7, white);
    m.part();
    m.drum({0, 0, 7}, 8.6f, 7.2f, h, white, 24, false);
    for (int k = 0; k < 2; ++k) // a stair that winds around it, or crossed bands
        for (int i = 0; i < 5; ++i) {
            Line l;
            const float z = 9 + (h - 12) * static_cast<float>(i) / 5, up = (h - 12) / 5;
            for (int s = 0; s <= 8; ++s) {
                const float t = static_cast<float>(s) / 8, a = -0.35f + 2.3f * (k ? 1 - t : t),
                            r = 8.7f - 1.4f * (z + up * t - 7) / h;
                l.push_back({r * std::cos(a), r * std::sin(a), z + up * t});
            }
            if (variant == 0 || k == 0) m.ink(l, 0.9f, 0);
        }
    const float top = 7 + h;
    m.part();
    m.drum({0, 0, top - 2}, 7.2f, 11, 4, white);
    m.drum({0, 0, top + 2}, 11, 11, 2, white);
    for (int i = 0; i < 8; ++i) { // a crown of points
        const float a = 2 * kPi * (static_cast<float>(i) + 0.5f) / 8;
        m.part();
        m.cone({10.2f * std::cos(a), 10.2f * std::sin(a), top + 4}, 2.1f, 9, variant ? blue : white, 5);
    }
    m.part();
    m.drum({0, 0, top + 4}, 7, 6.6f, 7, white);
    for (const float a : {0.2f, 0.8f, 1.4f}) {
        const V o{7 * std::cos(a), 7 * std::sin(a), top + 5.5f}, s{-std::sin(a), std::cos(a), 0};
        m.part();
        m.face({o - s + V{0, 0, 4}, o + s + V{0, 0, 4}, o + s, o - s}, {Stuff::Dark, 0x35506a});
    }
    m.part();
    m.cone({0, 0, top + 11}, 8.8f, variant ? 20.0f : 28.0f, blue, 18);
    m.ink({{0, 0, top + (variant ? 30.0f : 38.0f)}, {0, 0, top + (variant ? 36.0f : 44.0f)}}, 0.8f, 0);
    opening(m, 0, 11.3f, 0, 0, 4.4f, 8, true);
    for (int i = 0; i < 9; ++i)
        boulder(m, {14 * std::cos(0.7f * static_cast<float>(i)), 14 * std::sin(0.7f * static_cast<float>(i)), 0}, 2.2f,
                i + 10, {Stuff::Rock, 0xb4b6b8});
}

} // namespace dnd::stamps
