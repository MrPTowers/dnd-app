// Nature's stamps (#261): their list, trees, rocks and waterfalls.

#include "core/stamp_nature.h"

#include "core/stamp_parts.h"
#include "core/stamps.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr std::uint32_t kFoam = 0xeef5f0;

// A cluster of leaves, inked around as one.
void leaves(Model& m, V at, float r, Paint leaf, int n) {
    m.part();
    m.ball(at, {r * 0.86f, r * 0.86f, r * 0.72f}, leaf, 0.2f);
    for (int i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) * 2.4f, d = r * 0.68f, q = r * (0.42f + 0.16f * m.chance(n * 11 + i));
        m.ball({at.x + d * std::cos(a), at.y + d * std::sin(a), at.z + r * (0.55f * m.chance(n * 11 + i + 50) - 0.16f)},
               {q, q, q * 0.85f}, leaf, 0.22f);
    }
}

void greatTree(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Leaf, color), bark{Stuff::Wood, 0x6d4d33};
    const float tall = variant ? 44.0f : 32.0f, thick = variant ? 5.6f : 6.4f;
    m.part();
    for (int i = 0; i < 7; ++i) { // roots
        const float a = 0.3f + 0.9f * static_cast<float>(i) + 0.3f * m.chance(i),
                    reach = thick * (2.0f + 1.1f * m.chance(i + 9));
        m.tube(bend({{0, 0, thick * 1.5f},
                     {std::cos(a) * thick * 0.9f, std::sin(a) * thick * 0.9f, thick * 0.5f},
                     {std::cos(a + 0.2f) * reach, std::sin(a + 0.2f) * reach, 0}},
                    5),
               {thick * 0.55f, thick * 0.38f, 0.5f}, bark);
    }
    const V top{variant ? 2.0f : -1.0f, variant ? -2.0f : 1.0f, tall};
    m.tube(bend({{0, 0, 0}, {variant ? -2.0f : 1.5f, 1, tall * 0.45f}, top}, 6), {thick, thick * 0.74f, thick * 0.6f},
           bark);
    struct Bough {
        float side, front, up, r; // to the right in the picture, towards the viewer
    };
    const std::vector<Bough> all =
        variant ? std::vector<Bough>{{0, -12, 70, 14},   {-20, -8, 60, 12},  {21, -8, 62, 12}, {-34, 0, 49, 10},
                                     {35, 0, 50, 10.5f}, {0, -2, 80, 12.5f}, {-13, 6, 57, 12}, {14, 6, 58, 12.5f},
                                     {-25, 10, 43, 8},   {27, 10, 42, 8}}
                : std::vector<Bough>{{0, -14, 56, 17},    {-20, -8, 50, 14},   {20, -8, 51, 14},
                                     {0, -4, 65, 14},     {-28, 4, 40, 11.5f}, {28, 4, 41, 11.5f},
                                     {-10, 8, 48, 13.5f}, {13, 8, 47, 13.5f},  {1, 14, 38, 9.5f}};
    m.part();
    for (const Bough& b : all) {
        const V to{(b.side + b.front) * 0.7f, (b.front - b.side) * 0.7f, b.up - b.r * 0.4f};
        m.tube(bend({{top.x * 0.7f, top.y * 0.7f, tall * 0.72f},
                     {to.x * 0.45f, to.y * 0.45f, tall * 0.9f + (to.z - tall) * 0.3f},
                     to},
                    5),
               {thick * 0.42f, thick * 0.3f, thick * 0.14f}, bark);
    }
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Bough& b = all[i];
        leaves(m, {(b.side + b.front) * 0.7f, (b.front - b.side) * 0.7f, b.up}, b.r, leaf, static_cast<int>(i) + 1);
    }
    for (int i = 0; i < 6; ++i) { // the bark
        const float a = -0.3f + 0.36f * static_cast<float>(i), z = 3 + 6 * m.chance(i + 60);
        m.ink({{std::cos(a) * thick * 1.02f, std::sin(a) * thick * 1.02f, z},
               {std::cos(a + 0.1f) * thick * 0.92f, std::sin(a + 0.1f) * thick * 0.92f, z + tall * 0.3f}},
              0.45f, 0.7f);
    }
}

