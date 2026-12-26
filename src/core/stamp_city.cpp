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
    for (const auto* group : {&cityRule(), &cityHarbor()}) all.insert(all.end(), group->begin(), group->end());
    all.push_back({"cityfountain", "Fountain", 1, 0xb5a792, cityFountain, kSimple, nullptr});
    return all;
}
} // namespace

const std::vector<Stamp>& city() {
    static const std::vector<Stamp> all = everything();
    return all;
}

} // namespace dnd::stamps
