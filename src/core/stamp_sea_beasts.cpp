// Sea serpents and krakens among the stamps (#261).

#include "core/stamp_creature.h"
#include "core/stamp_sea.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr float kPi = 3.14159265f;

std::uint32_t blend(std::uint32_t a, std::uint32_t b, float t) {
    std::uint32_t out = 0;
    for (const int s : {16, 8, 0}) {
        const float x = static_cast<float>(a >> s & 255), y = static_cast<float>(b >> s & 255);
        out |= static_cast<std::uint32_t>(std::lround(x + (y - x) * t)) << s;
    }
    return out;
}

// Where something comes out of the water: what is below goes under, with foam around it.
void surface(Creature& c, bool parchment, float x, float y, float r) {
    c.sink({x, y, r * 1.35f});
    const Hide foam{kFoam, false, 0, 1.2f, 0, 0};
    for (int i = 0; i < 3; ++i) {
        const float w = r * (1.25f + 0.42f * static_cast<float>(i)),
                    from = i == 0 ? -0.25f : 0.05f + 0.35f * static_cast<float>(i - 1), len = i == 0 ? 3.6f : 1.5f;
        Limb l;
        for (int j = 0; j <= 14; ++j) {
            const float t = static_cast<float>(j) / 14, a = from + len * t;
            l.push_back({x + w * std::cos(a), y + 0.6f + w * 0.3f * std::sin(a) + 0.25f * std::sin(t * 21),
                         (i == 0 ? 0.6f : 0.3f) * std::sin(kPi * (0.06f + 0.88f * t))});
        }
        if (parchment)
            c.ink(l, foam, i == 0 ? 0.55f : 0.4f);
        else
            c.flesh({l}, 0, foam);
    }
}

// A fin along a limb's left side (its back, when drawn from the head), from dab `a` to `b`.
void sail(Creature& c, const Limb& body, float a, float b, int spines, float tall, const Hide& skin, const Hide& bone) {
    const Limb l = smooth(body);
    std::vector<Limb> bones;
    for (int i = 0; i <= spines; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(spines);
        const auto at = std::clamp<std::size_t>(
            static_cast<std::size_t>((a + (b - a) * t) * static_cast<float>(l.size() - 1)), 1, l.size() - 2);
        const float dx = l[at + 1].x - l[at - 1].x, dy = l[at + 1].y - l[at - 1].y, n = std::hypot(dx, dy) + 1e-4f;
        const float up = tall * (0.35f + 0.65f * std::sin(kPi * std::min(1.0f, 0.12f + t * 0.88f)));
        const V out{dy / n, -dx / n, 0}, back{dx / n, dy / n, 0};
        const float r = l[at].r * 0.7f;
        bones.push_back({{l[at].x + out.x * r, l[at].y + out.y * r, 0.45f},
                         {l[at].x + out.x * (r + up * 0.6f) + back.x * up * 0.12f,
                          l[at].y + out.y * (r + up * 0.6f) + back.y * up * 0.12f, 0.35f},
                         {l[at].x + out.x * (r + up) + back.x * up * 0.4f,
                          l[at].y + out.y * (r + up) + back.y * up * 0.4f, 0.05f}});
    }
    for (std::size_t i = 0; i + 1 < bones.size(); ++i) c.web(bones[i], bones[i + 1], 0.3f, skin);
    for (const Limb& q : bones) c.flesh({q}, 0, bone);
}

