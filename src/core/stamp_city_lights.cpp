#include "core/stamp_city_lights.h"

#include "core/stamp_city_parts.h"

#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;
constexpr Paint kOldIron{Stuff::Plain, 0x55504b}, kCharred{Stuff::Plain, 0x3a2f28}, kPole{Stuff::Wood, 0x86603c};

Paint shining(std::uint32_t color, float strong = 1) { return {Stuff::Plain, color, true, strong}; }

// Tongues of fire that end in points, the middle one highest.
void fire(Model& m, V foot, float wide, float high, std::uint32_t color) {
    struct Tongue {
        float at, wide, high, lean;
    };
    m.part();
    for (const Tongue& t : {Tongue{0, 1, 1, 0.35f}, {-0.62f, 0.62f, 0.62f, -0.45f}, {0.6f, 0.6f, 0.5f, 0.5f}}) {
        // Side by side as seen on the picture from a corner.
        const V at = foot + V{t.at * wide * 0.7f, -t.at * wide * 0.7f, 0},
                lean{t.lean * wide * 0.7f, -t.lean * wide * 0.7f, 0};
        const float h = high * t.high, w = wide * t.wide;
        m.tube({at, at + V{0, 0, h * 0.25f}, at + lean * 0.3f + V{0, 0, h * 0.55f}, at + lean + V{0, 0, h}},
               {w * 0.55f, w * 0.9f, w * 0.55f, 0.04f}, shining(color));
    }
}

void lamp(Model& m, std::uint32_t light, int) {
    m.part();
    m.drum({0, 0, 0}, 1.0f, 0.7f, 0.9f, kOldIron, 8);
    m.part();
    m.tube({{0, 0, 0}, {0, 0, 8.4f}}, {0.42f}, kOldIron);
    m.part();
    m.block({-1.1f, -1.1f, 8.4f}, {2.2f, 2.2f, 2.6f}, -0.25f, m.lit ? shining(light) : Paint{Stuff::Plain, 0xcfd3c4});
    m.part();
    if (!m.lit || !m.fromAbove) m.block({-1.5f, -1.5f, 11}, {3, 3, 1}, 1.1f, kOldIron);
}

void torch(Model& m, std::uint32_t light, int) {
    m.part();
    m.tube({{0, 0, 0}, {0, 0, 6.4f}}, {0.62f, 0.5f}, kPole);
    m.part();
    m.drum({0, 0, 6}, 0.75f, 1.05f, 1.7f, kCharred, 8);
    if (m.lit) fire(m, {0, 0, 7.6f}, 1.25f, 4, light);
}

void basket(Model& m, std::uint32_t light, int) {
    for (int i = 0; i < 3; ++i) {
        const float a = 2 * kPi * (static_cast<float>(i) / 3 + 0.1f), x = std::cos(a), y = std::sin(a);
        m.part();
        m.tube({{x * 2.1f, y * 2.1f, 0}, {x * 0.9f, y * 0.9f, 4}}, {0.4f}, kOldIron);
    }
    m.part();
    m.drum({0, 0, 3.4f}, 1.3f, 2.4f, 2.6f, kOldIron, 10);
    m.part();
    m.drum({0, 0, 5.8f}, 2.2f, 2.0f, 0.4f, m.lit ? shining(0xf08a3a, 0.8f) : kCharred, 10);
    for (int i = 0; i < 4; ++i) { // logs
        const float a = kPi * (static_cast<float>(i) / 4 + 0.12f), x = std::cos(a) * 1.7f, y = std::sin(a) * 1.7f;
        m.part();
        m.tube({{-x, -y, 6.2f}, {x * 0.6f, y * 0.6f, 7.5f}}, {0.5f}, m.lit ? kCharred : kPole);
    }
    if (m.lit) {
        fire(m, {0, 0, 6.2f}, 1.9f, 5.6f, light);
        fire(m, {1.1f, 0.7f, 6.2f}, 1.1f, 3.6f, light);
    }
}

void globe(Model& m, std::uint32_t light, int) {
    m.part();
    m.ball({0, 0, 8.6f}, {2.1f, 2.1f, 2.1f}, m.lit ? shining(light) : Paint{Stuff::Plain, light, true});
}

void crystals(Model& m, std::uint32_t light, int) {
    const Paint p = m.lit ? shining(light, 0.8f) : Paint{Stuff::Plain, light, true};
    m.part();
    m.ball({0, 0, 0}, {2.6f, 2.6f, 0.9f}, kRock, 0.4f);
    struct One {
        float x, y, lean, r, h;
    };
    for (const One& c : {One{-0.3f, -0.6f, 0.05f, 1.15f, 8},
                         {1.3f, 0.2f, 0.34f, 0.85f, 5.4f},
                         {-1.6f, 0.4f, -0.36f, 0.8f, 5},
                         {0.2f, 1.5f, 0.1f, 0.65f, 3.4f}}) {
        const V foot{c.x, c.y, 0.2f}, top{c.x + c.lean * c.h, c.y + c.lean * c.h * 0.3f, c.h};
        std::vector<Line> rows;
        for (const auto& [t, wide] : {std::pair{0.0f, 0.75f}, {0.72f, 1.0f}, {1.0f, 0.04f}}) {
            Line ring;
            for (int i = 0; i <= 6; ++i) {
                const float a = 2 * kPi * static_cast<float>(i % 6) / 6 + 0.3f;
                ring.push_back(foot + (top - foot) * t + V{std::cos(a) * c.r * wide, std::sin(a) * c.r * wide, 0});
            }
            rows.push_back(std::move(ring));
        }
        m.part();
        m.sheet({rows[2], rows[1], rows[0]}, p, true);
    }
}

