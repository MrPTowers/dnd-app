// Sea serpents (#554): a horned one, a finned one, and a great one with antlers. They look left.

#include "core/stamp_beast_parts.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

// A head's own place: u runs from the snout (negative) to the neck at 0, v down; `turn` tips the snout down.
struct Pose {
    float x, y, k, turn;
    Dab at(float u, float v, float r) const {
        const float s = std::sin(turn), q = std::cos(turn);
        return {x + k * (u * q + v * s), y + k * (v * q - u * s), r * k};
    }
};

struct Side { // a spot on a limb's back
    float x, y, ox, oy, tx, ty, r;
};
Side backOf(const Limb& l, float t) {
    const auto i =
        std::clamp<std::size_t>(static_cast<std::size_t>(t * static_cast<float>(l.size() - 1)), 1, l.size() - 2);
    const float dx = l[i + 1].x - l[i - 1].x, dy = l[i + 1].y - l[i - 1].y, n = std::hypot(dx, dy) + 1e-4f;
    return {l[i].x, l[i].y, dy / n, -dx / n, dx / n, dy / n, l[i].r};
}

// Thorns along the back of a body, and smaller ones on its side.
void thorns(Creature& c, const Limb& body, float a, float b, int count, float tall, const Hide& h, bool flank) {
    const Limb l = smooth(body);
    for (int i = 0; i < count; ++i) {
        const float t = a + (b - a) * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
        const Side s = backOf(l, t);
        const float up = tall * (i % 2 ? 0.72f : 1.0f), in = s.r * 0.72f;
        c.flesh({{{s.x + s.ox * in, s.y + s.oy * in, tall * 0.2f},
                  {s.x + s.ox * (s.r + up * 0.5f) + s.tx * up * 0.2f, s.y + s.oy * (s.r + up * 0.5f) + s.ty * up * 0.2f,
                   tall * 0.11f},
                  {s.x + s.ox * (s.r + up) + s.tx * up * 0.75f, s.y + s.oy * (s.r + up) + s.ty * up * 0.75f, 0.04f}}},
                0, h);
        if (!flank) continue;
        const float w = s.r * (i % 2 ? 0.25f : -0.2f), q = tall * 0.42f;
        const Side m = backOf(l, std::min(b, t + 0.02f));
        c.flesh(
            {{{m.x + m.ox * w, m.y + m.oy * w, q * 0.28f},
              {m.x + m.ox * (w + q * 0.5f) + m.tx * q * 0.9f, m.y + m.oy * (w + q * 0.5f) + m.ty * q * 0.9f, 0.04f}}},
            0, h);
    }
}

// A fin along the back, skin between its spines.
void sail(Creature& c, const Limb& body, float a, float b, int spines, float tall, const Hide& skin, const Hide& bone) {
    const Limb l = smooth(body);
    std::vector<Limb> bones;
    for (int i = 0; i <= spines; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(spines);
        const Side s = backOf(l, a + (b - a) * t);
        const float up = tall * (0.45f + 0.55f * std::sin(3.14159f * std::min(1.0f, 0.15f + t * 0.8f))),
                    r = s.r * 0.75f;
        bones.push_back(
            {{s.x + s.ox * r, s.y + s.oy * r, 0.5f},
             {s.x + s.ox * (r + up * 0.6f) + s.tx * up * 0.15f, s.y + s.oy * (r + up * 0.6f) + s.ty * up * 0.15f, 0.4f},
             {s.x + s.ox * (r + up) + s.tx * up * 0.5f, s.y + s.oy * (r + up) + s.ty * up * 0.5f, 0.04f}});
    }
    for (std::size_t i = 0; i + 1 < bones.size(); ++i) c.web(bones[i], bones[i + 1], 0.45f, skin);
    for (const Limb& q : bones) c.flesh({q}, 0, bone);
}