// A serpent's head, looking left; its neck joins at (x, y).
void serpentHead(Creature& c, float x, float y, float k, const Hide& hide, const Hide& skin) {
    const auto at = [&](float u, float v, float r) { return Dab{x + u * k, y + v * k, r * k}; };
    const Hide bone{0xe9d9b0, false, 0, 1, 0.8f, 0}, gum{0x6d2230, false, 0, 0.8f, 0.6f, 0},
        dark = {hide.color, true, 0, 0.8f, 0.9f, 0};
    // The frill: long spines with skin between, fanned out behind the jaw.
    std::vector<Limb> spines;
    for (int i = 0; i < 6; ++i) {
        const float a = -1.25f + 0.48f * static_cast<float>(i),
                    len = 13.5f - 1.1f * std::fabs(static_cast<float>(i) - 1.6f);
        spines.push_back({at(0.5f, 1, 0.6f), at(0.5f + len * 0.6f * std::cos(a), 1 + len * 0.6f * std::sin(a), 0.5f),
                          at(0.5f + len * std::cos(a + 0.12f), 1 + len * std::sin(a + 0.12f), 0.05f)});
    }
    for (std::size_t i = 0; i + 1 < spines.size(); ++i) c.web(spines[i], spines[i + 1], 0.24f, skin);
    for (const Limb& s : spines) c.flesh({s}, 0, dark);
    // Mouth, lower jaw and teeth, then the skull over them.
    c.flesh({{at(-3, 3.2f, 2.2f), at(-10, 5, 1.8f), at(-15, 5.4f, 1.0f)}}, 0, gum);
    c.flesh({{at(0, 4, 3.0f), at(-7, 7.2f, 1.9f), at(-13.5f, 9, 1.3f), at(-17.4f, 8.6f, 0.7f)}}, 0, hide,
            {at(0.5f, 3, 3)});
    for (int i = 0; i < 5; ++i) {
        const float t = static_cast<float>(i) / 4, u = -8 - 8.4f * t, v = 6.2f + 1.5f * t;
        c.flesh({{at(u, v, 0.55f), at(u + 0.2f, v - 2.2f, 0.05f)}}, 0, bone);
    }
    for (int i = 0; i < 6; ++i) {
        const float t = static_cast<float>(i) / 5, u = -6.6f - 11.6f * t, v = 1.9f + 0.9f * t,
                    len = i == 5 || i == 2 ? 3.4f : 2.4f;
        c.flesh({{at(u, v, 0.6f), at(u - 0.2f, v + len, 0.05f)}}, 0, bone);
    }
    c.flesh({{at(3, 0.6f, 4), at(-2, -0.4f, 4.4f), at(-8, 0, 3.1f), at(-14, 0.8f, 2.3f), at(-19, 1.4f, 1.8f)},
             {at(1, -3, 1.3f), at(-5, -3.3f, 1.4f), at(-8.5f, -2, 0.9f)},
             {at(-17.6f, -0.4f, 1.0f), at(-19, -0.2f, 0.9f)}},
            1.2f, {hide.color, true, 0, 1.04f, 1, hide.hair}, {at(4.5f, 1.6f, 4)});
    // Horns, eye, brow and nostril.
    c.flesh({{at(0, -3.4f, 1.3f), at(5, -6.2f, 1.0f), at(11, -7, 0.05f)}}, 0, bone);
    c.flesh({{at(-6.2f, -1.3f, 1.15f), at(-5.3f, -1.2f, 1.0f)}}, 0, {0xffcf3a, false, 0, 1.2f, 0.9f, 0});
    c.ink({at(-5.9f, -2.1f, 0.2f), at(-5.7f, -0.5f, 0.2f)}, hide);
    c.ink({at(-9.6f, -0.9f, 0.05f), at(-6.4f, -2.5f, 0.5f), at(-2.6f, -2.6f, 0.05f)}, hide);
    c.ink({at(-18.6f, 0.2f, 0.1f), at(-17.6f, 0.6f, 0.35f)}, hide);
    c.ink({at(-18, 2.7f, 0.05f), at(-9, 2.5f, 0.25f), at(-3, 3.4f, 0.2f), at(-0.5f, 2, 0.05f)}, hide, 0.8f);
}

void tailFin(Creature& c, const Limb& tail, const Hide& hide, const Hide& skin) {
    const Dab tip = tail.back(), before = tail[tail.size() - 2];
    const float a = std::atan2(tip.y - before.y, tip.x - before.x);
    std::vector<Limb> b;
    for (int i = 0; i < 4; ++i) {
        const float t = a + 0.42f * (static_cast<float>(i) - 1.5f), len = i == 0 || i == 3 ? 12.0f : 8.5f;
        b.push_back({{before.x, before.y, 0.7f},
                     {tip.x + 0.4f * len * std::cos(t), tip.y + 0.4f * len * std::sin(t), 0.5f},
                     {tip.x + len * std::cos(t), tip.y + len * std::sin(t), 0.05f}});
    }
    for (std::size_t i = 0; i + 1 < b.size(); ++i) c.web(b[i], b[i + 1], 0.25f, skin);
    for (const Limb& l : b) c.flesh({l}, 0, hide);
}

