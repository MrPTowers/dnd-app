// What is left of older days (#555): ruins in the jungle, a lost city, a dragon's bones.

#include "core/stamp_landmarks.h"
#include "core/stamp_parts.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;

} // namespace

void dragonBones(Model& m, std::uint32_t color, int variant) {
    const Paint bone = mainOf(Stuff::Plaster, color);
    const auto lone = [&](V a, V b, float r) { // a long bone, thick at both ends
        m.part();
        m.tube({a, a + (b - a) * 0.15f, a + (b - a) * 0.5f, a + (b - a) * 0.85f, b},
               {r * 1.5f, r, r * 0.75f, r, r * 1.5f}, bone);
    };
    const auto skull = [&](V at, float turn, float k) {
        m.at(at, turn, k);
        m.part();
        m.ball({0, 0, 4.4f}, {6, 4.8f, 4}, bone, 0.06f);
        m.tube({{3, 0, 4.4f}, {9, 0, 3.9f}, {15, 0, 3}}, {3.6f, 2.7f, 1.9f}, bone, 0.85f);
        m.part();
        m.tube({{1, 0, 1}, {8, 0, 0.9f}, {14.5f, 0, 0.8f}}, {2.8f, 1.9f, 1.2f}, bone, 0.6f);
        for (const float s : {-1.0f, 1.0f}) {
            m.part();
            m.ball({3.4f, 3.6f * s, 5.3f}, {1.5f, 1.1f, 1.3f}, kDark);
            m.part();
            m.tube(bend({{-3, 2.8f * s, 6.6f}, {-9, 4.6f * s, 9.5f}, {-15, 5 * s, 9}, {-20, 3.6f * s, 11}}),
                   {1.5f, 1.1f, 0.7f, 0.1f}, bone);
            for (int i = 0; i < 4; ++i) {
                m.part();
                const float x = 6.5f + 2.3f * static_cast<float>(i);
                m.cone({x, s * (2.2f - 0.3f * static_cast<float>(i)), 0.4f}, 0.5f, 2.6f, bone, 5);
            }
        }
        m.at({0, 0, 0});
    };
    // Its spine, and ribs to both sides where `from` <= t <= `to`.
    const auto spine = [&](const Line& through, float from, float to, float tall, float wide) {
        const Line l = bend(through, 8);
        const std::size_t n = l.size();
        for (std::size_t i = 0; i + 1 < n; i += 2) {
            const float t = static_cast<float>(i) / static_cast<float>(n - 1),
                        r = 1.0f + 1.1f * std::sin(kPi * std::min(1.0f, 0.15f + t * 0.8f));
            m.part();
            m.ball(l[i], {r * 1.15f, r * 1.15f, r}, bone, 0.1f);
            m.part();
            m.cone(l[i] + V{0, 0, r * 0.6f}, r * 0.5f, r * 1.7f, bone, 5);
            if (t < from || t > to || i % 4) continue;
            const V d = unit(l[std::min(i + 1, n - 1)] - l[i ? i - 1 : 0]), side = unit(V{-d.y, d.x, 0});
            const float u = (t - from) / (to - from), k = std::sin(kPi * (0.2f + 0.65f * u));
            for (const float s : {-1.0f, 1.0f}) {
                if (m.chance(static_cast<int>(i) + (s > 0 ? 70 : 0)) < 0.12f) continue; // some are gone
                const V o = side * s;
                m.part();
                m.tube(bend({l[i], l[i] + o * (wide * 0.6f * k) + V{0, 0, tall * 0.5f * k},
                             l[i] + o * (wide * k) + V{0, 0, tall * 0.15f * k},
                             V{l[i].x, l[i].y, 0} + o * (wide * 0.8f * k)}),
                       {0.95f, 0.8f, 0.6f, 0.15f}, bone);
            }
        }
    };
    if (variant == 0) { // curled up where it died
        spine({{21, 15, 3},
               {12, 22, 4},
               {-3, 20, 7},
               {-15, 9, 10},
               {-17, -7, 9.5f},
               {-5, -18, 6},
               {12, -17, 3},
               {24, -8, 2},
               {31, 4, 1}},
              0.22f, 0.6f, 9, 11);
        skull({24, 15, 0}, 0.25f, 1.05f);
        for (const V a : {V{-24, 18, 0}, V{4, -2, 0}}) lone(a + V{0, 0, 1.4f}, a + V{11, 5, 1.4f}, 1.3f);
        // One wing, its fingers on the ground.
        for (const V tip : {V{-44, -12, 0.8f}, V{-40, -24, 0.8f}, V{-29, -32, 0.8f}}) {
            m.part();
            m.tube(bend({{-17, -6, 8}, {(tip.x - 17) / 2, (tip.y - 6) / 2 - 2, 6}, tip}), {1.2f, 0.9f, 0.2f}, bone);
        }
    } else { // stretched out, its ribs standing like a hall
        spine({{34, 2, 3}, {22, -3, 5}, {8, 2, 10}, {-10, 1, 11}, {-25, -6, 6}, {-37, -1, 2.5f}, {-46, 10, 1}}, 0.24f,
              0.66f, 12, 15);
        skull({36, 2, 0}, 0.1f, 1.2f);
        lone({2, 24, 1.5f}, {15, 29, 1.5f}, 1.5f), lone({-26, 15, 1.5f}, {-16, 23, 1.5f}, 1.4f),
            lone({12, -24, 1.5f}, {24, -20, 1.5f}, 1.4f);
    }
    for (int i = 0; i < 10; ++i)
        bush(m, 36 * std::cos(2.4f * static_cast<float>(i)) * (0.5f + 0.5f * m.chance(i)),
             28 * std::sin(2.4f * static_cast<float>(i)) * (0.5f + 0.5f * m.chance(i + 9)), 1.3f);
}

} // namespace dnd::stamps