void grove(Model& m, std::uint32_t color, int variant) {
    const Paint leaf = mainOf(Stuff::Leaf, color);
    struct Spot {
        float x, y, h;
    };
    const std::vector<Spot> all[3] = {
        {{-9, -13, 27}, {9, -16, 24}, {-21, 3, 23}, {1, 0, 29}, {17, -2, 25}, {-10, 15, 22}, {8, 14, 23}, {20, 12, 18}},
        {{-8, -15, 33},
         {8, -14, 38},
         {-20, -1, 29},
         {-3, 0, 40},
         {14, 1, 34},
         {-13, 13, 27},
         {4, 14, 32},
         {18, 13, 25}},
        {{-6, -14, 34},
         {12, -14, 25},
         {-20, 0, 24},
         {-2, 1, 37},
         {15, 2, 32},
         {-12, 14, 21},
         {6, 15, 24},
         {21, 12, 19}}};
    int n = 0;
    for (const Spot& s : all[variant]) {
        const bool pointed = variant == 1 || (variant == 2 && n % 3 == 0) || (variant == 2 && n == 4);
        if (pointed)
            fir(m, s.x, s.y, s.h, leaf);
        else
            tree(m, s.x, s.y, s.h, leaf);
        ++n;
    }
    for (const V& b : {V{-24, 14, 2.6f}, V{27, -4, 2.8f}, V{16, 22, 2.4f}, V{-2, 24, 2.8f}})
        bush(m, b.x, b.y, b.z, leaf);
}

// A tall piece of rock with flat sides, narrowing upwards.
void crag(Model& m, V foot, float r, float h, float lean, int n, Paint p) {
    constexpr int kSides = 7, kRings = 5;
    const auto at = [&](int ring, int side) {
        const float t = static_cast<float>(ring) / kRings,
                    a = 2 * kPi * (static_cast<float>(side % kSides) + 0.5f * m.chance(n * 31 + side % kSides)) /
                        kSides;
        const float q =
            r * (1 - 0.62f * std::pow(t, 1.4f)) * (0.78f + 0.44f * m.chance(n * 57 + ring * 9 + side % kSides));
        return V{foot.x + q * std::cos(a) + lean * t * t, foot.y + q * std::sin(a) - lean * t * t,
                 foot.z + h * t * (ring == kRings ? 0.86f + 0.2f * m.chance(n * 13 + side % kSides) : 1.0f)};
    };
    m.part();
    for (int i = 0; i < kRings; ++i)
        for (int s = 0; s < kSides; ++s) {
            m.face({at(i, s), at(i, s + 1), at(i + 1, s + 1)}, p);
            m.face({at(i, s), at(i + 1, s + 1), at(i + 1, s)}, p);
        }
    V middle{0, 0, 0};
    for (int s = 0; s < kSides; ++s) middle = middle + at(kRings, s) * (1.0f / kSides);
    middle.z += h * 0.05f;
    for (int s = 0; s < kSides; ++s) m.face({middle, at(kRings, s), at(kRings, s + 1)}, p);
}

void rocks(Model& m, std::uint32_t color, int variant) {
    const Paint stone = mainOf(Stuff::Rock, color);
    struct Piece {
        float x, y, r, h, lean;
    };
    const std::vector<Piece> all[3] = {{{-8, -10, 13, 15, 1},
                                        {11, -7, 11, 12, -1},
                                        {-14, 9, 9, 9, 0},
                                        {5, 9, 12, 13, 1},
                                        {21, 8, 7, 7, 0},
                                        {-2, 21, 6, 5, 0},
                                        {-25, 1, 6, 5, 0},
                                        {25, -10, 5, 4, 0}},
                                       {{-4, -9, 9, 46, 3},
                                        {9, -13, 8, 34, -2},
                                        {-15, 3, 7.5f, 31, -2},
                                        {5, 4, 8.5f, 27, 2},
                                        {-6, 14, 6, 17, 1},
                                        {17, 1, 6, 16, 1},
                                        {14, 14, 5, 8, 0},
                                        {-22, 13, 4.5f, 7, 0}},
                                       {{0, 0, 0, 0, 0},
                                        {-24, 16, 7, 9, 0},
                                        {24, -22, 6, 8, 0},
                                        {-9, 22, 5, 5, 0},
                                        {27, -6, 5, 5, 0},
                                        {10, 14, 4, 4, 0}}};
    int n = variant * 20;
    for (const Piece& p : all[variant])
        if (p.r > 0) crag(m, {p.x, p.y, -0.5f}, p.r, p.h, p.lean, ++n, stone);
    if (variant == 2) { // an arch that wind and water left
        Line way;
        std::vector<float> thick;
        for (int i = 0; i <= 12; ++i) {
            const float t = static_cast<float>(i) / 12, a = kPi * t, side = -22 * std::cos(a);
            way.push_back({side * 0.72f, -side * 0.72f, 31 * std::pow(std::max(0.0f, std::sin(a)), 0.62f) - 1});
            thick.push_back((9.5f - 3.8f * std::sin(a)) * (0.86f + 0.28f * m.chance(i + 300)));
        }
        m.part();
        m.tube(way, thick, stone);
    }
    for (int i = 0; i < 6; ++i) {
        const float a = -0.6f + 0.55f * static_cast<float>(i), d = 27 + 5 * m.chance(i + 60);
        boulder(m, {d * std::cos(a), d * std::sin(a), 0}, 1.4f + 1.3f * m.chance(i + 80), i + 40, stone);
    }
}

