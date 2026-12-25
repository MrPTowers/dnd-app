// The stamps' drawings (#261). Units: 100 is about a stamp's width; y goes down. Light comes from the left.

#include "core/stamp_pen.h"

#include <cmath>

namespace dnd::stamps {

namespace {

constexpr std::uint32_t kStone = 0xb9ae9c, kPlaster = 0xe4d3ae, kWood = 0x8a5f3a, kGreen = 0x55752f;

// A house: its front gable to the left, the long side of its roof to the right.
void house(Pen& p, float x, float y, float w, float h, std::uint32_t roof, bool main, std::uint32_t wall = kPlaster) {
    const float front = w * 0.42f, rise = h * 0.62f, wallH = h * 0.42f, lean = w * 0.05f;
    const P apex{x + front / 2, y - wallH - rise};
    const Path side = {{x + front, y}, {x + w, y - h * 0.06f}, {x + w, y - wallH - h * 0.04f}, {x + front, y - wallH}};
    p.shape(side, wall, 0.7f);
    p.shade(side, 0.38f);
    const Path gable = {{x, y - h * 0.03f}, {x + front, y}, {x + front, y - wallH}, apex, {x, y - wallH}};
    p.shape(gable, wall, 0.7f);
    p.grain(0.12f, 5);
    p.hole({{x + front * 0.34f, y - h * 0.02f},
            {x + front * 0.34f, y - wallH * 0.75f},
            {x + front * 0.66f, y - wallH * 0.73f},
            {x + front * 0.66f, y - h * 0.01f}});
    const Path top = {apex,
                      {x + w - front * 0.45f, y - wallH - rise * 1.02f},
                      {x + w + lean, y - wallH + h * 0.03f},
                      {x + front + lean, y - wallH + h * 0.09f}};
    p.shape(top, roof, 0.7f, main);
    p.grain(0.22f, 3);
    p.shade({top[2], top[3], {x + front + lean - 1, y - wallH - h * 0.08f}, {x + w, y - wallH - h * 0.12f}}, 0.22f);
    p.light({apex, top[1], {top[1].x + 1, top[1].y + rise * 0.22f}, {apex.x + 1, apex.y + rise * 0.22f}}, 0.28f);
    if (!p.ink())
        for (int i = 1; i < 4; ++i) { // rows of tiles
            const float t = static_cast<float>(i) / 4;
            p.line({{apex.x + (top[3].x - apex.x) * t, apex.y + (top[3].y - apex.y) * t},
                    {top[1].x + (top[2].x - top[1].x) * t, top[1].y + (top[2].y - top[1].y) * t}},
                   0.35f, 0x40201a, 0.3f, true);
        }
    // The front edge of the roof, over the gable.
    p.line({{x - lean, y - wallH + h * 0.05f}, apex, {x + front + lean, y - wallH + h * 0.09f}}, 1.3f, Pen::kPen);
}

void bush(Pen& p, float x, float y, float r) {
    Path b;
    for (int i = 0; i < 9; ++i) {
        const float a = static_cast<float>(i) * 0.698f;
        const float q = r * (0.85f + 0.3f * p.chance(i + static_cast<int>(x * 7)));
        b.push_back({x + q * std::cos(a), y - r * 0.75f + q * 0.85f * std::sin(a)});
    }
    p.shape(curve(b, true), kGreen, 0.6f);
    p.shade(moved(oval(0, 0, r, r), x + r * 0.55f, y - r * 0.35f), 0.35f);
    p.light(oval(x - r * 0.35f, y - r * 1.1f, r * 0.45f, r * 0.35f), 0.35f);
}

} // namespace

// A walled market town: a church among roofs in the main color.
void town(Pen& p, std::uint32_t roof) {
    const std::uint32_t brown = 0x9a6a43, slate = 0x6d7480;
    p.shadow(52, 62, 50, 13, 0.30f);
    bush(p, 12, 50, 5);
    bush(p, 89, 49, 5.5f);
    house(p, 14, 48, 17, 15, brown, false);
    house(p, 68, 47, 18, 15, roof, true);
    house(p, 31, 44, 15, 13, roof, true);
    // The church: nave, tower and spire.
    house(p, 50, 52, 22, 19, slate, false, kStone);
    const Path tower = box(43, 19, 10, 34);
    p.shape(tower, kStone, 0.8f);
    p.grain(0.2f, 4);
    p.shade(box(48.6f, 19, 5, 34), 0.38f);
    p.shape({{41.6f, 19.5f}, {48, 2}, {54.4f, 19.5f}}, slate, 0.8f);
    p.shade({{48, 2}, {54.4f, 19.5f}, {48.8f, 19.5f}}, 0.38f);
    p.light({{48, 2}, {43, 18}, {45.5f, 18}}, 0.25f);
    p.line({{48, 2.4f}, {48, -0.6f}}, 0.7f);
    p.hole(oval(46.2f, 26, 1.3f, 2.1f));
    // In front.
    house(p, 7, 61, 20, 18, roof, true);
    house(p, 72, 60, 20, 18, brown, false);
    house(p, 29, 64, 21, 19, roof, true);
    house(p, 53, 65, 20, 18, roof, true);
    bush(p, 27, 64, 3.6f);
    bush(p, 93, 61, 3.4f);
    bush(p, 51, 67, 3);
}

// A two-masted ship under full sail; the sails' stripes and the pennants in the main color.
void sailingShip(Pen& p, std::uint32_t color) {
    const std::uint32_t canvas = 0xf1e6c8;
    // Spars and stays first, behind the sails.
    p.line({{33, 66}, {33, 8}}, 2.0f, 0x5b3f28);
    p.line({{58, 68}, {58, 2}}, 2.3f, 0x5b3f28);
    p.line({{80, 62}, {100, 51}}, 1.9f, 0x5b3f28);
    p.line({{58, 5}, {97, 52}}, 0.5f, 0x3c3026);
    p.line({{33, 10}, {8, 58}}, 0.5f, 0x3c3026);
    p.line({{58, 5}, {33, 11}}, 0.5f, 0x3c3026);
    // A square sail filled by the wind, seen a little from the side.
    const auto sail = [&](float x, float y, float w, float h, bool striped) {
        const float b = w * 0.17f;
        const Path s = curve({{x - w / 2, y}, {x, y - 1}, {x + w / 2, y}}) +
                       curve({{x + w / 2, y}, {x + w / 2 + b, y + h * 0.55f}, {x + w / 2 + b * 0.55f, y + h}}) +
                       curve({{x + w / 2 + b * 0.55f, y + h}, {x + b, y + h * 0.9f}, {x - w / 2 + b * 0.3f, y + h}}) +
                       curve({{x - w / 2 + b * 0.3f, y + h}, {x - w / 2 + b * 0.9f, y + h * 0.5f}, {x - w / 2, y}});
        p.shape(s, canvas, 1.0f);
        if (striped)
            for (int i = 0; i < 3; ++i) {
                const float u = x - w / 2 + w * (0.08f + 0.34f * static_cast<float>(i)), v = u + w * 0.17f;
                const Path stripe = curve({{u, y - 2}, {u + b, y + h * 0.5f}, {u + b * 0.4f, y + h + 2}}) +
                                    curve({{v + b * 0.4f, y + h + 2}, {v + b, y + h * 0.5f}, {v, y - 2}});
                p.tone(stripe, color, 0.92f, true);
                if (p.ink()) p.shade(stripe, 0.5f);
            }
        p.grain(0.1f, 6);
        p.shade(curve({{x + w * 0.22f, y - 2}, {x + w * 0.4f, y + h * 0.5f}, {x + w * 0.2f, y + h + 2}}) +
                    Path{{x + w, y + h + 2}, {x + w, y - 2}},
                p.ink() && striped ? 0.05f : 0.24f);
        p.light(curve({{x - w * 0.4f, y}, {x - w * 0.24f, y + h * 0.5f}, {x - w * 0.36f, y + h}}) +
                    curve({{x - w * 0.2f, y + h}, {x - w * 0.08f, y + h * 0.5f}, {x - w * 0.2f, y}}),
                0.3f);
        p.line({{x - w / 2 - 2, y}, {x + w / 2 + 2, y}}, 1.5f, 0x5b3f28);
    };
    p.shape(curve({{62, 14}, {76, 32}, {95, 51.5f}}) + curve({{95, 51.5f}, {80, 52}, {66, 55}}), canvas, 0.9f);
    p.shade({{62, 40}, {95, 51}, {66, 56}}, 0.25f);
    sail(33, 13, 17, 13, false);
    sail(32.5f, 29, 23, 23, true);
    sail(58, 8, 19, 14, false);
    sail(57.5f, 25, 28, 27, true);
    // Pennants, away from the wind.
    for (const P m : {P{33, 7.5f}, P{58, 2.5f}}) {
        p.shape(curve({m, {m.x + 6, m.y - 1.6f}, {m.x + 12, m.y + 0.6f}}) +
                    curve({{m.x + 12, m.y + 0.6f}, {m.x + 6, m.y + 2.2f}, {m.x, m.y + 3.2f}}),
                color, 0.7f, true);
    }
    // The hull, high at the stern.
    const Path hull = curve({{7, 50}, {10, 58}, {30, 63}, {60, 63}, {86, 57}}) + curve({{86, 57}, {81, 68}, {72, 77}}) +
                      curve({{72, 77}, {45, 79}, {18, 77}}) + curve({{18, 77}, {10, 66}, {7, 50}});
    p.shape(hull, kWood, 1.2f);
    p.grain(0.22f, 7);
    p.shade(curve({{5, 70}, {40, 73}, {84, 68}}) + Path{{84, 84}, {5, 84}}, 0.36f);
    p.light(curve({{8, 54}, {30, 65}, {60, 65}, {86, 59}}) + curve({{85, 61}, {60, 67.4f}, {30, 67.4f}, {8, 57}}),
            0.35f);
    p.line(curve({{9, 60}, {30, 68.5f}, {60, 68.5f}, {83, 63}}), 0.6f, 0x4a3020, 0.4f, true);
    p.line(curve({{12, 67}, {32, 73}, {58, 73}, {78, 69}}), 0.5f, 0x4a3020, 0.4f, true);
    for (int i = 0; i < 5; ++i) {
        const float x = 27 + 9 * static_cast<float>(i);
        p.hole(box(x, 65.4f + (i == 4 ? -0.5f : 0), 3, 2.6f));
    }
    // Stern cabin.
    p.shape({{6, 50}, {24, 54}, {24, 62}, {9.5f, 58.5f}}, 0x9c6e45, 0.9f);
    p.shape({{10, 53}, {13.5f, 53.8f}, {14, 57.6f}, {11, 57}}, 0xe8bf5e, 0.4f);
    p.shape({{16, 54.4f}, {19.5f, 55.2f}, {19.8f, 58.8f}, {16.6f, 58.2f}}, 0xe8bf5e, 0.4f);
    // Bow wave and wake over the hull's foot.
    for (int i = 0; i < 2; ++i) {
        const auto d = static_cast<float>(i);
        const std::uint32_t foam = i ? 0xbfe0e2 : 0xf2fbf8;
        p.line(curve({{4 - 2 * d, 79 + 3 * d},
                      {20, 76.5f + 3 * d},
                      {38, 79 + 3 * d},
                      {56, 76.5f + 3 * d},
                      {74, 78 + 3 * d},
                      {88 + 2 * d, 74 + 3 * d}}),
               1.5f - 0.5f * d, foam, 0.8f);
    }
    p.line(curve({{72, 77}, {80, 75}, {86, 69}}), 1.3f, 0xf2fbf8, 0.7f);
}

// One mountain with a ridge winding down from its peak, between two lower shoulders.
void mountain(Pen& p, std::uint32_t snow) {
    const std::uint32_t rock = 0xa3988a;
    p.shadow(50, 73, 50, 9, 0.28f);
    const auto peak = [&](const Path& left, const Path& ridge, const Path& right, bool capped) {
        const Path whole = left + right;
        p.shape(whole, rock, 0);
        p.grain(0.3f, 9);
        const Path dark = ridge + reversed(right);
        p.shade(dark, p.ink() ? 0.5f : 0.46f);
        const P top = ridge.front(), foot = ridge.back();
        // Gullies running down both faces.
        for (int i = 0; i < 7; ++i) {
            const float t = 0.12f + 0.12f * static_cast<float>(i), r = p.chance(i + static_cast<int>(top.x));
            const std::size_t at = static_cast<std::size_t>(t * static_cast<float>(ridge.size() - 1));
            const P a = ridge[at];
            const float len = (foot.y - a.y) * (0.45f + 0.35f * r);
            if (!p.ink())
                p.line(curve({a,
                              {a.x - len * 0.22f, a.y + len * 0.42f},
                              {a.x - len * 0.24f, a.y + len * 0.7f},
                              {a.x - len * 0.5f, a.y + len}}),
                       0.8f, 0x5d5348, 0.9f, true);
            else if (i % 2 == 0)
                p.line(curve({a, {a.x - len * 0.2f, a.y + len * 0.4f}, {a.x - len * 0.22f, a.y + len * 0.6f}}), 0.6f,
                       Pen::kPen, 0.9f, true);
            p.line(curve({a,
                          {a.x + len * 0.26f, a.y + len * 0.36f},
                          {a.x + len * 0.36f, a.y + len * 0.72f},
                          {a.x + len * 0.6f, a.y + len}}),
                   0.9f, 0x3b332d, 0.9f, true);
        }
        if (capped) { // snow, reaching down the gullies
            const float d = (foot.y - top.y) * 0.36f;
            const Path cap = {{top.x - d, top.y - 3},
                              {top.x - d * 0.95f, top.y + d * 1.05f},
                              {top.x - d * 0.62f, top.y + d * 0.78f},
                              {top.x - d * 0.42f, top.y + d * 1.12f},
                              {top.x - d * 0.2f, top.y + d * 0.74f},
                              {top.x + d * 0.06f, top.y + d * 1.2f},
                              {top.x + d * 0.24f, top.y + d * 0.72f},
                              {top.x + d * 0.5f, top.y + d * 1.02f},
                              {top.x + d * 0.62f, top.y + d * 0.74f},
                              {top.x + d, top.y + d * 1.1f},
                              {top.x + d, top.y - 3}};
            p.tone(cap, snow, 0.96f);
            if (!p.ink()) {
                p.inside(dark);
                p.tone(cap, 0x9fb2c8, 0.75f);
                p.inside(whole);
            }
            p.line(Path(cap.begin() + 1, cap.end() - 1), 0.6f, 0x6b7280, 0.2f, true);
        }
        p.line(left + right, 1.2f, Pen::kPen, 0.35f);
        p.line(ridge, 1.0f, Pen::kPen, 0.8f);
    };
    // The left shoulder, the right one, and the peak before them.
    peak({{2, 74}, {8, 63}, {12, 59}, {17, 47}, {21, 43}, {25, 33}},
         curve({{25, 33}, {28, 42}, {25, 50}, {31, 60}, {30, 74}}), {{25, 33}, {30, 40}, {33, 47}, {40, 56}, {48, 74}},
         false);
    peak({{52, 74}, {61, 58}, {66, 52}, {70, 43}, {75, 37}}, curve({{75, 37}, {78, 45}, {75, 53}, {81, 62}, {80, 74}}),
         {{75, 37}, {79, 42}, {83, 52}, {90, 60}, {98, 74}}, false);
    peak({{16, 77}, {24, 63}, {29, 57}, {33, 45}, {38, 38}, {42, 24}, {46, 17}, {50, 4}},
         curve({{50, 4}, {53, 15}, {49, 25}, {55, 38}, {51, 50}, {58, 62}, {56, 77}}),
         {{50, 4}, {54, 11}, {57, 21}, {63, 28}, {66, 39}, {73, 48}, {77, 60}, {86, 77}}, true);
    p.melt(63, 75);
}

// A dragon in flight, seen from the side: wings raised, neck in an S, tail winding behind.
void dragon(Pen& p, std::uint32_t color) {
    const auto rgb = [&](float f) { // the main color, lighter or darker
        std::uint32_t out = 0;
        for (int s = 16; s >= 0; s -= 8)
            out |= static_cast<std::uint32_t>(std::clamp(static_cast<float>(color >> s & 255) * f, 0.0f, 255.0f)) << s;
        return out;
    };
    const std::uint32_t belly = 0xd9bd84, bone = 0xefe3c4;
    // A wing: arm to the wrist, then fingers with skin between them, scalloped at the edge.
    const auto wing = [&](P root, P elbow, P wrist, const Path& tips, P end, float f) {
        Path skin = {root, elbow, wrist};
        P last = wrist;
        for (const P& t : tips) {
            if (&t != &tips.front()) {
                const P mid{(last.x + t.x) / 2, (last.y + t.y) / 2};
                const P in{mid.x + (wrist.x - mid.x) * 0.24f, mid.y + (wrist.y - mid.y) * 0.24f};
                const Path arc = curve({last, in, t});
                skin.insert(skin.end(), arc.begin(), arc.end());
            }
            skin.push_back(t);
            last = t;
        }
        const Path arc = curve({last, {(last.x + end.x) / 2, (last.y + end.y) / 2 - 3}, end});
        skin.insert(skin.end(), arc.begin(), arc.end());
        p.shape(skin, rgb(f), 1.0f, true);
        p.grain(0.2f, 8);
        P before = wrist;
        for (const P& t : tips) { // each panel darker behind its finger
            p.shade({wrist, t, {t.x + (before.x - t.x) * 0.45f, t.y + (before.y - t.y) * 0.45f}},
                    &t == &tips.front() ? 0.0f : 0.26f);
            before = t;
        }
        for (const P& t : tips)
            p.line(curve({wrist, {(wrist.x + t.x) / 2 + (t.y - wrist.y) * 0.05f, (wrist.y + t.y) / 2 - 1}, t}), 1.2f,
                   Pen::kPen, 0.5f);
        const Path arm = curve({root, elbow, wrist});
        p.shape(ribbon(arm, 5.2f, 2.0f), rgb(f * 1.12f), 0.9f, true);
        p.shade(moved(ribbon(arm, 4.0f, 1.0f), 1.6f, 0.6f), 0.25f);
        p.line(curve({wrist, {wrist.x + 1.5f, wrist.y - 3}, {wrist.x + 4, wrist.y - 4}}), 1.2f, Pen::kPen, 0.6f);
    };
    // The far wing.
    wing({57, 50}, {58, 33}, {54, 12}, {{84, 2}, {82, 12}, {76, 21}, {68, 30}}, {62, 50}, 0.62f);
    // Tail, body and neck in one shape, along a spine with its width.
    const Path spine = curve(
        {{3, 63}, {8, 71}, {18, 73}, {27, 65}, {37, 57}, {48, 53}, {59, 52}, {69, 48}, {74, 39}, {79, 33}, {86, 33}});
    const auto widthAt = [](float t) {
        if (t < 0.55f) return 0.4f + 7.4f * std::pow(t / 0.55f, 1.35f);
        if (t < 0.7f) return 7.8f - 3.4f * (t - 0.55f) / 0.15f;
        return 4.4f - 1.3f * (t - 0.7f) / 0.3f;
    };
    Path upper, lower, in;
    for (std::size_t i = 0; i < spine.size(); ++i) {
        const P a = spine[i ? i - 1 : 0], b = spine[std::min(i + 1, spine.size() - 1)];
        const float l = std::max(0.01f, std::hypot(b.x - a.x, b.y - a.y));
        const float nx = (b.y - a.y) / l, ny = -(b.x - a.x) / l;
        const float w = widthAt(static_cast<float>(i) / static_cast<float>(spine.size() - 1));
        upper.push_back({spine[i].x + nx * w, spine[i].y + ny * w});
        lower.push_back({spine[i].x - nx * w, spine[i].y - ny * w});
        in.push_back({spine[i].x - nx * w * 0.25f, spine[i].y - ny * w * 0.25f});
    }
    // Hind leg on the far side, tail's blade.
    p.shape(curve({{41, 58}, {39, 66}, {33, 70}, {31, 74}, {36, 73}, {44, 67}, {47, 60}}, true), rgb(0.62f), 0.9f,
            true);
    p.shape(curve({{4, 65}, {0.8f, 60}, {2, 53}}) + curve({{2, 53}, {6, 57}, {6, 64}}), rgb(0.8f), 0.9f, true);
    // Spines along the back.
    for (std::size_t i = 8; i + 6 < spine.size(); i += 4) {
        const P a = upper[i], b = upper[i + 3];
        const float t = static_cast<float>(i) / static_cast<float>(spine.size());
        const float tall = 1.6f + 2.2f * t, l = std::max(0.01f, std::hypot(b.x - a.x, b.y - a.y));
        p.shape(
            {a,
             {a.x + (b.y - a.y) / l * tall - (b.x - a.x) * 0.35f, a.y - (b.x - a.x) / l * tall - (b.y - a.y) * 0.35f},
             b},
            rgb(0.7f), 0.6f, true);
    }
    const Path body = upper + reversed(lower);
    p.shape(body, color, 1.1f, true);
    p.grain(0.2f, 6);
    p.tone(in + reversed(lower), belly, 0.95f);
    p.shade(in + reversed(lower), 0.2f);
    p.light(upper + reversed(in), 0.12f);
    for (std::size_t i = 30; i + 3 < spine.size(); i += 3) p.line({in[i], lower[i]}, 0.5f, 0x7a5a34, 0.3f, true);
    // Near legs.
    const auto leg = [&](float x, float y, float s) {
        p.shape(
            moved(curve({{0, 0}, {-3.4f, 5}, {-2, 10}, {-7, 14}, {-6, 16}, {-1, 15}, {3.5f, 10}, {6, 4}, {5, 0}}, true),
                  x, y, s),
            color, 0.9f, true);
        p.shade(moved(oval(3.2f, 7, 2.6f, 6), x, y, s), 0.3f);
        for (int i = 0; i < 3; ++i) {
            const auto d = static_cast<float>(i);
            p.line(
                moved(curve({{-7 + 2 * d, 14.6f + 0.5f * d}, {-9 + 2 * d, 16 + 0.6f * d}, {-9 + 2 * d, 18 + 0.4f * d}}),
                      x, y, s),
                0.9f, Pen::kPen, 0.7f);
        }
    };
    leg(46, 57, 1.0f);
    leg(63, 54, 0.8f);
    // The near wing, over the back.
    wing({54, 53}, {47, 33}, {34, 13}, {{4, 4}, {5, 21}, {12, 34}, {25, 43}}, {42, 53}, 0.92f);
    // The shoulder grows into the body.
    p.shape(curve({{48, 51}, {51, 46.5f}, {56, 47}, {59, 52}, {57, 57}, {51, 57}}, true), color, 0, true);
    p.shade(curve({{52, 58}, {58, 57}, {60, 50}, {56, 53}}, true), 0.25f);
    p.line(curve({{59, 51}, {57.5f, 56}, {52, 57.6f}}), 0.8f, Pen::kPen, 0.8f);
    // The head: jaw, skull with a brow, horns swept back.
    p.shape(curve({{82, 34}, {88, 39.5f}, {96, 41}, {97, 39.6f}, {90, 36}, {85, 32}}, true), rgb(0.85f), 0.8f, true);
    p.shape(curve({{80, 29}, {73, 24}, {67, 24}}) + curve({{67, 24}, {73, 27.5f}, {79, 32.5f}}), bone, 0.8f);
    p.shape(curve({{78, 36},
                   {77.5f, 30},
                   {81, 26.5f},
                   {86, 27},
                   {90, 29.5f},
                   {97, 31},
                   {99.4f, 33.4f},
                   {98, 35.8f},
                   {90, 36},
                   {84, 37.5f}},
                  true),
            color, 1.0f, true);
    p.light(curve({{80, 29}, {86, 28}, {96, 32}, {88, 31.4f}}, true), 0.3f);
    p.shade(curve({{78, 37}, {86, 34.5f}, {98, 35}, {90, 38}}, true), 0.25f);
    p.shape(curve({{83, 27.5f}, {77, 21}, {71, 19.6f}}) + curve({{71, 19.6f}, {76, 24}, {80.5f, 29.6f}}), bone, 0.8f);
    p.line({{84.6f, 29.6f}, {88.6f, 31.2f}}, 1.3f, Pen::kPen, 0.5f);
    p.shape(oval(87, 31.8f, 1.0f, 0.8f), 0xffd23f, 0.35f);
    p.line({{97, 32.6f}, {96.2f, 33}}, 0.8f);
    for (int i = 0; i < 4; ++i) { // teeth
        const float x = 89 + 2.2f * static_cast<float>(i);
        p.shape({{x, 36}, {x + 1.4f, 35.9f}, {x + 0.8f, 38}}, 0xfffaf0, 0.3f);
    }
}

} // namespace dnd::stamps