struct Arm {
    float x, y, heading, len, bend, curl, r; // starts there; turns by `bend` along its way, by `curl` at its tip
};
Limb armOf(const Arm& a) {
    Limb l;
    constexpr int kSteps = 22;
    float x = a.x, y = a.y, h = a.heading;
    for (int i = 0; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps, step = a.len / kSteps * (1.35f - 0.95f * t);
        l.push_back({x, y, a.r * std::pow(1 - t, 0.8f) + 0.45f});
        h += (a.bend * (1 - t) * 1.6f + a.curl * std::pow(t, 2.6f) * 3.4f) / kSteps;
        x += step * std::cos(h), y += step * std::sin(h);
    }
    return l;
}
// A tentacle, suckers on the side it curls to.
void tentacle(Creature& c, const Arm& a, const Hide& hide, float from = 0) {
    const Limb l = armOf(a);
    c.flesh({l}, 0, hide);
    const float side = a.curl > 0 ? 1.0f : -1.0f;
    const Limb s = smooth(l, 4);
    const Hide cup{0xe8c3a4, false, 0, hide.dim * 1.02f, 0.55f, 0}, pit{0x8f4a48, false, 0, hide.dim, 0, 0};
    float gone = 0, next = 2;
    for (std::size_t i = 1; i + 6 < s.size(); ++i) {
        const float dx = s[i + 1].x - s[i - 1].x, dy = s[i + 1].y - s[i - 1].y, n = std::hypot(dx, dy) + 1e-4f,
                    r = s[i].r;
        gone += std::hypot(s[i].x - s[i - 1].x, s[i].y - s[i - 1].y);
        if (gone < next || gone < from) continue;
        next = gone + r * 0.95f + 0.35f;
        const float ox = -dy / n * side * r * 0.62f, oy = dx / n * side * r * 0.62f, q = r * 0.33f;
        if (q < 0.25f) break;
        c.flesh({{{s[i].x + ox, s[i].y + oy, q}, {s[i].x + ox + 0.05f, s[i].y + oy, q}}}, 0, cup);
        c.flesh({{{s[i].x + ox, s[i].y + oy, q * 0.4f}, {s[i].x + ox + 0.05f, s[i].y + oy, q * 0.4f}}}, 0, pit);
    }
}

} // namespace

