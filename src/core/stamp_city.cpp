// Buildings for city maps (#263). Each stands with its front to +y and shows from every side, because it's turned to
// face its street, and from straight above too.

#include "core/stamp_city.h"

#include "core/stamp_city_parts.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace dnd::stamps {

namespace {
constexpr float kPi = 3.14159265f;

void cityTemple(Model& m, std::uint32_t color, int) {
    const Paint roof = mainOf(Stuff::Tiles, color);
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

void cityFountain(Model& m, std::uint32_t color, int) {
    const Paint stone = mainOf(Stuff::Stone, color);
    m.part();
    m.drum({0, 0, 0}, 12, 12, 1, kStone, 24);
    m.part();
    m.drum({0, 0, 1}, 9.6f, 9.8f, 3, stone, 24, false);
    m.part();
    m.drum({0, 0, 4}, 9.8f, 9.8f, 0.01f, stone, 24);
    m.part();
    m.drum({0, 0, 4.05f}, 8.4f, 8.4f, 0.01f, kWater, 24);
    m.part();
    m.drum({0, 0, 4}, 1.8f, 1.3f, 6, stone, 14, false);
    m.part();
    m.drum({0, 0, 9.4f}, 1.6f, 4.6f, 1.8f, stone, 20);
    m.part();
    m.drum({0, 0, 11.25f}, 3.8f, 3.8f, 0.01f, kWater, 20);
    m.part();
    m.drum({0, 0, 11.2f}, 0.9f, 0.6f, 3.4f, stone, 12);
    m.ball({0, 0, 15}, {1.3f, 1.3f, 1.3f}, stone);
    for (int i = 0; i < 6; ++i) { // water falling
        const float a = kPi / 3 * static_cast<float>(i) + 0.3f, c = std::cos(a), s = std::sin(a);
        m.ink({{c * 4.6f, s * 4.6f, 11}, {c * 5.4f, s * 5.4f, 9}, {c * 5.8f, s * 5.8f, 4.4f}}, 0.6f, 0.2f, 0xcfe6ea);
    }
}

std::vector<Stamp> everything() {
    static const Model::Finish kSimple{false, 0, 0.7f, 1, 0, 0.75f, 20};
    std::vector<Stamp> all = cityTrade();
    all.push_back({"citytemple", "Temple", 1, 0x4f6a86, cityTemple, kSimple, nullptr});
    all.push_back({"cityfountain", "Fountain", 1, 0xb5a792, cityFountain, kSimple, nullptr});
    return all;
}
} // namespace

const std::vector<Stamp>& city() {
    static const std::vector<Stamp> all = everything();
    return all;
}

} // namespace dnd::stamps