std::uint32_t paler(std::uint32_t c) { // half way to white
    return ((c >> 1) & 0x7f7f7f) + 0x7f7f7f;
}

void waterfall(Model& m, std::uint32_t color, int variant) {
    const Paint stone{Stuff::Rock, 0x8b8377}, grass{Stuff::Leaf, 0x74843f},
        water = mainOf(Stuff::Plain, color), falling = mainOf(Stuff::Plain, paler(color));
    // `side` runs to the right in the picture, `front` towards the viewer.
    const auto spot = [](float side, float front, float z) {
        return V{(side + front) * 0.7071f, (front - side) * 0.7071f, z};
    };
    struct Step {
        float front, tall; // where its cliff stands and how high its top lies
    };
    const std::vector<Step> steps = variant ? std::vector<Step>{{-9, 52}, {9, 25}} : std::vector<Step>{{0, 40}};
    const float half = variant ? 4.6f : 6.8f, wide = variant ? 37.0f : 40.0f;
    constexpr float kSteep = 10;
    const auto height = [=](float x, float y) {
        const float side = (x - y) * 0.7071f, front = (x + y) * 0.7071f;
        const float ws = side + (paint::fbm(561, x / 7, y / 7) - 0.5f) * 9,
                    wf = front + (paint::fbm(562, x / 6, y / 6) - 0.5f) * (std::fabs(side) < half + 2 ? 1.5f : 9);
        float h = -1;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const float spread = wide - 8 * static_cast<float>(steps.size() - 1 - i);
            const float in = std::min({(steps[i].front - wf) * kSteep, (spread - std::fabs(ws)) * 5, (wf + 34) * 3.6f});
            h = std::max(h, std::min(steps[i].tall + (paint::fbm(563, x / 8, y / 8) - 0.5f) * 5, in));
        }
        // The river's bed on top.
        const float bed = std::fabs(side + 2 * std::sin(front / 7));
        for (const Step& s : steps)
            if (bed < half + 1 && std::fabs(h - s.tall) < 4) h = s.tall - 2.6f * std::clamp(half + 1 - bed, 0.0f, 1.0f);
        return h;
    };
    ground(m, 52, height, [=](V a) {
        const float side = (a.x - a.y) * 0.7071f, front = (a.x + a.y) * 0.7071f;
        for (const Step& s : steps) {
            if (std::fabs(side + 2 * std::sin(front / 7)) < half && a.z > s.tall - 3.2f && a.z < s.tall - 1.6f)
                return water;
            if (a.z > s.tall - 4 && a.z < s.tall + 4) return grass;
        }
        return stone;
    });
    // The pool below, with rocks around it.
    const float shore = steps.back().front;
    m.part();
    std::vector<Line> pool;
    for (const float q : {0.0f, 0.5f, 1.0f}) {
        Line ring;
        for (int i = 0; i <= 30; ++i) {
            const float a = 2 * kPi * static_cast<float>(i % 30) / 30,
                        r = q * (1 + 0.22f * (paint::noise(565, std::cos(a) * 2 + 5, std::sin(a) * 2 + 5) - 0.5f));
            ring.push_back(spot(19 * r * std::cos(a), shore + 11 + 12 * r * std::sin(a), 1.6f));
        }
        pool.push_back(ring);
    }
    m.sheet(pool, water);
    // The falling water, bowed outwards, in strands.
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const float from = steps[i].tall - 1.7f, to = i + 1 < steps.size() ? steps[i + 1].tall - 2.2f : 1.6f,
                    down = steps[i].front, lip = down - (steps[i].tall - std::max(0.0f, to)) / kSteep - 2.4f;
        const auto fall = [&](float s, float t) {
            return spot(s * (half + 1.8f * t), lip + (down + 3.2f - lip) * std::pow(t, 0.55f) + 0.6f * std::sin(s * 7),
                        from + (to - from) * t);
        };
        m.part();
        std::vector<Line> rows;
        for (int r = 0; r <= 10; ++r) {
            Line row;
            for (int c = 0; c <= 10; ++c)
                row.push_back(fall(static_cast<float>(c) / 5 - 1, static_cast<float>(r) / 10));
            rows.push_back(row);
        }
        m.sheet(rows, falling);
        for (int k = 0; k < 15; ++k) {
            const float s = -0.92f + 1.84f * static_cast<float>(k) / 14,
                        a = 0.4f * m.chance(k + static_cast<int>(i) * 40), b = 0.6f + 0.4f * m.chance(k + 20);
            Line l;
            for (int j = 0; j <= 6; ++j) {
                V v = fall(s, a + (b - a) * static_cast<float>(j) / 6);
                l.push_back(v + V{0.35f, 0.35f, 0.2f});
            }
            m.ink(l, k % 3 ? 0.9f : 0.4f, 0.4f, k % 3 ? kFoam : 0);
        }
        m.part();
        for (int k = 0; k < 9; ++k) { // spray where it lands
            const float s = -1.1f + 2.2f * static_cast<float>(k) / 8, r = 1.5f + 1.3f * m.chance(k + 70);
            V v = spot(s * (half + 2), down + 3.6f + 1.6f * m.chance(k + 80), to + r * 0.3f);
            m.ball(v, {r, r, r * 0.8f}, {Stuff::Plain, kFoam}, 0.15f);
        }
    }
    for (int i = 0; i < 3; ++i) { // rings on the pool
        const float r = 0.52f + 0.17f * static_cast<float>(i);
        for (const float from : {0.35f, 1.75f}) {
            Line l;
            for (int k = 0; k <= 10; ++k) {
                const float a = from + (0.6f + 0.3f * m.chance(i + 90)) * static_cast<float>(k) / 10;
                l.push_back(spot(19 * r * std::cos(a), shore + 11 + 12 * r * std::sin(a), 2.0f));
            }
            m.ink(l, 0.7f, 0.5f, kFoam);
        }
    }
    for (int i = 0; i < 11; ++i) {
        const float a = -0.15f + 0.34f * static_cast<float>(i);
        const V v = spot(20.5f * std::cos(a), shore + 11 + 13 * std::sin(a), 0);
        boulder(m, v, 1.7f + 2.1f * m.chance(i + 110), i + 20, stone);
    }
    // Growth on top and at the foot.
    const float back = steps.front().front, high = steps.front().tall;
    m.at({0, 0, high - 1.5f});
    const float in = variant ? 0.62f : 1.0f; // there is less room on the upper of two
    for (const auto& [s, f, h] : {V{-16, back - 7 - 9 * in, 15}, V{-10, back - 7 - 14 * in, 12},
                                  V{13, back - 7 - 11 * in, 14}, V{variant ? 18.0f : 25.0f, back - 7 - 7 * in, 11}}) {
        const V v = spot(s, f, 0);
        fir(m, v.x, v.y, h);
    }
    for (const float s : {-24.0f, 22.0f}) {
        const V v = spot(variant ? s * 0.62f : s * 0.9f, back - 9, 0);
        bush(m, v.x, v.y, 2.6f);
    }
    m.at({0, 0, 0});
    for (const V& b : {V{-29, 16, 3.4f}, V{28, 15, 3.8f}, V{-24, 22, 2.6f}}) {
        const V v = spot(b.x, shore + b.y, 0);
        bush(m, v.x, v.y, b.z);
    }
}

} // namespace