Model::Picture seaSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const std::uint32_t belly = 0xd9cf9c;
    const Hide hide{color, true, belly, 1, 1, 0.8f}, far{color, true, belly, 0.9f, 1, 0.8f};
    const Hide skin{blend(color, 0xd9a24a, 0.5f), true, 0, 1, 0.8f, 0},
        bone{blend(color, 0x20302c, 0.3f), true, 0, 1, 0.8f, 0};
    if (variant == 0) { // loops of it rise from the water
        Creature c(134, 84, scale, parchment, 41);
        const float sea = 70;
        const Limb tail{{116, sea + 6, 2.8f}, {116, sea - 9, 2.4f}, {121, sea - 20, 1.7f}, {119, sea - 29, 1.1f}};
        tailFin(c, tail, bone, skin);
        c.flesh({tail}, 0, {color, true, 0, 0.94f, 1, 0.8f});
        surface(c, parchment, 116, sea, 2.8f);
        const Limb third{{94, sea + 8, 3.9f},
                         {95.5f, sea - 6, 4.0f},
                         {102, sea - 13, 3.8f},
                         {108, sea - 6, 3.4f},
                         {109, sea + 8, 3.2f}};
        sail(c, third, 0.24f, 0.78f, 5, 5, skin, bone);
        c.flesh({third}, 0, far);
        surface(c, parchment, 94.5f, sea, 4);
        surface(c, parchment, 109, sea, 3.4f);
        const Limb second{{64, sea + 8, 5.8f},
                          {65.5f, sea - 10, 5.8f},
                          {75, sea - 23, 5.5f},
                          {85, sea - 11, 5.0f},
                          {87, sea + 8, 4.7f}};
        sail(c, second, 0.2f, 0.8f, 7, 7.5f, skin, bone);
        c.flesh({second}, 0, hide);
        surface(c, parchment, 64.5f, sea, 5.8f);
        surface(c, parchment, 87, sea, 4.8f);
        const Limb neck{{30, 17, 4.6f}, {39, 20, 5.3f}, {43, 32, 6.0f},
                        {40, 46, 6.7f}, {42, 60, 7.2f}, {45, sea + 10, 7.4f}};
        sail(c, neck, 0.16f, 0.8f, 9, 8, skin, bone);
        c.flesh({neck}, 0, hide);
        surface(c, parchment, 44.4f, sea + 1, 7.3f);
        serpentHead(c, 28, 16, 1.12f, hide, skin);
        return c.finish();
    }
    // Reared up over its own coils.
    Creature c(112, 108, scale, parchment, 43);
    const float sea = 90;
    const Limb tail{{95, sea + 4, 3.2f}, {97, sea - 14, 2.8f}, {92, sea - 27, 2.0f}, {97, sea - 38, 1.1f}};
    tailFin(c, tail, bone, skin);
    c.flesh({tail}, 0, {color, true, 0, 0.94f, 1, 0.8f});
    surface(c, parchment, 95.4f, sea - 1, 3.2f);
    const Limb back{{24, sea + 4, 6},     {26, sea - 14, 6.2f}, {42, sea - 27, 6.4f},
                    {64, sea - 27, 6.2f}, {80, sea - 14, 5.8f}, {83, sea + 4, 5.4f}};
    sail(c, back, 0.16f, 0.84f, 10, 6.5f, skin, bone);
    c.flesh({back}, 0, far);
    surface(c, parchment, 24.6f, sea - 2, 6.2f);
    surface(c, parchment, 83, sea - 2, 5.6f);
    const Limb neck{{41, 17, 4.8f}, {50, 20, 5.6f}, {54, 32, 6.4f},     {48, 47, 7.0f},
                    {47, 61, 7.4f}, {56, 76, 7.6f}, {58, sea + 8, 7.6f}};
    sail(c, neck, 0.14f, 0.66f, 9, 8.5f, skin, bone);
    c.flesh({neck}, 0, hide);
    surface(c, parchment, 57.6f, sea - 3, 7.4f);
    const Limb front{
        {33, sea + 12, 6.4f}, {35, sea - 1, 6.6f}, {50, sea - 11, 6.9f}, {66, sea - 2, 6.6f}, {69, sea + 12, 6.2f}};
    c.flesh({front}, 0, hide);
    surface(c, parchment, 34, sea + 4, 6.6f);
    surface(c, parchment, 68.4f, sea + 4, 6.4f);
    serpentHead(c, 39, 16, 1.18f, hide, skin);
    return c.finish();
}