void runeStone(Model& m, std::uint32_t light, int) {
    const Paint cut = m.lit ? shining(light) : Paint{Stuff::Dark, 0x4a433a};
    m.part();
    m.ball({0, 0, 0}, {2.9f, 2.5f, 0.7f}, kRock, 0.4f);
    m.part();
    m.block({-1.9f, -1.5f, 0}, {3.8f, 3, 8}, 0.35f, {Stuff::Rock, 0x8f897f});
    // Strokes of a rune, on each side and on its top, from corner to corner of a grid.
    struct Stroke {
        float x0, y0, x1, y1;
    };
    const auto rune = [&](V (*at)(float, float), const std::vector<Stroke>& strokes) {
        m.part();
        for (const Stroke& s : strokes) {
            const V a = at(s.x0, s.y0), b = at(s.x1, s.y1), across = at(s.y0 - s.y1, s.x1 - s.x0) - at(0, 0);
            const V w = unit(across) * 0.42f;
            m.face({a - w, b - w, b + w, a + w}, cut);
        }
    };
    const auto front = [](float x, float z) { return V{x, 1.36f - (z + 0) * 0.02f, 4.4f + z}; };
    const auto right = [](float y, float z) { return V{1.78f - z * 0.02f, y, 4.4f + z}; };
    const auto top = [](float x, float y) { return V{x, y, 8.1f}; };
    rune(front, {{-0.7f, -2, -0.7f, 2}, {-0.7f, 2, 0.8f, 0.9f}, {0.8f, 0.9f, -0.7f, 0}, {-0.7f, 0, 0.8f, -1.9f}});
    rune(right, {{0, -2, 0, 2}, {0, 0.4f, -0.8f, 1.6f}, {0, 0.4f, 0.8f, 1.6f}});
    rune(top, {{-0.9f, -0.6f, 0.9f, -0.6f}, {0.9f, -0.6f, 0, 0.8f}, {0, 0.8f, -0.9f, -0.6f}});
}

void everburning(Model& m, std::uint32_t light, int) {
    m.part();
    m.drum({0, 0, 0}, 1.9f, 1.6f, 0.8f, kStone, 12);
    m.part();
    m.drum({0, 0, 0.8f}, 1.0f, 0.8f, 3.2f, kStone, 12);
    m.part();
    m.drum({0, 0, 4}, 1.0f, 2.3f, 1.5f, kStone, 14);
    m.part();
    m.drum({0, 0, 5.45f}, 1.9f, 1.9f, 0.1f, m.lit ? shining(light, 0.6f) : kDark, 14);
    if (m.lit) fire(m, {0, 0, 5.5f}, 1.5f, 5, light);
}

} // namespace

void doorLanterns(Model& m, std::uint32_t light) {
    for (const Model::Door& d : m.doors()) { // above the door, where no window is
        const V hook = d.top + V{0, 0, 2.6f}, c = hook + d.out * 2;
        m.part();
        m.tube({hook, c}, {0.3f}, kOldIron);
        m.part();
        m.drum({c.x, c.y, c.z - 2.3f}, 0.85f, 1.0f, 1.9f, m.lit ? shining(light) : Paint{Stuff::Plain, 0xcfd3c4}, 8);
        m.part();
        if (!m.lit || !m.fromAbove) m.cone({c.x, c.y, c.z - 0.4f}, 1.2f, 0.8f, kOldIron, 8);
    }
}

const std::vector<Stamp>& cityLights() {
    static const std::vector<Stamp> all = [] {
        Model::Finish f;
        f.detail = 0.5f, f.ground = 0.7f, f.line = 0.8f;
        Model::Finish soft = f; // a light in the air has hardly an outline
        soft.line = 0.35f;
        return std::vector<Stamp>{
            {"citylamp", "Lamp", 1, kFireLight, lamp, f, nullptr},
            {"citytorch", "Torch", 1, 0xffa032, torch, f, nullptr},
            {"citybasket", "Fire basket", 1, 0xff9428, basket, f, nullptr},
            {"cityglobe", "Floating", 1, 0x8fd0ff, globe, soft, nullptr},
            {"citycrystals", "Crystals", 1, 0xb98cff, crystals, f, nullptr},
            {"cityrunes", "Rune stone", 1, 0x5fe6c4, runeStone, f, nullptr},
            {"cityflame", "Everburning", 1, 0x6fa8ff, everburning, f, nullptr},
        };
    }();
    return all;
}

} // namespace dnd::stamps
