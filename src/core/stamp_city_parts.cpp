#include "core/stamp_city_parts.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;

// Beams on a gable wall at x = `x`.
void beams(Model& m, float x, float half, float z, float tall, float peak) {
    const float w = 0.7f;
    m.ink({{x, -half, z + tall}, {x, half, z + tall}}, w, 0);
    m.ink({{x, -half, z + 0.3f}, {x, half, z + 0.3f}}, w, 0);
    for (const float y : {-0.96f, -0.33f, 0.33f, 0.96f})
        m.ink({{x, half * y, z}, {x, half * y, z + tall}}, w * 0.8f, 0);
    m.ink({{x, 0, z + tall}, {x, 0, z + tall + peak * 0.9f}}, w * 0.8f, 0);
}
} // namespace

void hole(Model& m, Side side, float off, float along, float z, float w, float h, bool round, Paint p) {
    const bool far = side == Back || side == Left;
    opening(m, side == Front || side == Back ? 0 : 1, far ? -off - 0.24f : off, along, z, w, h, round, p);
}
void chimney(Model& m, float x, float y, float top, float wide) {
    m.part();
    m.box({x - wide / 2, y - wide / 2, 5}, {wide, wide, top - 5}, kStone);
    m.part();
    m.box({x - wide / 2 - 0.4f, y - wide / 2 - 0.4f, top}, {wide + 0.8f, wide + 0.8f, 0.9f}, kStone);
    m.part();
    m.box({x - wide / 4, y - wide / 4, top + 0.9f}, {wide / 2, wide / 2, 0.15f}, kDark);
}

float body(Model& m, V at, const Body& b, Paint roof, float turn) {
    const float len = b.gable ? b.deep : b.wide, across = b.gable ? b.wide : b.deep;
    m.at(at, turn + (b.gable ? kPi / 2 : 0));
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
    m.at(at, turn);
    // Windows all around, and a door at the front.
    const float w = b.wide / 2, d = b.deep / 2, up = b.upper > 0 ? 0.7f : 0;
    if (b.door) hole(m, Front, d, b.wide * 0.18f, 0, 3, 5.4f, true, kDoor);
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

void post(Model& m, float x, float y, float h, float wide) {
    m.part();
    m.box({x - wide / 2, y - wide / 2, 0}, {wide, wide, h}, kWood);
}

void lean(Model& m, float x0, float x1, float y0, float z0, float y1, float z1, Paint p) {
    m.part();
    const V d{0, 0, -0.8f}, a{x0, y1, z1}, b{x1, y1, z1}, c{x0, y0, z0}, e{x1, y0, z0};
    m.sheet({{c, e}, {a, b}}, p, true);
    m.face({a, b, b + d, a + d}, p);
    m.face({c, a, a + d, c + d}, kWood);
    m.face({e, b, b + d, e + d}, kWood);
}

void sign(Model& m, float x, float y, float z, Paint p) {
    m.part();
    m.tube({{x, y, z + 4.4f}, {x, y + 5, z + 4.4f}}, {0.4f}, kWood);
    m.part();
    m.box({x - 0.35f, y + 1.4f, z}, {0.7f, 3.4f, 3.6f}, p);
}

void awning(Model& m, float x0, float x1, float y, float z, Paint p) {
    m.part();
    const int n = std::max(3, static_cast<int>((x1 - x0) / 2)) | 1;
    for (int i = 0; i < n; ++i) {
        const float a = x0 + (x1 - x0) * static_cast<float>(i) / static_cast<float>(n),
                    b = x0 + (x1 - x0) * static_cast<float>(i + 1) / static_cast<float>(n);
        const Paint c = i % 2 ? kCream : p;
        m.sheet({{{a, y, z}, {b, y, z}}, {{a, y + 4.4f, z - 2}, {b, y + 4.4f, z - 2}}}, c, true);
        m.face({{a, y + 4.4f, z - 2}, {b, y + 4.4f, z - 2}, {b, y + 4.5f, z - 3}, {a, y + 4.5f, z - 3}}, c);
    }
}

void fence(Model& m, V from, V to) { // boards: thin posts would drown in their own ink
    wall(m, from, to, {2.6f}, 0.7f, {Stuff::Wood, 0xa98a62});
}

void hip(Model& m, float x, float y, float z, float tall, Paint p) {
    m.part();
    const float over = 1.3f, a = x + over, b = y + over, ridge = std::max(0.1f, a - b);
    const V r0{-ridge, 0, z + tall}, r1{ridge, 0, z + tall};
    const V c[4] = {{-a, -b, z}, {a, -b, z}, {a, b, z}, {-a, b, z}}, d{0, 0, -1};
    m.face({r0, r1, c[2], c[3]}, p);
    m.face({r1, r0, c[0], c[1]}, p);
    m.face({r0, c[3], c[0]}, p);
    m.face({r1, c[1], c[2]}, p);
    for (int i = 0; i < 4; ++i) m.face({c[i], c[(i + 1) % 4], c[(i + 1) % 4] + d, c[i] + d}, p);
}

void wheel(Model& m, float x, float z, float r, float wide, int spokes, float turn) {
    const Paint wood{Stuff::Wood, 0xa57f55};
    // The wheel is one part, a rim with boards across it, so ink goes around it and not through it.
    for (int i = 0; i < 20; ++i) {
        const auto spot = [&](int k, float at, float out) {
            const float a = kPi / 10 * static_cast<float>(k);
            return V{x + at, r * out * std::cos(a), z + r * out * std::sin(a)};
        };
        for (const float at : {0.0f, wide})
            m.face({spot(i, at, 0.72f), spot(i + 1, at, 0.72f), spot(i + 1, at, 1), spot(i, at, 1)}, wood);
        m.face({spot(i, 0, 1), spot(i + 1, 0, 1), spot(i + 1, wide, 1), spot(i, wide, 1)}, wood);
        m.face({spot(i, 0, 0.72f), spot(i + 1, 0, 0.72f), spot(i + 1, wide, 0.72f), spot(i, wide, 0.72f)}, wood);
        if (i % 2 == 0) m.ink({spot(i, 0, 1.02f), spot(i, wide, 1.02f)}, 0.5f, 0);
    }
    for (int i = 0; i < spokes; ++i) {
        const float a = kPi / static_cast<float>(spokes) * static_cast<float>(i) + turn, c = r * 0.75f * std::cos(a),
                    q = r * 0.75f * std::sin(a);
        m.tube({{x + wide - 0.2f, -c, z - q}, {x + wide - 0.2f, c, z + q}}, {0.7f}, wood);
    }
}

} // namespace dnd::stamps