Model::Picture kraken(float scale, bool parchment, std::uint32_t color, int variant) {
    const Hide hide{color, true, 0, 1, 1, 0.25f}, far{color, true, 0, 0.82f, 0.9f, 0.2f};
    const auto rise = [&](Creature& c, const Arm& a, const Hide& h, float sea) {
        tentacle(c, a, h);
        surface(c, parchment, a.x, sea, a.r + 0.4f);
    };
    if (variant == 0) {
        Creature c(134, 108, scale, parchment, 51);
        for (const Arm& a : {Arm{34, 82, -1.75f, 74, -0.9f, 4.0f, 5}, Arm{98, 82, -1.35f, 76, 0.9f, -4.0f, 5},
                             Arm{48, 80, -1.9f, 72, 0.5f, -4.2f, 4.6f}, Arm{86, 80, -1.2f, 68, -0.5f, 4.2f, 4.6f}})
            rise(c, a, far, a.y - 6);
        // Its head: a great sack, heavy brows, eyes to both sides.
        c.flesh({{{84, 27, 11}, {75, 33, 19}, {67, 46, 21}, {66, 62, 18}, {66, 84, 20}},
                 {{52, 58, 5}, {56, 54, 5}, {62, 57, 3.4f}},
                 {{80, 58, 5}, {76, 54, 5}, {70, 57, 3.4f}}},
                3, hide);
        for (const float s : {-1.0f, 1.0f}) {
            c.flesh({{{66 + 10.6f * s, 62.6f, 3.3f}, {66 + 11.4f * s, 62.6f, 3.3f}}}, 0,
                    {0xf2c33c, false, 0, 1.12f, 1.2f, 0});
            c.flesh({{{66 + 9.0f * s, 62.9f, 0.7f}, {66 + 11.0f * s, 63.1f, 1.1f}, {66 + 13.0f * s, 62.9f, 0.7f}}}, 0,
                    {0x1c1014, false, 0, 0.6f, 0, 0});
            c.flesh({{{66 + 5.6f * s, 62.4f, 1.2f}, {66 + 10 * s, 58.8f, 2.4f}, {66 + 16 * s, 59, 1.4f}}}, 0,
                    {color, true, 0, 0.96f, 1, 0});
            for (int i = 0; i < 3; ++i)
                c.ink({{66 + (3.0f + 2.2f * static_cast<float>(i)) * s, 50.0f - 3 * static_cast<float>(i), 0.05f},
                       {66 + (6.0f + 2.4f * static_cast<float>(i)) * s, 47.5f - 3.4f * static_cast<float>(i), 0.3f},
                       {66 + (10.0f + 2 * static_cast<float>(i)) * s, 47.5f - 3.8f * static_cast<float>(i), 0.05f}},
                      hide, 0.6f);
        }
        for (int i = 0; i < 16; ++i) { // spots
            const float a = 2.4f * static_cast<float>(i), d = 3 * std::sqrt(static_cast<float>(i));
            const float x = 76 + d * std::cos(a) * 0.95f, y = 30 + d * std::sin(a) * 1.1f,
                        r = 0.5f + 0.8f * paint::unitOf(paint::hashOf(760, i, 2));
            c.flesh({{{x, y, r}, {x + 0.7f, y, r}}}, 0, {blend(color, 0x3a1420, 0.35f), true, 0, 1, 0, 0});
        }
        surface(c, parchment, 66, 79, 18.5f);
        for (const Arm& a : {Arm{16, 92, -1.2f, 56, -0.9f, -4.0f, 5}, Arm{117, 92, -1.95f, 56, 0.9f, 4.0f, 5},
                             Arm{44, 98, -2.0f, 50, 1.2f, 4.4f, 4.8f}, Arm{89, 98, -1.15f, 50, -1.2f, -4.4f, 4.8f}})
            rise(c, a, hide, a.y - 6);
        return c.finish();
    }
    // Dragging a ship down: some arms behind it, some across it.
    const float w = 128, h = 126;
    Creature behind(w, h, scale, parchment, 53), front(w, h, scale, parchment, 54);
    for (const Arm& a : {Arm{98, 80, -1.35f, 92, -1.0f, -4.0f, 5.4f}, Arm{26, 86, -1.7f, 84, 0.8f, 4.0f, 5.2f},
                         Arm{70, 72, -1.5f, 80, 0.5f, 4.2f, 5}})
        rise(behind, a, far, a.y - 6);
    Model::Picture out = behind.finish();
    Model m(11);
    sailingShip(m, 0xe2d3ac, 0);
    const Model::Picture ship = m.draw(scale, {parchment, 1.5f, 0, 1, 0});
    over(out, ship, static_cast<int>(17 * scale), static_cast<int>(14 * scale));
    rise(front, {112, 94, -1.45f, 90, -3.3f, -4.0f, 6}, hide, 88);
    rise(front, {16, 112, -0.9f, 86, 0.3f, -4.2f, 6.2f}, hide, 107);
    rise(front, {66, 118, -1.2f, 78, -1.5f, -4.2f, 5.8f}, hide, 113);
    rise(front, {104, 112, -1.5f, 48, 0.9f, 4.2f, 4.8f}, hide, 107);
    over(out, front.finish(), 0, 0);
    return out;
}

} // namespace dnd::stamps
