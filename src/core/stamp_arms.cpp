// An octopus and giant tentacles (#554) as colored pen drawings (#548).

#include "core/stamp_beast_pen.h"
#include "core/stamp_creature.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dnd::stamps {

Model::Picture octopus(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(134, 124, scale, 9700 + static_cast<std::uint32_t>(variant));
    Beast b(d);
    b.shadows(false);
    const Tone main = toneOf(color), line = mix(lit(main, 0.45f), toneOf(0x3a2440), 0.5f),
               teal = mix(main, toneOf(0x74b4a8), 0.95f);
    Skin skin{{mix(main, toneOf(0xd4b0c8), 0.5f), main, lit(main, 0.5f), line}};
    skin.pen = 1.25f, skin.scales = 0.2f, skin.rough = 0.4f, skin.other = teal, skin.turns = 1;
    const PenColors cup{mix(teal, toneOf(0xecf4ea), 0.7f), mix(teal, toneOf(0xe4f0e6), 0.35f), mix(main, line, 0.5f),
                        line};
    const auto turned = [&](Path p) {
        if (variant == 1)
            for (Spot& q : p) q.x = 134 - q.x;
        return p;
    };
    const auto arm = [&](const Path& way, float full, float side, int salt) {
        const float thick = full * 0.86f;
        const Body l = bodyOf(turned(way),
                              {thick, thick * 0.9f, thick * 0.74f, thick * 0.58f, thick * 0.42f, thick * 0.24f, 0.2f});
        const float s = variant == 1 ? -side : side;
        b.body(l, skin, salt);
        cups(b, l, 0.24f, 0.95f, s, cup, salt, 0.36f);
        cups(b, l, 0.36f, 0.72f, s * 0.62f, cup, salt + 60, 0.22f);
    };
    arm({{70, 50}, {84, 42}, {94, 30}, {96, 15}, {87, 6}, {75, 8}, {68, 17}, {60, 22}, {50, 17}, {43, 21}}, 6.6f, 1, 1);
    arm({{56, 56}, {44, 51}, {34, 39}, {26, 25}, {15, 19}, {6, 26}, {5, 38}, {10, 47}}, 6.6f, 1, 100);
    arm({{74, 57}, {90, 60}, {101, 51}, {102, 37}, {111, 27}, {122, 32}, {123, 46}, {114, 58}, {117, 69}, {126, 67}},
        6.4f, -1, 200);
    arm({{76, 62}, {95, 71}, {110, 74}, {122, 84}, {121, 98}, {111, 102}, {107, 95}}, 6, -1, 300);
    // The sack, heavy and leaning back, then the head with its brow.
    const Path sack = shaky(turned({{60, 48},
                                    {64, 36},
                                    {74, 26},
                                    {87, 23},
                                    {98, 29},
                                    {101, 41},
                                    {95, 52},
                                    {84, 59},
                                    {70, 62},
                                    {60, 58},
                                    {60, 48}}),
                            5, d, 1, 0.3f);
    const PenColors hide = skin.c;
    b.plate(sack, hide, 0, 400, 1.3f);
    for (const Path& p : {Path{{76, 30}, {83, 33}, {90, 31}}, Path{{80, 37}, {88, 40}, {95, 37}},
                          Path{{84, 46}, {90, 47}, {95, 44}}, Path{{70, 33}, {73, 38}, {72, 44}}})
        b.line(turned(p), 0.9f, line, 0.2f, 0.1f);
    for (const Spot& q : {Spot{86, 28}, Spot{92, 34}, Spot{78, 41}, Spot{88, 52}, Spot{97, 42}}) {
        Path ring;
        for (int i = 0; i <= 9; ++i)
            ring.push_back({q.x + 1.3f * std::cos(0.7f * static_cast<float>(i)),
                            q.y + 1.0f * std::sin(0.7f * static_cast<float>(i))});
        b.line(turned(ring), 0.6f, line, 1, 0.4f);
    }
    arm({{56, 63}, {44, 69}, {31, 66}, {21, 58}, {10, 63}, {8, 77}, {17, 87}, {28, 84}, {28, 75}}, 6.8f, 1, 500);
    arm({{72, 63},
         {88, 66},
         {102, 74},
         {107, 88},
         {98, 100},
         {85, 96},
         {80, 85},
         {71, 81},
         {65, 91},
         {68, 103},
         {58, 108}},
        6.8f, -1, 600);
    arm({{66, 66}, {65, 80}, {57, 93}, {45, 99}, {42, 107}, {49, 111}}, 5.8f, -1, 700);
    arm({{58, 65}, {52, 78}, {38, 86}, {25, 95}, {22, 109}, {33, 118}, {46, 112}, {58, 115}, {68, 119}}, 6.8f, 1, 800);
    Path brow; // lumpy, hanging over the eyes
    for (int q = 0; q <= 72; ++q) {
        const float g = 2 * kPi * static_cast<float>(q) / 72,
                    lump = 1 + 0.085f * std::abs(std::sin(g * 4.5f + 0.6f)) + 0.05f * std::sin(g * 3 + 1),
                    low = std::sin(g);
        brow.push_back(
            {63 + 12.2f * lump * std::cos(g) * (low > 0 ? 1 - 0.22f * low : 1.0f), 55.5f + 12.6f * lump * low});
    }
    brow = turned(brow);
    b.plate(brow, hide, 0, 900, 1.2f);
    for (const Path& p :
         {Path{{53, 52}, {58, 48}, {63, 51}}, Path{{64, 50}, {69, 47}, {74, 52}}, Path{{61, 46}, {63, 52}, {62, 58}},
          Path{{55, 62}, {58, 66}, {57, 70}}, Path{{64, 62}, {65, 67}, {63, 71}}, Path{{70, 61}, {71, 65}, {69, 69}}})
        b.line(turned(p), 1.0f, line, 0.3f, 0.1f);
    for (const float s : {0.0f, 1.0f}) { // narrow eyes
        const float x = 56 + 13 * s, y = 56 - 0.6f * s, w = s > 0 ? -1.0f : 1.0f;
        b.spot(turned({{x - 3.4f, y - 1.6f * w}, {x, y - 1.5f}, {x + 3.4f, y + 1.6f * w}, {x, y + 2}}), line);
        b.spot(turned({{x - 1.5f, y - 0.2f}, {x, y - 0.7f}, {x + 1.5f, y + 0.4f}, {x, y + 1.1f}}), toneOf(0xb8c0a0));
    }
    b.finish(parchment);
    return d.finish(parchment, color);
}

