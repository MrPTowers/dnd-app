// The creatures' drawings (#261). Units; y goes down; they face left, towards the light.

#include "core/stamp_creature.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

std::uint32_t blend(std::uint32_t a, std::uint32_t b, float t,
                    float f = 1) { // from a towards b, then lighter or darker
    std::uint32_t out = 0;
    for (int s = 16; s >= 0; s -= 8) {
        const auto p = static_cast<float>(a >> s & 255), q = static_cast<float>(b >> s & 255);
        out |= static_cast<std::uint32_t>(std::clamp((p + (q - p) * t) * f, 0.0f, 255.0f)) << s;
    }
    return out;
}

} // namespace

// A dragon on the wing, from the side: wings raised, neck drawn back, legs tucked, tail trailing.
Model::Picture dragon(float scale, bool parchment, std::uint32_t color) {
    Creature c(124, 118, scale, parchment, 5);
    const Hide hide{color, true, blend(color, 0xecd6a0, 0.8f), 1, 1, 0.8f}, plain{color, true, 0, 1, 1, 0.8f},
        far{color, true, 0, 0.74f, 1, 0};
    const std::uint32_t skin = blend(color, 0xe08a3c, 0.45f, 1.08f);
    const Hide wingNear{skin, true, 0, 1, 1, 0}, wingFar{skin, true, 0, 0.78f, 1, 0};
    const Hide bone{0xe6d3a4, false, 0, 1, 0.9f, 0}, horn{0xcdb285, false, 0, 1, 0.9f, 0},
        spike{blend(color, 0xf0c070, 0.45f), true, 0, 1, 0.8f, 0};

    const auto claws = [&](float x, float y, float dx, float dy, const Hide& h) { // three toes and their claws
        for (int i = 0; i < 3; ++i) {
            const float a = (static_cast<float>(i) - 1) * 0.42f, ca = std::cos(a), sa = std::sin(a);
            const float ex = dx * ca - dy * sa, ey = dx * sa + dy * ca;
            c.flesh({{{x, y, 1.25f}, {x + ex * 0.55f, y + ey * 0.55f - 0.5f, 1.0f}, {x + ex, y + ey, 0.85f}}}, 0, h,
                    {{x, y, 1.6f}});
            c.flesh({{{x + ex, y + ey, 0.7f},
                      {x + ex * 1.35f, y + ey * 1.35f + 0.5f, 0.45f},
                      {x + ex * 1.5f, y + ey * 1.5f + 1.7f, 0.05f}}},
                    0, bone);
        }
    };
    struct Wing {
        Dab shoulder, elbow, wrist;
        std::vector<std::pair<Dab, Dab>> fingers; // each one's bend and tip, from the front
        Dab body;                                 // where the skin joins the back
    };
    const auto fingers = [](const Wing& w) {
        std::vector<Limb> bones;
        bones.reserve(w.fingers.size());
        for (const auto& [bow, tip] : w.fingers)
            bones.push_back({{w.wrist.x, w.wrist.y, 1.15f}, {bow.x, bow.y, 0.8f}, {tip.x, tip.y, 0.12f}});
        return bones;
    };
    const auto wingSkin = [&](const Wing& w,
                              const Hide& web) { // from the body outwards, each panel over the one behind it
        const std::vector<Limb> bones = fingers(w);
        const Limb& last = bones.back();
        Hide plainWeb = web;
        plainWeb.line = 0, plainWeb.dim *= 0.86f;
        c.web({w.elbow, last[1], last[2]},
              {w.shoulder, {(w.shoulder.x + w.body.x) / 2, (w.shoulder.y + w.body.y) / 2, 0}, w.body}, 0.20f, web);
        c.web({w.wrist, w.elbow}, {last[0], last[1]}, 0, plainWeb);
        for (std::size_t i = bones.size() - 1; i > 0; --i) c.web(bones[i - 1], bones[i], 0.20f, web);
    };
    const auto wingBones = [&](const Wing& w, const Hide& arm) {
        for (const Limb& b : fingers(w)) c.flesh({b}, 0, arm);
        c.flesh({{{w.wrist.x, w.wrist.y, 0.9f},
                  {w.wrist.x - 2.2f, w.wrist.y - 1.6f, 0.65f},
                  {w.wrist.x - 3.4f, w.wrist.y - 4.4f, 0.05f}}},
                0, bone);
        const Dab a = w.shoulder, b = w.elbow, d = w.wrist;
        c.flesh({{a, {(a.x + b.x) / 2 + 0.8f, (a.y + b.y) / 2 + 0.6f, a.r * 0.72f}, b},
                 {b, {(b.x + d.x) / 2 + 1.0f, (b.y + d.y) / 2, b.r * 1.12f}, d}},
                1.6f, arm, {{a.x, a.y, a.r * 1.5f}});
        c.ink({{b.x + 1.2f, b.y + 1.5f, 0.05f}, {b.x + 0.2f, b.y - 2, 0.24f}, {b.x - 1.2f, b.y - 7, 0.05f}}, arm, 0.6f);
    };

    // The far side first: wing and legs.
    const Wing back{
        {47, 66, 4},
        {45, 49, 2.3f},
        {37, 31, 1.6f},
        {{{33, 16, 0}, {37, 3, 0}}, {{43, 17, 0}, {57, 5, 0}}, {{49, 24, 0}, {68, 15, 0}}, {{51, 33, 0}, {69, 30, 0}}},
        {66, 62, 0}};
    wingSkin(back, wingFar);
    wingBones(back, far);
    c.flesh({{{45, 75, 4.5f}, {43, 83, 2.7f}, {35, 86, 1.8f}, {31.5f, 88, 1.6f}}}, 0, far);
    claws(31.5f, 88, -3.4f, 1.4f, far);
    c.flesh({{{75, 75, 5.5f}, {74, 85, 3.6f}, {83, 91, 2.0f}, {81, 96, 1.7f}}}, 0, far);
    claws(81, 96, -3.0f, 2.2f, far);

    // Horns and frill of the far side, then the body in one line from the snout to the tail.
    c.flesh({{{23.5f, 35, 1.5f}, {29, 28.5f, 1.2f}, {35.5f, 25.5f, 0.8f}, {41, 25.5f, 0.06f}}}, 0,
            {0xcdb285, false, 0, 0.8f, 0.9f, 0});
    const Limb spine = {{19, 38, 3.4f},     {25, 39.5f, 3.9f}, {30, 44, 3.9f},    {32.5f, 51, 4.3f}, {35, 59, 5.6f},
                        {41, 66, 7.8f},     {49, 70, 9.0f},    {59, 70.5f, 8.0f}, {68, 69, 6.6f},    {77, 70, 6.6f},
                        {86, 74, 4.7f},     {95, 79, 3.4f},    {104, 80, 2.5f},   {111, 75, 1.9f},   {113, 66, 1.4f},
                        {109, 58.5f, 1.0f}, {103, 56, 0.7f}};
    { // spikes along the back, leaning backwards
        const Limb s = smooth(spine, 8);
        for (std::size_t i = 9; i + 6 < s.size(); i += 4) {
            if (i > 47 && i < 52) continue;
            const float dx = s[i + 1].x - s[i - 1].x, dy = s[i + 1].y - s[i - 1].y, l = std::hypot(dx, dy), tx = dx / l,
                        ty = dy / l;
            const float nx = ty, ny = -tx, r = s[i].r, tall = 1.5f + r * 0.42f; // out of the back
            const float bx = s[i].x + nx * (r - 0.6f), by = s[i].y + ny * (r - 0.6f);
            c.flesh({{{bx, by, 0.5f + r * 0.12f},
                      {bx + nx * tall * 0.6f + tx * tall * 0.25f, by + ny * tall * 0.6f + ty * tall * 0.25f,
                       0.3f + r * 0.05f},
                      {bx + nx * tall + tx * tall * 0.9f, by + ny * tall + ty * tall * 0.9f, 0.04f}}},
                    0, spike);
        }
    }
    // The tail's blade.
    c.flesh({{{105, 56.4f, 0.7f}, {101, 54.8f, 2.6f}, {97, 53.4f, 1.6f}, {92, 52, 0.05f}},
             {{102.5f, 55.6f, 0.8f}, {103.4f, 51.6f, 0.05f}},
             {{102, 55, 0.8f}, {101.4f, 59.4f, 0.05f}}},
            1.2f, plain);
    // The near wing's skin rises from behind the back; its arm is drawn last.
    const Wing front{{52, 67, 5.2f},
                     {62, 50, 2.8f},
                     {55, 28, 1.9f},
                     {{{61, 11, 0}, {80, 3, 0}},
                      {{71, 17, 0}, {99, 13, 0}},
                      {{76, 27, 0}, {106, 31, 0}},
                      {{75, 39, 0}, {99, 50, 0}}},
                     {80, 72, 0}};
    wingSkin(front, wingNear);
    c.flesh({spine}, 0, hide, {});
    // The muscles over shoulder and haunch grow out of it.
    c.flesh({{{44, 70, 6.6f}, {48, 78, 4.2f}, {50.5f, 83, 2.7f}, {43, 88.5f, 2.0f}, {38.5f, 91, 1.8f}}}, 0, plain,
            {{43, 62.5f, 8.0f}});
    claws(38.5f, 91, -3.8f, 1.6f, plain);
    c.flesh(
        {{{77, 72, 7.4f}, {71, 81, 5.4f}, {67.5f, 87, 3.4f}, {76, 92.5f, 2.4f}, {79, 95, 2.0f}, {74.5f, 100, 1.9f}}}, 0,
        plain, {{79.5f, 64, 8.4f}});
    claws(74.5f, 100, -4.0f, 1.8f, plain);
    c.ink({{42, 79, 0.05f}, {46.5f, 79.6f, 0.3f}, {50, 77, 0.05f}}, plain, 0.6f);
    c.ink({{54, 64, 0.05f}, {58, 67, 0.22f}, {60, 72, 0.05f}}, plain, 0.5f);
    c.ink({{61, 65, 0.05f}, {64, 68, 0.22f}, {65, 72, 0.05f}}, plain, 0.5f);
    c.ink({{71, 76, 0.05f}, {75.5f, 79, 0.28f}, {76, 84, 0.05f}}, plain, 0.6f);
    c.ink({{36, 53, 0.05f}, {38, 58, 0.22f}, {42, 61, 0.05f}}, plain, 0.5f);

    // The head: jaws open, brow, frill of spikes, long horns.
    const Hide mouth{0x8c2f2c, false, 0, 0.9f, 0.6f, 0};
    c.flesh({{{20, 41, 2.4f}, {14, 44.5f, 1.7f}, {8.6f, 47.6f, 0.9f}}}, 0, mouth);
    c.flesh({{{23, 42, 2.6f}, {17, 45.2f, 1.7f}, {11, 48.6f, 1.15f}, {7.8f, 49.6f, 0.7f}}}, 0, plain,
            {{25, 40.5f, 3.0f}});
    c.flesh({{{15, 44, 0.8f}, {11, 45.6f, 0.65f}, {7.4f, 45.4f, 0.1f}}}, 0, {0xc25548, false, 0, 1, 0.6f, 0});
    for (const Dab& t : {Dab{9.4f, 47.9f, 1.5f}, Dab{12, 46.6f, 1.2f}, Dab{14.6f, 45.2f, 1.0f}})
        c.flesh({{{t.x, t.y, 0.42f}, {t.x - 0.2f, t.y - t.r, 0.04f}}}, 0, bone);
    c.flesh({{{27, 39.5f, 1.1f}, {31.5f, 40.5f, 0.7f}, {35, 39.6f, 0.05f}},
             {{26.5f, 42, 1.0f}, {30, 44.6f, 0.6f}, {33, 45, 0.05f}}},
            0, horn);
    for (const Dab& t : {Dab{5.6f, 41.3f, 2.4f}, Dab{8.0f, 41.8f, 1.5f}, Dab{10.4f, 42, 1.3f}, Dab{12.8f, 42, 1.1f}})
        c.flesh({{{t.x, t.y - 0.6f, 0.5f}, {t.x + 0.1f, t.y + t.r, 0.04f}}}, 0, bone);
    c.flesh({{{23.5f, 38, 4.0f}, {18, 37.2f, 3.4f}, {12, 38.6f, 2.3f}, {7.4f, 39.4f, 1.9f}, {5.2f, 40, 1.4f}},
             {{23, 34.6f, 1.4f}, {18.6f, 34.4f, 1.3f}, {15.4f, 36, 0.6f}},
             {{8.2f, 37.4f, 0.9f}, {6.2f, 37.9f, 0.8f}}},
            1.0f, plain, {{27.5f, 41, 4.4f}});
    c.flesh({{{22.5f, 34.4f, 1.8f}, {27, 28, 1.5f}, {33.5f, 23.6f, 1.05f}, {41, 22, 0.06f}}}, 0, bone, {});
    c.ink({{27, 29.6f, 0.05f}, {27.8f, 28.6f, 0.2f}, {27.6f, 27.4f, 0.05f}}, bone, 0.7f);
    c.ink({{30, 26.8f, 0.05f}, {30.7f, 25.8f, 0.2f}, {30.4f, 24.8f, 0.05f}}, bone, 0.7f);
    c.flesh({{{17.6f, 36.6f, 0.95f}, {16.4f, 37, 0.7f}}}, 0, {0xffc933, false, 0, 1.15f, 0.9f, 0});
    c.ink({{16.8f, 36.0f, 0.24f}, {16.9f, 37.5f, 0.2f}}, plain);
    c.ink({{20.6f, 35.2f, 0.1f}, {17.4f, 35.4f, 0.5f}, {14.6f, 37.2f, 0.1f}}, plain);
    c.ink({{6.4f, 38.4f, 0.1f}, {5.8f, 38.9f, 0.36f}, {6.4f, 39.4f, 0.1f}}, plain);
    c.ink({{22, 41.4f, 0.05f}, {20.4f, 39.4f, 0.22f}, {20.8f, 37.6f, 0.05f}}, plain, 0.6f);

    wingBones(front, plain);
    return c.finish();
}

} // namespace dnd::stamps
