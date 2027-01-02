// A flying dragon (#554) as a colored pen drawing (#548), seen from above or from the side.

#include "core/stamp_beast_pen.h"
#include "core/stamp_creature.h"
#include "core/stamp_pen_kit.h"

#include <cmath>

namespace dnd::stamps {

namespace {

// Skin between the fingers of a wing: from the shoulder over the wrist to the tips, hollow between them.
void wing(Beast& b, Spot shoulder, Spot wrist, const Path& tips, Spot rump, const PenColors& skin,
          const PenColors& bone, int salt) {
    Path all{shoulder,
             {(shoulder.x + wrist.x) / 2 + 0.06f * (wrist.y - shoulder.y),
              (shoulder.y + wrist.y) / 2 - 0.06f * (wrist.x - shoulder.x)},
             wrist};
    Path ends = tips;
    ends.push_back(rump);
    for (std::size_t i = 0; i < ends.size(); ++i) {
        if (i > 0) { // the edge sags toward the wrist
            const Spot a = ends[i - 1], e = ends[i];
            for (const float t : {0.25f, 0.5f, 0.75f}) {
                const float in = 0.30f * 4 * t * (1 - t) * 0.75f;
                const Spot m{a.x + (e.x - a.x) * t, a.y + (e.y - a.y) * t};
                all.push_back({m.x + (wrist.x - m.x) * in, m.y + (wrist.y - m.y) * in});
            }
        }
        all.push_back(ends[i]);
    }
    b.plate(all, skin, 0, salt, 1.5f);
    for (const Spot& t : tips) {
        const Spot m{(wrist.x + t.x) / 2 - 0.05f * (t.y - wrist.y), (wrist.y + t.y) / 2 + 0.05f * (t.x - wrist.x)};
        b.line({wrist, m, t}, 2.4f, bone.line, 1, 0.3f);
        b.line({wrist, m, t}, 1.0f, bone.main, 1, 0.2f);
    }
    for (int i = 0; i < 9; ++i) { // veins
        static const Drawn dice(1, 1, 1, 95);
        const Spot t = ends[static_cast<std::size_t>(i) % ends.size()],
                   u = ends[(static_cast<std::size_t>(i) + 1) % ends.size()];
        const float f = 0.3f + 0.4f * dice.chance(salt + i), g = 0.35f + 0.25f * dice.chance(salt + 20 + i);
        const Spot far{t.x + (u.x - t.x) * f, t.y + (u.y - t.y) * f};
        b.line({{wrist.x + (far.x - wrist.x) * g, wrist.y + (far.y - wrist.y) * g},
                {wrist.x + (far.x - wrist.x) * (g + 0.22f), wrist.y + (far.y - wrist.y) * (g + 0.22f)}},
               0.7f, bone.line, 0.4f, 0.1f);
    }
    b.line({shoulder, all[1], wrist}, 4.6f, bone.line, 1, 0.8f);
    b.line({shoulder, all[1], wrist}, 2.6f, bone.main, 1, 0.7f);
    b.plate({{wrist.x - 1.6f, wrist.y + 0.8f},
             {wrist.x - 0.6f * (shoulder.x - wrist.x) * 0.16f, wrist.y - 6},
             {wrist.x + 1.8f, wrist.y}},
            bone, 0, salt + 30, 1);
}

} // namespace

Model::Picture flyingDragon(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant ? 150.0f : 128.0f, variant ? 116.0f : 124.0f, scale, 9900 + static_cast<std::uint32_t>(variant));
    Beast b(d);
    b.shadows(false);
    const Tone main = toneOf(color), line = mix(lit(main, 0.25f), toneOf(0x1a0a10), 0.5f),
               deep = mix(main, toneOf(0x8c2c48), 0.55f);
    const PenColors skin = inkOf(mix(main, toneOf(0xd0683c), 0.6f), toneOf(0xf0a468), line),
                    bone = inkOf(deep, mix(deep, toneOf(0xf0b0a0), 0.5f), line),
                    horn = inkOf(toneOf(0xc8b090), toneOf(0xf0e4cc), line);
    Skin hide{bone};
    hide.pen = 1.5f, hide.scales = 1.2f, hide.rough = 0.7f;
    const auto leg = [&](const Path& p, float thick, int salt) {
        b.body(bodyOf(p, {thick, thick * 0.8f, thick * 0.5f, thick * 0.4f}), hide, salt);
        const Spot f = p.back();
        for (const float a : {-0.6f, 0.1f, 0.8f})
            b.line({f, {f.x + 3.4f * std::cos(a + 1.2f), f.y + 3.4f * std::sin(a + 1.2f)}}, 1.4f, line, 1, 0.2f);
    };
    if (variant == 0) { // from above, banking: its head at the upper right
        wing(b, {66, 46}, {48, 22}, {{6, 8}, {14, 28}, {30, 44}}, {54, 60}, skin, bone, 1);
        wing(b, {76, 54}, {102, 66}, {{122, 110}, {100, 104}, {80, 92}}, {62, 72}, skin, bone, 60);
        leg({{56, 66}, {46, 64}, {40, 70}, {37, 76}}, 4, 120), leg({{62, 72}, {60, 82}, {66, 88}, {64, 94}}, 4, 160);
        const Body tail =
            bodyOf({{60, 66}, {46, 78}, {36, 92}, {24, 96}, {17, 88}, {24, 82}, {30, 90}, {24, 104}, {12, 116}},
                   {6.5f, 5, 4, 3.2f, 2.6f, 2.2f, 1.8f, 1.3f, 0.6f});
        b.plate({{13, 113}, {6, 108}, {3, 121}, {15, 121}}, skin, 0, 200, 1.2f);
        fins(b, tail, 0.05f, 0.6f, 9, 4, 0.03f, 0.3f, horn, 210);
        b.body(tail, hide, 230);
        const Body body =
            bodyOf({{57, 69}, {64, 58}, {73, 48}, {84, 40}, {94, 38}, {104, 33}}, {6, 9, 9.5f, 6.5f, 5, 4});
        b.body(body, hide, 260);
        fins(b, body, 0.08f, 0.92f, 11, 4.6f, 0.028f, -0.3f, horn, 300, 0.1f);
        for (const float s : {-1.0f, 1.0f})
            b.plate({{104, 32 + 2.2f * s}, {98, 31 + 7.5f * s}, {90, 30 + 9.5f * s}, {100, 32 + 3.2f * s}}, horn, 0,
                    340 + static_cast<int>(s), 1);
        b.plate(
            {{99, 32}, {103, 27}, {110, 25.5f}, {117, 23}, {124, 23.5f}, {123, 28}, {116, 32}, {108, 37}, {102, 38}},
            bone, 0, 350, 1.5f);
        b.line({{124, 26}, {115, 28.5f}, {107, 32}}, 0.9f, line, 0.5f, 0.1f);
        b.spot({{108, 28}, {112, 26.6f}, {111, 29}}, toneOf(0xf0d060)),
            b.spot({{110, 34}, {114, 31.4f}, {113, 34}}, toneOf(0xf0d060));
    } else { // from the side, beating its wings
        wing(b, {74, 62}, {92, 26}, {{126, 8}, {130, 30}, {118, 46}}, {96, 64},
             {mix(skin.pale, skin.main, 0.6f), lit(skin.main, 0.78f), lit(skin.dark, 0.8f), line}, bone, 1);
        const Body tail = bodyOf({{92, 72}, {108, 78}, {122, 74}, {134, 78}, {142, 90}}, {7, 5, 3.6f, 2.2f, 0.8f});
        b.plate({{139, 86}, {147, 84}, {148, 98}, {138, 97}}, skin, 0, 60, 1.2f);
        fins(b, tail, 0.02f, 0.9f, 7, 5, 0.04f, 0.3f, horn, 70);
        b.body(tail, hide, 90);
        leg({{90, 76}, {98, 88}, {94, 96}, {99, 103}}, 5.5f, 120),
            leg({{66, 74}, {62, 86}, {56, 90}, {54, 96}}, 4.5f, 160);
        Skin front = hide;
        front.belly = toneOf(0xd8a878), front.bellyWide = 0.18f;
        const Body body = bodyOf({{34, 42}, {42, 38}, {50, 44}, {57, 56}, {70, 67}, {84, 72}, {96, 73}},
                                 {5, 5.6f, 6.4f, 8.5f, 11, 10.5f, 6.5f});
        fins(b, body, 0.04f, 0.97f, 12, 6.5f, 0.024f, 0.35f, horn, 200);
        b.body(body, front, 230);
        wing(b, {68, 60}, {54, 24}, {{20, 4}, {12, 26}, {24, 44}, {44, 60}}, {84, 64}, skin, bone, 300);
        b.plate({{35, 37}, {42, 28}, {52, 25}, {45, 32}, {40, 39}}, horn, 0, 360, 1.1f),
            b.plate({{33, 36}, {36, 27}, {44, 21}, {40, 30}, {37, 38}}, horn, 0, 365, 1.1f);
        b.plate({{38, 37},
                 {32, 35},
                 {26, 37},
                 {19, 42},
                 {12, 45},
                 {10, 50},
                 {15, 51},
                 {22, 50},
                 {27, 52},
                 {19, 56},
                 {16, 59},
                 {24, 59},
                 {33, 55},
                 {39, 48}},
                bone, 0, 370, 1.5f);
        b.spot({{26, 42}, {31, 40}, {30, 43.4f}}, toneOf(0xf0d060));
        b.line({{23, 41.6f}, {28, 38.6f}, {33, 39}}, 1.3f, line, 0.4f, 0.2f);
        for (int i = 0; i < 4; ++i)
            b.plate({{13.5f + 3.2f * static_cast<float>(i), 50.6f},
                     {14.8f + 3.2f * static_cast<float>(i), 54},
                     {16 + 3.2f * static_cast<float>(i), 50.4f}},
                    horn, 0, 380 + i, 0.5f);
    }
    b.finish(parchment);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
