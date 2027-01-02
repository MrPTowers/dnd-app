// Nature's stamps (#261): their list, trees and rocks.

#include "core/stamp_nature.h"

#include "core/stamp_creature.h"
#include "core/stamp_parts.h"
#include "core/stamp_ranges.h"
#include "core/stamps.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;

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

} // namespace

const std::vector<Stamp>& nature() {
    static const std::vector<Stamp> all = {
        {"mountain", "Mountain", 3, 0x706a64, mountain, {false, 8, 0.5f, 1, 0}, nullptr},
        {"peak", "Great peak", 2, 0x696768, greatPeak, {false, 8, 0.5f, 1, 0}, nullptr},
        {"volcano", "Volcano", 6, 0xc36633, volcano, {false, 7, 0.5f, 1, 0}, nullptr},
        {"hill", "Hill", 3, 0x707b48, hill, {false, 6, 0.4f, 1, 0}, nullptr},
        {"greattree", "Great tree", 2, 0x506131, greatTree, {false, 1, 0.8f, 1, 0}, nullptr},
        {"grove", "Trees", 3, 0x48582f, grove, {false, 1, 0.8f, 1, 0}, nullptr},
        {"rocks", "Rocks", 3, 0x787269, rocks, {false, 2, 0.8f, 1, 0}, nullptr},
        {"crater", "Crater", 2, 0x7c6e5f, crater, {false, 4, 0.5f, 1, 0}, nullptr},
        // Pen drawings (#552).
        {"tawnypeak", "Tawny mountain", 6, 0xa67a48, nullptr, {}, nullptr, tawnyMountain},
        {"crags", "Crags", 8, 0x7f7b80, nullptr, {}, nullptr, cragPeaks},
        {"cavemouth", "Cave mouth", 1, 0x7d6c5e, nullptr, {}, caveMouth},
        {"rockwall", "Rock wall", 5, 0x77706a, nullptr, {}, nullptr, rockWall},
        {"cliffedge", "Cliff edge", 4, 0x77706a, nullptr, {}, cliffEdge},
        {"rocklip", "Rock ledge", 4, 0x66625e, nullptr, {}, rockLip},
        {"mounds", "Grassy mounds", 3, 0x94802e, nullptr, {}, mounds},
        {"canyonrocks", "Canyon rocks", 3, 0x9c6240, nullptr, {}, nullptr, canyonRocks},
        {"spires", "Rock spires", 3, 0xa46846, nullptr, {}, spires},
        {"rockarch", "Rock arch", 3, 0xa07048, nullptr, {}, rockArch},
        {"dunes", "Dunes", 3, 0xb49c74, nullptr, {}, dunes},
        {"ancienttree", "Ancient tree", 2, 0x7d7430, nullptr, {}, ancientTree},
        {"billowtrees", "Billowy trees", 6, 0x515f1a, nullptr, {}, billowTrees},
        {"leafytrees", "Leafy trees", 6, 0x3d5c36, nullptr, {}, leafyTrees},
        {"autumntrees", "Autumn trees", 4, 0x8c4a22, nullptr, {}, flameTrees},
        {"darkpines", "Dark pines", 4, 0x46502a, nullptr, {}, darkPines},
        {"mosstrees", "Mossy trees", 4, 0x6a661e, nullptr, {}, mossTrees},
        {"ovaltrees", "Egg-shaped trees", 5, 0x55531f, nullptr, {}, ovalTrees},
        {"flattrees", "Savanna trees", 3, 0x8f6e28, nullptr, {}, flatTrees},
        {"reeds", "Reeds", 3, 0x4c5230, nullptr, {}, reeds},
        {"cacti", "Cacti", 3, 0x586e3a, nullptr, {}, cacti},
        {"dock", "Dock", 4, 0x66524a, nullptr, {}, docks},
        {"cascade", "Wide waterfall", 4, 0x4b8596, nullptr, {}, cascade},
        // Creatures (#554).
        {"hornedserpent", "Horned serpent", 2, 0x4c4759, nullptr, {}, hornedSerpent},
        {"finnedserpent", "Finned serpent", 2, 0x4d8382, nullptr, {}, finnedSerpent},
        {"greatserpent", "Great serpent", 2, 0x744045, nullptr, {}, greatSerpent},
        {"octopus", "Octopus", 2, 0x5d4558, nullptr, {}, octopus},
        {"tentacles", "Tentacles", 3, 0x683e41, nullptr, {}, tentacles},
        {"flyingdragon", "Dragon", 2, 0x9b4238, nullptr, {}, flyingDragon},
    };
    return all;
}

} // namespace dnd::stamps