Model::Picture tentacles(float scale, bool parchment, std::uint32_t color, int variant) {
    static constexpr std::array<Spot, 3> kSizes = {{{132, 106}, {96, 120}, {128, 98}}};
    const Spot size = kSizes[static_cast<std::size_t>(std::clamp(variant, 0, 2))];
    Drawn d(size.x, size.y, scale, 9800 + static_cast<std::uint32_t>(variant));
    Beast b(d);
    b.shadows(false);
    const Tone main = toneOf(color), line = mix(lit(main, 0.3f), toneOf(0x1a0e10), 0.6f);
    Skin skin{{mix(main, toneOf(0xd8a89c), 0.5f), main, lit(main, 0.45f), line}};
    skin.pen = 1.5f, skin.scales = 1.7f, skin.other = lit(main, 0.72f), skin.turns = 0.8f;
    const PenColors cup{toneOf(0xc4a090), mix(main, toneOf(0xb08878), 0.6f), lit(main, 0.42f), line};
    const auto one = [&](const Path& way, float thick, float side, bool wet, int salt) {
        Body l = bodyOf(way, {thick * (wet ? 0.97f : 0.55f), thick, thick * 0.97f, thick * 0.88f, thick * 0.75f,
                              thick * 0.6f, thick * 0.45f, thick * 0.3f, thick * 0.15f, 0.1f});
        l.wet0 = wet;
        b.body(l, skin, salt);
        cups(b, l, wet ? 0.17f : 0.04f, 0.92f, side, cup, salt, 0.27f);
        cups(b, l, wet ? 0.24f : 0.02f, 0.40f, side * 0.55f, cup, salt + 60, 0.17f);

        if (wet) b.ripples(way.front(), thick * 1.25f, salt + 50);
    };
    if (variant == 0) // stretched out on the water, as long as a ship
        one({{27, 11},
             {17, 27},
             {23, 51},
             {40, 71},
             {62, 84},
             {86, 84},
             {105, 71},
             {113, 52},
             {107, 35},
             {92, 27},
             {78, 23},
             {70, 11}},
            12.5f, 1, false, 1);
    else if (variant == 1) // risen, about to strike
        one({{46, 106}, {43, 90}, {49, 73}, {61, 57}, {64, 38}, {52, 23}, {34, 21}, {24, 33}, {31, 45}, {40, 38}},
            11.5f, 1, true, 1);
    else { // several at once
        one({{60, 72}, {61, 56}, {55, 41}, {59, 26}, {70, 17}, {80, 24}, {76, 33}}, 6.2f, -1, true, 1);
        one({{101, 80}, {102, 62}, {108, 45}, {104, 27}, {91, 19}, {82, 29}, {89, 37}}, 6.8f, 1, true, 200);
        one({{27, 86}, {25, 68}, {34, 51}, {33, 34}, {21, 22}, {10, 29}, {15, 40}}, 7.6f, 1, true, 400);
    }
    b.finish(parchment);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