// Skin stretched between spines that fan out from one place, `turns` and lengths in the head's own frame.
void fan(Creature& c, const Pose& p, float u, float v, const std::vector<std::pair<float, float>>& spines, float thick,
         const Hide& skin, const Hide& bone) {
    std::vector<Limb> bones;
    bones.reserve(spines.size());
    for (const auto& [a, len] : spines)
        bones.push_back({p.at(u, v, thick),
                         p.at(u + len * 0.55f * std::cos(a), v + len * 0.55f * std::sin(a), thick * 0.75f),
                         p.at(u + len * std::cos(a - 0.1f), v + len * std::sin(a - 0.1f), 0.04f)});
    for (std::size_t i = 0; i + 1 < bones.size(); ++i) c.web(bones[i], bones[i + 1], 0.4f, skin);
    for (const Limb& b : bones) c.flesh({b}, 0, bone);
}

void eye(Creature& c, const Pose& p, float u, float v, std::uint32_t color, const Hide& h) {
    c.flesh({{p.at(u - 0.5f, v, 1.0f), p.at(u + 0.5f, v, 0.9f)}}, 0, {color, false, 0, 1.15f, 0.9f, 0});
    c.ink({p.at(u - 0.1f, v - 0.7f, 0.22f), p.at(u, v + 0.7f, 0.2f)}, h);
    c.ink({p.at(u - 3.2f, v + 0.5f, 0.05f), p.at(u - 0.4f, v - 1.2f, 0.5f), p.at(u + 3.2f, v - 1.5f, 0.05f)}, h);
}

// The tail's end: spines with skin between them, out of the limb's last stretch.
void tailFin(Creature& c, const Limb& tail, float size, float wide, const Hide& skin, const Hide& bone) {
    const Dab tip = tail.back(), before = tail[tail.size() - 2];
    const float a = std::atan2(tip.y - before.y, tip.x - before.x);
    std::vector<Limb> b;
    for (int i = 0; i < 4; ++i) {
        const float t = a + wide * (static_cast<float>(i) - 1.5f), len = size * (i == 0 || i == 3 ? 1.0f : 0.62f);
        b.push_back({{before.x, before.y, 0.6f},
                     {tip.x + 0.4f * len * std::cos(t), tip.y + 0.4f * len * std::sin(t), 0.5f},
                     {tip.x + len * std::cos(t), tip.y + len * std::sin(t), 0.04f}});
    }
    for (std::size_t i = 0; i + 1 < b.size(); ++i) c.web(b[i], b[i + 1], 0.35f, skin);
    for (const Limb& l : b) c.flesh({l}, 0, bone);
}

} // namespace