const std::vector<Stamp>& nature() {
    static const std::vector<Stamp> all = {
        {"mountain", "Mountain", 3, 0x857d74, mountain, {false, 8, 0.5f, 1, 0}, nullptr},
        {"peak", "Great peak", 2, 0x7d7a7c, greatPeak, {false, 8, 0.5f, 1, 0}, nullptr},
        {"volcano", "Volcano", 2, 0xe8641c, volcano, {false, 7, 0.5f, 1, 0}, nullptr},
        {"hill", "Hill", 3, 0x83934a, hill, {false, 6, 0.4f, 1, 0}, nullptr},
        {"greattree", "Great tree", 2, 0x5c7330, greatTree, {false, 1, 0.8f, 1, 0}, nullptr},
        {"grove", "Trees", 3, 0x52692e, grove, {false, 1, 0.8f, 1, 0}, nullptr},
        {"rocks", "Rocks", 3, 0x8f877a, rocks, {false, 2, 0.8f, 1, 0}, nullptr},
        {"waterfall", "Waterfall", 2, 0x4f9ab4, waterfall, {false, 1.2f, 0.6f, 1, 0}, nullptr},
        {"crater", "Crater", 2, 0x94806a, crater, {false, 4, 0.5f, 1, 0}, nullptr},
    };
    return all;
}

} // namespace dnd::stamps