Model::Picture hornedSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const Hide hide{color, true, 0, 1, 1.5f, 0.7f}, plain{color, true, 0, 1, 1.4f, 0.3f};
    const Hide thorn{blendColor(color, 0x86b8a4, 0.75f), true, 0, 1.02f, 1.1f, 0}, skin{0xd85a28, false, 0, 1, 1, 0},
        bone{0xdcd8c0, false, 0, 1, 0.8f, 0};
    const auto head = [&](Creature& c, const Pose& p) {
        const auto at = [&](float u, float v, float r) { return p.at(u, v, r); };
        fan(c, p, -3, -3, {{-1.75f, 19}, {-1.25f, 15}, {-0.9f, 13}}, 0.8f, skin, thorn); // the far ear
        c.flesh({{at(-3, 4, 2.6f), at(-10, 6.6f, 2), at(-15, 7.6f, 1.1f)}}, 0, {0x4a1c26, false, 0, 0.8f, 0.6f, 0});
        c.flesh({{at(1, 5, 3.6f), at(-6, 9, 2.4f), at(-12.5f, 11.4f, 1.6f), at(-16.5f, 10.6f, 0.7f)}}, 0, plain,
                {at(2, 3, 3.6f)});
        for (const float u : {-5.0f, -9.0f, -13.0f}) // spikes under the chin
            c.flesh({{at(u, 9.2f - 0.25f * u * 0.6f, 0.8f), at(u + 1.2f, 14.5f - 0.15f * u, 0.04f)}}, 0, thorn);
        for (int i = 0; i < 6; ++i) {
            const float u = -5.5f - 2.0f * static_cast<float>(i);
            c.flesh({{at(u, 6.9f - 0.12f * (u + 5), 0.6f), at(u + 0.1f, 4.4f - 0.1f * (u + 5), 0.04f)}}, 0, bone);
            c.flesh({{at(u - 1, 3.0f - 0.08f * (u + 5), 0.65f), at(u - 1.1f, 5.9f - 0.08f * (u + 5), 0.04f)}}, 0, bone);
        }
        c.flesh({{at(4, 0.6f, 5.6f), at(-2, -0.4f, 5.4f), at(-9, 0.6f, 3.9f), at(-15, 2, 2.9f), at(-19.5f, 3.2f, 2)},
                 {at(1, -4, 1.6f), at(-5, -4.2f, 1.7f), at(-9.5f, -2.6f, 0.9f)}},
                1.4f, plain, {at(6, 2, 5)});
        c.flesh({{at(-18, 1.6f, 1.5f), at(-20.4f, -1.2f, 1.0f), at(-20, -4.6f, 0.04f)}}, 0,
                thorn); // the horn on its nose
        c.flesh({{at(-2, -4, 1.6f), at(2, -10, 1.2f), at(7, -18, 0.04f)}}, 0, thorn);
        c.flesh({{at(3, -3.6f, 1.7f), at(9, -8.6f, 1.25f), at(15, -15, 0.04f)}}, 0, thorn);
        c.flesh({{at(5, -1, 1.5f), at(12, -4.2f, 1.1f), at(19, -8, 0.04f)}}, 0, thorn);
        for (const float u : {-6.0f, -10.5f})
            c.flesh({{at(u, -3.4f - 0.14f * (u + 6), 0.8f), at(u + 2.6f, -6.2f - 0.1f * (u + 6), 0.04f)}}, 0, thorn);
        fan(c, p, 3, 2, {{-0.55f, 15}, {-0.05f, 16}, {0.45f, 14}, {0.95f, 11}}, 0.85f, skin, thorn); // behind the jaw
        eye(c, p, -7, -0.6f, 0xf0a030, plain);
        c.ink({at(-18.4f, 2.4f, 0.05f), at(-17, 3, 0.35f), at(-15.8f, 2.4f, 0.05f)}, plain);
        c.ink({at(-4, 3.6f, 0.05f), at(0, 4.6f, 0.3f), at(3, 2, 0.05f)}, plain, 0.7f);
    };
    if (variant == 0) { // its head, a loop and the tail out of the water
        Creature c(158, 88, scale, parchment, 81);
        const Limb tail{{141, 52, 3.8f}, {141, 38, 3}, {146, 25, 1.9f}, {152, 12, 0.3f}};
        thorns(c, tail, 0.3f, 0.95f, 3, 9, thorn, false);
        c.flesh({{{141, 34, 1.6f}, {136, 26, 1}, {134, 16, 0.04f}}}, 0, thorn);
        c.flesh({tail}, 0, hide);
        surface(c, parchment, 141, 44, 3.8f);
        const Limb loop{{86, 84, 8}, {86, 56, 8}, {94, 32, 7.8f}, {109, 24, 7.2f}, {121, 36, 6.3f}, {124, 62, 5.8f}};
        thorns(c, loop, 0.2f, 0.84f, 9, 8, thorn, false);
        c.flesh({loop}, 0, hide);
        thorns(c, loop, 0.3f, 0.8f, 5, 0.01f, thorn, true);
        surface(c, parchment, 86, 68, 8);
        surface(c, parchment, 123, 52, 6);
        const Limb neck{{27, 41, 6.6f}, {38, 33, 7.8f}, {50, 37, 8.5f}, {58, 52, 8.8f}, {61, 86, 8.8f}};
        thorns(c, neck, 0.14f, 0.7f, 6, 8.5f, thorn, false);
        c.flesh({neck}, 0, hide);
        surface(c, parchment, 59.5f, 66, 8.9f);
        head(c, {27, 42, 1.05f, 0.62f});
        return c.finish();
    }
    Creature c(104, 110, scale, parchment, 83); // reared up
    const Limb loop{{74, 106, 6.6f}, {74, 82, 6.6f}, {82, 68, 6.2f}, {91, 78, 5.5f}, {92, 100, 5}};
    thorns(c, loop, 0.25f, 0.8f, 5, 7, thorn, false);
    c.flesh({loop}, 0, hide);
    surface(c, parchment, 74, 90, 6.6f);
    surface(c, parchment, 92, 86, 5.2f);
    const Limb neck{{34, 29, 6.4f}, {45, 27, 7.6f}, {54, 36, 8.6f}, {52, 52, 9.4f}, {44, 68, 9.8f}, {45, 110, 10}};
    thorns(c, neck, 0.12f, 0.72f, 9, 8.5f, thorn, false);
    c.flesh({neck}, 0, hide);
    surface(c, parchment, 44, 92, 10);
    head(c, {34, 30, 1.1f, 0.3f});
    return c.finish();
}

Model::Picture finnedSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const std::uint32_t violet = blendColor(color, 0x7f7cc0, 0.8f), pale = blendColor(color, 0xd6ecdc, 0.7f),
                        navy = 0x1c3f57;
    const auto body = [&](bool back, float dim = 1) {
        return Hide{back ? violet : color, true, pale, dim, 1.5f, 0.5f, back ? color : violet, 0.25f, 0.75f, navy};
    };
    const Hide skin{pale, true, 0, 1, 1, 0, 0, 0, 1, navy},
        bone{blendColor(pale, color, 0.3f), true, 0, 1.03f, 1, 0, 0, 0, 1, navy},
        plain{blendColor(color, pale, 0.3f), true, 0, 1, 1.4f, 0.2f, 0, 0, 1, navy};
    const auto head = [&](Creature& c, const Pose& p) { // long and narrow, like a sea horse's
        const auto at = [&](float u, float v, float r) { return p.at(u, v, r); };
        fan(c, p, 3, 2, {{-0.5f, 15}, {-0.05f, 14}, {0.4f, 12}, {0.9f, 9}}, 0.7f, skin, bone);
        c.flesh({{at(1, -3, 1.5f), at(7, -10, 1.2f), at(12, -20, 0.04f)}}, 0, bone);
        c.flesh({{at(2, 3, 3), at(-6, 5.6f, 1.8f), at(-13, 6.6f, 1.2f), at(-16, 6.2f, 0.7f)}}, 0, plain, {at(3, 2, 3)});
        c.flesh({{at(4, 0.5f, 4.8f), at(-2, -0.6f, 4.7f), at(-9, 1, 3), at(-15, 2.8f, 2.1f), at(-19, 4.2f, 1.6f)},
                 {at(-2, -3.6f, 1.2f), at(-7, -2.4f, 1)}},
                1.4f, plain, {at(6, 2, 4.4f)});
        c.flesh({{at(-3.5f, -3.4f, 1.6f), at(0, -10, 1.3f), at(1, -18, 0.9f), at(5, -25, 0.04f)}}, 0, bone);
        for (const float u : {-9.0f, -12.5f})
            c.flesh({{at(u, -1.6f - 0.3f * (u + 9), 0.8f), at(u + 2.5f, -4.6f - 0.3f * (u + 9), 0.04f)}}, 0, bone);
        eye(c, p, -5.5f, -0.4f, 0xf2e6a0, plain);
        c.ink({at(-18.6f, 5, 0.05f), at(-11, 4.6f, 0.3f), at(-4, 3.9f, 0.25f), at(-1, 2, 0.05f)}, plain, 0.9f);
        c.ink({at(-18, 3, 0.1f), at(-17, 3.4f, 0.32f)}, plain);
    };
    const auto spots = [&](Creature& c, const Limb& b) {
        const Limb l = smooth(b);
        for (int i = 0; i < 7; ++i) {
            const Side s = backOf(l, 0.2f + 0.09f * static_cast<float>(i));
            const float w = s.r * (0.1f + 0.3f * static_cast<float>(i * 5 % 3) / 2),
                        r = 0.35f + 0.25f * static_cast<float>(i % 3);
            c.flesh({{{s.x + s.ox * w, s.y + s.oy * w, r}, {s.x + s.ox * w + 0.4f, s.y + s.oy * w, r}}}, 0,
                    {pale, true, 0, 1.1f, 0.6f, 0, 0, 0, 1, navy});
        }
    };
    const auto part = [&](Creature& c, const Limb& l, float a, float b, int spines, float tall, bool back) {
        sail(c, l, a, b, spines, tall, skin, bone);
        c.flesh({l}, 0, body(back));
        spots(c, l);
    };
    if (variant == 0) { // swimming
        Creature c(156, 92, scale, parchment, 91);
        const Limb tail{{139, 84, 3.2f}, {139, 66, 2.7f}, {145, 55, 1.9f}, {146, 45, 1}};
        tailFin(c, tail, 15, 0.42f, skin, bone);
        c.flesh({tail}, 0, body(true));
        surface(c, parchment, 139, 74, 3.2f);
        const Limb third{{107, 88, 5.2f}, {108, 68, 5.2f}, {117, 57, 5}, {126, 67, 4.6f}, {127, 88, 4.2f}};
        part(c, third, 0.24f, 0.8f, 5, 7, true);
        surface(c, parchment, 107.5f, 76, 5.3f), surface(c, parchment, 127, 75, 4.5f);
        const Limb second{{61, 92, 7.4f}, {62, 66, 7.4f}, {75, 48, 7.2f}, {90, 56, 6.6f}, {95, 90, 6}};
        part(c, second, 0.22f, 0.82f, 6, 9, false);
        surface(c, parchment, 61.5f, 78, 7.5f), surface(c, parchment, 94, 77, 6.3f);
        const Limb neck{{27, 29, 5.6f}, {37, 26, 6.6f}, {45, 35, 7.4f}, {43, 50, 8}, {36, 64, 8.2f}, {37, 92, 8.2f}};
        part(c, neck, 0.16f, 0.78f, 7, 9, false);
        surface(c, parchment, 36, 79, 8.3f);
        head(c, {27, 30, 1.05f, 0.55f});
        return c.finish();
    }
    Creature c(146, 112, scale, parchment, 93); // coiled, its wings of skin spread
    const Limb tail{{126, 108, 3.6f}, {126, 90, 3.2f}, {131, 80, 2.3f}, {132, 70, 1}};
    tailFin(c, tail, 13, 0.4f, skin, bone);
    c.flesh({tail}, 0, body(true));
    surface(c, parchment, 126, 98, 3.6f);
    const Limb arch{{52, 78, 7.2f},  {55, 52, 7.6f},  {66, 31, 7.6f}, {86, 22, 7.2f},
                    {104, 32, 6.5f}, {110, 54, 5.8f}, {109, 84, 5.2f}};
    part(c, arch, 0.2f, 0.86f, 10, 10, true);
    surface(c, parchment, 109.5f, 68, 5.6f);
    const Limb small{{73, 112, 5.6f}, {73, 90, 5.6f}, {82, 77, 5.3f}, {93, 86, 4.9f}, {95, 110, 4.5f}};
    part(c, small, 0.22f, 0.8f, 5, 8, false);
    surface(c, parchment, 73, 99, 5.7f), surface(c, parchment, 95, 96, 4.8f);
    const Pose wing{55, 56, 1, 0};
    fan(c, wing, 0, 2, {{-1.1f, 24}, {-0.75f, 26}, {-0.4f, 24}, {0.0f, 18}}, 0.9f, skin, bone);
    const Limb neck{{25, 44, 5.8f}, {34, 44, 7}, {41, 54, 7.8f}, {50, 66, 8}, {54, 92, 8}};
    sail(c, neck, 0.16f, 0.5f, 3, 8, skin, bone);
    c.flesh({neck}, 0, body(false));
    spots(c, neck);
    surface(c, parchment, 52, 76, 8.4f);
    head(c, {25, 45, 1.15f, 0.85f});
    return c.finish();
}

Model::Picture greatSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const std::uint32_t pale = blendColor(color, 0xe8c4a4, 0.65f);
    const Hide hide{color, true, pale, 1, 1.4f, 1}, plain{color, true, 0, 1, 1.3f, 0.6f}, skin{pale, true, 0, 1, 1, 0},
        bone{blendColor(color, 0xe2c0a0, 0.55f), true, 0, 1, 1, 0}, antler{0xd8bd9c, false, 0, 1, 1.1f, 0.3f};
    if (variant == 1) { // its tail, to stand further off
        Creature c(124, 118, scale, parchment, 97);
        const Limb tail{{32, 92, 7}, {31, 70, 6.8f}, {33, 50, 5.6f}, {42, 33, 4}, {58, 25, 2.5f}, {76, 12, 0.3f}};
        // The fin hangs from the end of it.
        const Limb a{{41, 34, 0.8f}, {36, 27, 0.6f}, {30, 20, 0.04f}},
            b{{45, 31, 0.8f}, {47, 22, 0.6f}, {46, 12, 0.04f}}, d{{52, 27, 0.7f}, {58, 20, 0.5f}, {60, 10, 0.04f}};
        const Limb e{{46, 31, 0.8f}, {53, 40, 0.6f}, {56, 51, 0.04f}},
            f{{53, 27, 0.8f}, {64, 33, 0.6f}, {71, 43, 0.04f}}, g{{62, 23, 0.6f}, {74, 24, 0.5f}, {82, 30, 0.04f}},
            tip{{68, 18, 0.5f}, {78, 15, 0.4f}, {86, 10, 0.04f}};
        for (const auto& [p, q] :
             {std::pair{a, b}, std::pair{b, d}, std::pair{e, f}, std::pair{f, g}, std::pair{g, tip}})
            c.web(p, q, 0.35f, skin);
        for (const Limb& l : {a, b, d, e, f, g, tip}) c.flesh({l}, 0, bone);
        thorns(c, tail, 0.2f, 0.5f, 3, 8, bone, false);
        c.flesh({tail}, 0, hide);
        surface(c, parchment, 31.5f, 76, 7);
        Model::Picture p = c.finish();
        shadowBelow(p, 80 * scale, 0.55f, parchment);
        return p;
    }
    Creature c(190, 128, scale, parchment, 95);
    const Limb body{{38, 58, 8.4f},   {49, 53, 9.4f},   {60, 62, 10.4f},  {71, 77, 11.4f}, {88, 77, 12},
                    {100, 60, 12.2f}, {114, 42, 12.2f}, {133, 38, 11.4f}, {146, 51, 10},   {150, 78, 9}};
    sail(c, body, 0.05f, 0.24f, 3, 8, skin, bone);
    for (const float t : {0.3f, 0.44f, 0.53f, 0.62f, 0.7f, 0.78f, 0.86f}) { // single fins, each a triangle of skin
        const Limb l = smooth(body);
        const Side s = backOf(l, t), e = backOf(l, t + 0.045f);
        const float up = 11;
        const Dab top{s.x + s.ox * (s.r + up) + s.tx * up * 0.35f, s.y + s.oy * (s.r + up) + s.ty * up * 0.35f, 0.04f};
        c.web({{s.x + s.ox * s.r * 0.8f, s.y + s.oy * s.r * 0.8f, 0.5f},
               {(s.x + s.ox * s.r + top.x) / 2, (s.y + s.oy * s.r + top.y) / 2, 0.4f},
               top},
              {{e.x + e.ox * e.r * 0.8f, e.y + e.oy * e.r * 0.8f, 0.5f},
               {(e.x + e.ox * e.r + top.x) / 2 - 0.5f, (e.y + e.oy * e.r + top.y) / 2, 0.4f},
               top},
              0, skin);
        c.flesh({{{s.x + s.ox * s.r * 0.8f, s.y + s.oy * s.r * 0.8f, 1},
                  {(s.x + s.ox * s.r + top.x) / 2, (s.y + s.oy * s.r + top.y) / 2, 0.7f},
                  top}},
                0, bone);
    }
    c.flesh({body}, 0, hide);
    surface(c, parchment, 79, 85, 13.5f);
    surface(c, parchment, 149, 64, 9.6f);
    // The head: heavy and scaly, its mouth shut, with antlers.
    const Pose p{37, 59, 1.15f, 0.72f};
    const auto at = [&](float u, float v, float r) { return p.at(u, v, r); };
    const auto horn = [&](float x, float y, float k, const Hide& h) {
        const auto s = [&](float u, float v, float r) { return Dab{x + u * k, y + v * k, r * k}; };
        c.flesh(
            {{s(0, 0, 2.5f), s(-2, -9, 2.2f), s(0.5f, -18, 1.9f), s(8, -24, 1.5f), s(13, -32, 1), s(14, -40, 0.04f)},
             {s(0.5f, -17, 1.5f), s(-4, -23, 1.1f), s(-5, -31, 0.04f)},
             {s(8.5f, -24, 1.2f), s(16, -25, 0.9f), s(21, -29, 0.04f)}},
            0.8f, h);
    };
    horn(30.5f, 56, 0.95f, {0xd8bd9c, false, 0, 0.88f, 1.1f, 0.3f});
    fan(c, p, 5, 3, {{-0.75f, 15}, {-0.3f, 15}, {0.15f, 13}, {0.6f, 10}}, 0.9f, skin, bone);
    c.flesh({{at(2, 5, 4), at(-7, 8, 2.8f), at(-14, 8.6f, 2), at(-18.5f, 7.6f, 1.2f)}}, 0, plain, {at(4, 3, 4.4f)});
    c.flesh({{at(5, 0.6f, 6.4f), at(-2, -0.6f, 6.2f), at(-10, 0.8f, 4.4f), at(-17, 2.4f, 3.3f), at(-21.5f, 3.6f, 2.6f)},
             {at(2, -5, 1.8f), at(-5, -4.8f, 2), at(-10.5f, -3, 1.1f)},
             {at(-20, 1.2f, 1.3f), at(-22, 1.8f, 1.1f)}},
            1.6f, plain, {at(8, 2, 5.8f)});
    horn(39, 52.5f, 1.02f, antler);
    for (const float u : {-9.0f, -13.0f, -17.0f})
        c.flesh({{at(u, -2.6f - 0.28f * (u + 9), 1.1f), at(u + 2.8f, -5.6f - 0.25f * (u + 9), 0.04f)}}, 0, bone);
    for (const float u : {-4.0f, -9.0f})
        c.flesh({{at(u, 9.2f, 1.2f), at(u + 3.5f, 14, 0.04f)}}, 0, bone); // a beard of spikes
    eye(c, p, -7.5f, -0.6f, 0xf0c050, plain);
    c.ink({at(-22.5f, 6, 0.05f), at(-14, 6, 0.4f), at(-6, 5.6f, 0.35f), at(-1, 3, 0.05f)}, plain, 0.95f);
    c.ink({at(-22, 2.6f, 0.1f), at(-20.6f, 3.2f, 0.45f), at(-19.6f, 2.6f, 0.1f)}, plain);
    for (const float u : {-12.0f, -15.5f})
        c.ink({at(u, -0.6f, 0.05f), at(u + 1.2f, 1.6f, 0.25f), at(u + 1, 4, 0.05f)}, plain, 0.6f);
    Model::Picture out = c.finish();
    shadowBelow(out, 90 * scale, 0.35f, parchment);
    return out;
}

} // namespace dnd::stamps
