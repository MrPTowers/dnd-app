// Sea serpents (#554) as colored pen drawings (#548): a horned one, a finned one, and a great one with antlers, whose
// shadow lies on the water. They look left.

#include "core/stamp_beast_pen.h"
#include "core/stamp_creature.h"
#include "core/stamp_pen_kit.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

// A head's own place: u runs from the neck to the snout, v from the brow down to the jaw; `down` tips the snout.
struct Head {
    Spot o;
    float k, down, slim = 1;
    Spot at(float u, float v) const {
        const float c = std::cos(down), s = std::sin(down);
        v *= slim;
        return {o.x + k * (-u * c + v * s), o.y + k * (u * s + v * c)};
    }
    Path path(const std::vector<Spot>& p) const {
        Path out;
        out.reserve(p.size());
        for (const Spot& q : p) out.push_back(at(q.x, q.y));
        return out;
    }
};

// A thorn, horn or whisker: a line that ends in a point, `w` thick where it starts.
void thorn(Beast& b, const Path& way, float w, const PenColors& c, float low, int salt, float pen = 1.1f) {
    const Body l = bodyOf(way, {w, w * 0.78f, w * 0.48f, 0.05f}, 5);
    Path all;
    for (int i = 0; i <= 12; ++i) all.push_back(l.back(static_cast<float>(i) / 12, 1));
    for (int i = 11; i >= 0; --i) all.push_back(l.back(static_cast<float>(i) / 12, -1));
    b.plate(all, c, low, salt, pen);
}

struct Face {
    PenColors hide, bone;
    Tone eye;
    bool open = false; // its mouth
    float pen = 1.45f;
};
void face(Beast& b, const Head& h, const Face& f, float low, int salt) {
    const float p = f.pen * h.k;
    const PenColors& c = f.hide;
    const auto jaw = [&](std::vector<Spot> q) { // opens around the corner of the mouth
        if (f.open)
            for (Spot& s : q) {
                const float x = s.x - 8, y = s.y - 8;
                s = {8 + x * 0.96f - y * 0.26f, 8 + y * 0.96f + x * 0.26f};
            }
        return h.path(q);
    };
    if (f.open) {
        b.spot(h.path({{9, 6}, {20, 3.6f}, {33, 2.5f}, {31, 8}, {27, 13}, {18, 13}, {10, 11}}), toneOf(0x2c1016));
        for (int i = 0; i < 5; ++i) { // the lower teeth
            const float u = 15 + 3.5f * static_cast<float>(i);
            b.plate(jaw({{u - 1.1f, 6.6f}, {u + 0.5f, 2.6f}, {u + 1.3f, 6.2f}}), f.bone, low, salt + 60 + i, 0.6f);
        }
    }
    b.plate(jaw({{3, 8},
                 {13, 6.6f},
                 {20, 5},
                 {28, 4.3f},
                 {32.5f, 4.6f},
                 {31.5f, 8},
                 {27, 9.8f},
                 {20, 10},
                 {13, 11.8f},
                 {6, 15.5f},
                 {0, 13}}),
            {mix(c.main, c.pale, 0.5f), lit(c.main, 0.86f), c.dark, c.line}, low, salt + 1, p);
    b.plate(h.path({{-9, -9},
                    {-2, -12},
                    {5, -11.6f},
                    {10.5f, -11.4f},
                    {14.5f, -8.2f},
                    {20, -6.2f},
                    {26, -5.6f},
                    {30, -7.2f},
                    {34, -5},
                    {36, -0.5f},
                    {34.6f, 3.8f},
                    {31, 3.4f},
                    {28, 4.3f},
                    {20, 4.8f},
                    {13, 7},
                    {8, 9.4f},
                    {3, 13},
                    {-4, 12},
                    {-9, 9}}),
            c, low, salt + 2, p);
    // The hollow of the cheek and below the brow, then the brow itself.
    b.spot(h.path({{18, -4.2f}, {25, -3.2f}, {29, -0.4f}, {26, 2}, {18, 2.6f}, {11, 4.6f}, {6, 2.4f}, {9, -2.8f}}),
           mix(c.main, c.dark, 0.42f));
    b.spot(h.path({{19, -3.6f}, {26, -2.9f}, {30, -3.6f}, {26, -4.7f}, {20, -5}}), mix(c.main, c.pale, 0.55f));
    b.spot(h.path({{17.2f, -4.6f}, {11, -6.2f}, {7.6f, -3.9f}, {11.6f, -2.2f}}), c.line);
    b.spot(h.path({{13.8f, -4.2f}, {12, -4.5f}, {11.2f, -3.8f}, {12.4f, -3.3f}}), f.eye);
    b.plate(h.path({{20, -5}, {14.5f, -9.4f}, {7, -10}, {-1, -7.6f}, {5, -6.4f}, {11.6f, -5.8f}, {16, -4.2f}}),
            {mix(c.main, c.pale, 0.8f), mix(c.main, c.pale, 0.3f), c.main, c.line}, low, salt + 3, 0.9f * h.k);
    if (f.open)
        for (int i = 0; i < 6; ++i) {
            const float u = 14.5f + 3.3f * static_cast<float>(i), v = 6.3f - 0.13f * (u - 14);
            b.plate(h.path({{u - 1.3f, v - 0.4f}, {u + 0.2f, v + (i == 4 ? 5.6f : 3.8f)}, {u + 1.3f, v - 0.7f}}),
                    f.bone, low, salt + 70 + i, 0.6f);
        }
    static const Drawn dice(1, 1, 1, 91);
    for (int i = 0; i < 46; ++i) { // the same rough hide as the body's
        const int k = salt + i * 4;
        const float u = -7 + 38 * dice.chance(k),
                    v = (u < 8 ? -8.0f : -4.5f) + (u < 8 ? 15.0f : 7.5f) * dice.chance(k + 1),
                    l = 0.8f + 1.3f * dice.chance(k + 2);
        b.line(h.path({{u, v - l * 0.5f}, {u + l * 0.5f, v}, {u + l * 0.2f, v + l * 0.7f}}),
               (0.5f + 0.5f * dice.chance(k + 3)) * h.k, i % 4 == 0 ? c.pale : mix(c.main, c.line, 0.75f), 0.3f, 0.2f);
    }
    b.line(h.path({{34.8f, 3.6f}, {31, 3.5f}, {28, 4.4f}, {20, 4.9f}, {13, 7.1f}, {9, 7.6f}}), 1.25f * h.k, c.line,
           0.6f, 0.2f);
    b.line(h.path({{33, -3.4f}, {31, -3.8f}, {30.4f, -2.2f}, {32, -1.6f}}), 1.3f * h.k, c.line, 0.7f, 0.3f);
    for (const std::vector<Spot>& w :
         {std::vector<Spot>{{26.5f, -5}, {25.4f, -2.4f}, {26.2f, 0}},
          std::vector<Spot>{{23, -5.2f}, {22, -2.8f}, {22.6f, -1}},
          std::vector<Spot>{{8.6f, -1}, {5.4f, 2.6f}, {6.2f, 7.4f}}, std::vector<Spot>{{3, -4}, {0.4f, 1}, {1.6f, 7}},
          std::vector<Spot>{{18, 0.4f}, {14.6f, 2.2f}, {12, 1.6f}}, std::vector<Spot>{{-2, -6}, {-4, -1}, {-3, 4}},
          std::vector<Spot>{{22, 7.2f}, {17, 8.2f}, {13.6f, 9.6f}}})
        b.line(h.path(w), 0.75f * h.k, c.line, 0.2f, 0.1f);
}

} // namespace

Model::Picture hornedSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const Tone line = mix(lit(toneOf(color), 0.3f), toneOf(0x12121c), 0.6f), main = toneOf(color);
    Skin skin{inkOf(main, mix(main, toneOf(0xc8c8d8), 0.5f), line)};
    skin.pen = 2.0f, skin.scales = 0.5f, skin.rough = 0.6f;
    const PenColors green = inkOf(mix(main, toneOf(0x6fa48c), 0.85f), toneOf(0xa9cdb8), line),
                    flame = inkOf(toneOf(0xc04e22), toneOf(0xe08a4c), line),
                    bone = inkOf(toneOf(0xc9c4a8), toneOf(0xeceada), line);
    Drawn d(variant ? 112.0f : 168.0f, variant ? 112.0f : 90.0f, scale, 9100 + static_cast<std::uint32_t>(variant));
    Beast b(d);
    b.shadows(false);
    const auto crown = [&](const Head& h, bool near) {
        if (!near) {
            b.plate(h.path({{6, -9}, {9, -18}, {14, -30}, {8, -24}, {3, -18}, {0, -10}}), flame, 0, 11, 1.5f);
            thorn(b, h.path({{7, -9}, {10, -19}, {15, -32}}), 1.9f, green, 0, 12, 1.5f);
            return;
        }
        thorn(b, h.path({{2, -9}, {-3, -19}, {-3, -31}}), 2.3f, green, 0, 13, 1.5f);
        thorn(b, h.path({{-3, -8}, {-11, -17}, {-14, -29}}), 2.3f, green, 0, 14, 1.5f);
        b.plate(h.path({{0, -5}, {-9, -12}, {-19, -17}, {-15, -8}, {-20, 0}, {-13, 2}, {-14, 10}, {-5, 9}, {1, 6}}),
                flame, 0, 15, 1.6f);
        thorn(b, h.path({{0, -4}, {-9, -11}, {-20, -18}}), 1.7f, green, 0, 16, 1.4f);
        thorn(b, h.path({{0, 1}, {-10, 0}, {-22, 0}}), 1.7f, green, 0, 17, 1.4f);
        thorn(b, h.path({{0, 6}, {-7, 9}, {-15, 11}}), 1.5f, green, 0, 18, 1.4f);
        thorn(b, h.path({{33, -5}, {35.5f, -9.5f}, {33.5f, -14}}), 2.1f, green, 0, 19, 1.4f);
        thorn(b, h.path({{20, 9}, {19, 13}, {15, 17}}), 1.4f, green, 0, 20, 1.2f);
    };
    const auto studs = [&](const Body& on, int many, int salt) {
        for (int i = 0; i < many; ++i) {
            const float t = 0.2f + 0.62f * (static_cast<float>(i) + 0.5f) / static_cast<float>(many),
                        off = i % 2 ? 0.35f : -0.15f;
            const Spot a = on.back(t, off), m = on.back(t + 0.05f, off + 0.35f), e = on.back(t + 0.13f, off + 0.3f);
            thorn(b, {a, m, e}, 1.35f, green, 0, salt + i, 1.0f);
        }
    };
    const Face look{skin.c, bone, toneOf(0xb08a50), true};
    if (variant == 0) { // its head, a loop and the tail out of the water
        const Body tail = bodyOf({{149, 46}, {150, 35}, {154, 24}, {162, 9}}, {3.4f, 2.9f, 2, 0.1f});
        thorn(b, {{150, 36}, {143, 29}, {140, 17}}, 1.9f, green, 0, 31, 1.6f);
        thorn(b, {{152, 30}, {158, 26}, {166, 23}}, 1.7f, green, 0, 32, 1.6f);
        thorn(b, {{150, 39}, {157, 36}, {165, 37}}, 1.7f, green, 0, 33, 1.6f);
        Skin thin = skin;
        thin.scales = 0, thin.pen = 1.7f;
        Body t2 = tail;
        t2.wet0 = true;
        b.body(t2, thin, 40);
        b.ripples({149, 43}, 6, 50);
        Body loop = bodyOf({{100, 72}, {97, 58}, {99, 44}, {107, 33}, {118, 30}, {127, 36}, {131, 48}},
                           {8.4f, 8.2f, 8, 7.6f, 7, 6.3f, 5.6f});
        loop.wet0 = loop.wet1 = true;
        fins(b, loop, 0.12f, 0.9f, 7, 9.5f, 0.045f, 0.5f, green, 60);
        b.body(loop, skin, 100);
        studs(loop, 7, 160);
        b.ripples({100, 69}, 10.5f, 170), b.ripples({131, 45}, 7.5f, 190);
        Body neck =
            bodyOf({{34, 43}, {43, 37}, {54, 39}, {62, 48}, {66, 60}, {67, 72}}, {8.6f, 9, 9.3f, 9.4f, 9.4f, 9.4f});
        neck.wet1 = true;
        const Head h{{36, 43}, 0.86f, 0.78f};
        crown(h, false);
        fins(b, neck, 0.2f, 0.86f, 5, 10, 0.05f, 0.55f, green, 210);
        b.body(neck, skin, 250);
        studs(neck, 5, 310);
        b.ripples({67, 69}, 12, 320);
        face(b, h, look, 0, 340);
        crown(h, true);
    } else { // reared up
        Body loop =
            bodyOf({{84, 96}, {83, 82}, {88, 70}, {97, 71}, {102, 82}, {102, 94}}, {6.8f, 6.8f, 6.4f, 6, 5.5f, 5.2f});
        loop.wet0 = loop.wet1 = true;
        fins(b, loop, 0.15f, 0.85f, 4, 8, 0.06f, 0.5f, green, 60);
        b.body(loop, skin, 100);
        b.ripples({84, 95}, 9, 170), b.ripples({102, 93}, 7, 190);
        Body neck = bodyOf({{40, 34}, {51, 30}, {61, 38}, {62, 53}, {55, 69}, {52, 85}, {54, 99}},
                           {8.4f, 9, 9.8f, 10.4f, 10.8f, 11, 11});
        neck.wet1 = true;
        const Head h{{42, 36}, 0.9f, 0.5f};
        crown(h, false);
        fins(b, neck, 0.14f, 0.84f, 7, 10, 0.045f, 0.55f, green, 210);
        b.body(neck, skin, 250);
        studs(neck, 7, 310);
        b.ripples({54, 99}, 14, 320);
        face(b, h, look, 0, 340);
        crown(h, true);
    }
    b.finish(parchment);
    return d.finish(parchment, color);
}

Model::Picture finnedSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const Tone line = mix(lit(toneOf(color), 0.3f), toneOf(0x14304c), 0.75f), main = toneOf(color),
               violet = mix(main, toneOf(0x7474b4), 0.85f);
    Skin skin{inkOf(main, mix(main, toneOf(0xc4e4da), 0.8f), line)};
    skin.pen = 1.8f, skin.scales = 1.1f, skin.rough = 0.45f, skin.other = violet, skin.turns = 0.9f;
    skin.belly = mix(main, toneOf(0xcfe0d4), 0.6f), skin.bellyWide = 0.13f;
    Skin back = skin; // the other way around
    back.c = inkOf(violet, mix(violet, toneOf(0xd0d4ec), 0.55f), line), back.other = main;
    const PenColors skinOf = inkOf(mix(main, toneOf(0xa8ccc0), 0.7f), toneOf(0xcfe4da), line);
    Drawn d(variant ? 150.0f : 176.0f, variant ? 118.0f : 98.0f, scale, 9300 + static_cast<std::uint32_t>(variant));
    Beast b(d);
    b.shadows(false);
    const auto part = [&](const Body& on, const Skin& s, int many, float tall, int salt) {
        web(b, on, 0.1f, 0.9f, many, tall, 0.25f, skinOf, salt);
        b.body(on, s, salt + 300);
    };
    const auto head = [&](const Head& h) {
        thorn(b, h.path({{5, -9}, {-8, -18}, {-15, -34}}), 2.4f, skinOf, 0, 11, 1.5f);
        face(b, h, {skin.c, skinOf, toneOf(0xc8dcd0)}, 0, 340);
        b.plate(h.path({{2, -3}, {-8, -6}, {-20, -5}, {-12, -1}, {-17, 4}, {-8, 4}, {-9, 10}, {-1, 8}, {3, 4}}), skinOf,
                0, 15, 1.3f);
        b.line(h.path({{2, 0}, {-8, -3}, {-16, -4}}), 0.8f, line);
        thorn(b, h.path({{2, -8}, {-15, -12}, {-30, -25}}), 3, skinOf, 0, 16, 1.5f);
    };
    const auto fluke = [&](const Head& h) { // the tail's end, a leaf with a hooked edge
        b.plate(h.path({{0, 2}, {-3, -8}, {3, -20}, {16, -30}, {12, -19}, {16, -12}, {9, -11}, {8, -3}, {3, 3}}),
                skinOf, 0, 21, 1.6f);
        b.line(h.path({{1, 0}, {2, -12}, {11, -25}}), 0.9f, line);
        b.line(h.path({{2, -8}, {7, -11}, {13, -12}}), 0.7f, line);
    };
    if (variant == 0) { // swimming
        Body tail = bodyOf({{160, 90}, {165, 79}, {163, 68}, {157, 60}}, {3.4f, 3, 2.4f, 1.8f});
        tail.wet0 = true;
        fluke({{157, 61}, 0.85f, 0.1f});
        b.body(tail, back, 30);
        b.ripples({160, 87}, 5, 50);
        Body third = bodyOf({{120, 90}, {121, 79}, {127, 71}, {136, 70}, {143, 78}, {145, 90}},
                            {5.6f, 5.6f, 5.4f, 5.1f, 4.7f, 4.4f});
        third.wet0 = third.wet1 = true;
        part(third, back, 4, 8, 60);
        b.ripples({120, 87}, 7, 70), b.ripples({145, 87}, 6, 80);
        Body second = bodyOf({{60, 90}, {64, 76}, {73, 66}, {85, 62}, {97, 67}, {105, 77}, {108, 90}},
                             {7.8f, 7.7f, 7.4f, 7.1f, 6.7f, 6.2f, 5.8f});
        second.wet0 = second.wet1 = true;
        part(second, skin, 5, 10, 700);
        b.ripples({60, 87}, 9.5f, 90), b.ripples({108, 87}, 7.5f, 95);
        Body neck = bodyOf({{36, 31}, {45, 28}, {52, 36}, {50, 49}, {42, 61}, {38, 74}, {41, 89}},
                           {6.6f, 7, 7.6f, 8, 8.4f, 8.6f, 8.6f});
        neck.wet1 = true;
        part(neck, skin, 5, 9, 1400);
        b.ripples({41, 88}, 11, 100);
        head({{37, 32}, 0.78f, 0.62f, 0.86f});
    } else { // coiled, high over the water
        Body tail = bodyOf({{132, 108}, {136, 97}, {134, 86}, {128, 78}}, {3.8f, 3.4f, 2.6f, 1.9f});
        tail.wet0 = true;
        fluke({{128, 79}, 0.9f, 0.1f});
        b.body(tail, back, 30);
        b.ripples({132, 107}, 5.5f, 50);
        Body arch = bodyOf({{62, 96}, {58, 74}, {64, 50}, {80, 36}, {99, 39}, {111, 56}, {115, 78}, {114, 96}},
                           {7.6f, 7.8f, 7.8f, 7.5f, 7, 6.5f, 6, 5.6f});
        arch.wet0 = arch.wet1 = true;
        part(arch, back, 8, 11, 60);
        b.ripples({114, 95}, 8, 70);
        Body small =
            bodyOf({{78, 108}, {78, 94}, {86, 82}, {96, 85}, {101, 96}, {101, 107}}, {6, 6, 5.7f, 5.3f, 5, 4.7f});
        small.wet0 = small.wet1 = true;
        part(small, skin, 4, 8, 700);
        b.ripples({78, 107}, 8, 90), b.ripples({101, 106}, 6.5f, 95);
        Body neck =
            bodyOf({{34, 48}, {43, 44}, {52, 52}, {52, 66}, {47, 80}, {48, 104}}, {6.9f, 7.4f, 8, 8.5f, 8.8f, 8.8f});
        neck.wet1 = true;
        part(neck, skin, 5, 9, 1400);
        b.ripples({48, 103}, 11.5f, 100);
        head({{35, 49}, 0.82f, 0.66f, 0.86f});
    }
    b.finish(parchment);
    return d.finish(parchment, color);
}

Model::Picture greatSerpent(float scale, bool parchment, std::uint32_t color, int variant) {
    const Tone main = toneOf(color), line = mix(lit(main, 0.3f), toneOf(0x1c1012), 0.6f);
    Skin skin{inkOf(main, mix(main, toneOf(0xe2b4a4), 0.55f), line)};
    skin.pen = 1.05f, skin.scales = 2.2f;
    const PenColors skinOf = inkOf(mix(main, toneOf(0xbc9884), 0.7f), toneOf(0xd4b4a0), line),
                    antler = inkOf(toneOf(0xa98e78), toneOf(0xdcc8ae), line);
    if (variant == 1) { // its tail, to stand further off
        Drawn d(136, 128, scale, 9501);
        Beast b(d);
        const float low = 88;
        // The fin: skin between spines above and below the tail's end.
        b.plate({{38, 40},
                 {42, 24},
                 {47, 27},
                 {54, 14},
                 {58, 22},
                 {68, 13},
                 {72, 18},
                 {86, 5},
                 {80, 20},
                 {60, 30},
                 {46, 38}},
                skinOf, low, 11, 1.1f);
        b.plate({{46, 37}, {49, 50}, {56, 44}, {64, 55}, {67, 42}, {76, 47}, {76, 33}, {86, 31}, {83, 18}, {60, 28}},
                skinOf, low, 12, 1.1f);
        for (const Path& p :
             {Path{{44, 36}, {54, 15}}, Path{{54, 30}, {67, 14}}, Path{{50, 34}, {63, 53}}, Path{{58, 29}, {75, 46}},
              Path{{66, 25}, {84, 31}}, Path{{42, 38}, {42, 26}}, Path{{47, 36}, {50, 48}}})
            b.line(p, 0.8f, line, 0.9f, 0.2f);
        Body tail = bodyOf({{26, 88}, {27, 74}, {31, 58}, {38, 44}, {50, 33}, {66, 26}, {88, 3}},
                           {7.2f, 6.8f, 6, 5, 3.9f, 2.6f, 0.1f});
        tail.low0 = tail.low1 = low, tail.wet0 = true;
        fins(b, tail, 0.06f, 0.42f, 4, 7, 0.045f, 0.3f, skinOf, 30);
        b.body(tail, skin, 60);
        b.ripples({26, 87}, 9.5f, 90);
        b.finish(parchment);
        return d.finish(parchment, color);
    }
    Drawn d(214, 150, scale * 0.92f, 9500); // no stamp is over 200 units wide
    Beast b(d);
    const float low = 97;
    const auto horn = [&](const Path& stem, const Path& branch, int salt) {
        for (const auto& [way, r] : {std::pair{branch, std::vector<float>{1.9f, 1.4f, 0.1f}},
                                     std::pair{stem, std::vector<float>{3.1f, 2.7f, 2.4f, 2, 1.5f, 0.15f}}}) {
            Body h = bodyOf(way, r);
            h.low0 = h.low1 = low;
            Skin s{antler};
            s.pen = 1.2f, s.scales = 0;
            b.body(h, s, salt);
            for (int i = 1; i < 12; ++i) { // rings
                const float t = 0.06f * static_cast<float>(i) + 0.01f * static_cast<float>(i % 3);
                b.line({h.back(t, 0.9f), h.back(t + 0.018f, 0.1f), h.back(t + 0.004f, -0.8f)}, 0.55f, line, 0.3f, 0.2f);
            }
            salt += 40;
        }
    };
    horn({{27, 54}, {24, 42}, {27, 31}, {37, 25}, {42, 14}, {47, 3}}, {{36, 26}, {43, 24}, {50, 24}}, 10);
    Body body = bodyOf({{34, 62},
                        {46, 61},
                        {58, 69},
                        {70, 79},
                        {84, 82},
                        {98, 75},
                        {109, 59},
                        {121, 42},
                        {137, 31},
                        {154, 29},
                        {170, 35},
                        {180, 46},
                        {183, 58}},
                       {11.5f, 11.5f, 11.6f, 11.8f, 12.3f, 12.6f, 12.6f, 12.3f, 11.6f, 10.8f, 9.8f, 9, 8.6f});
    body.low0 = 101, body.touches = 0.36f, body.lowTouch = 93, body.low1 = 56, body.wet1 = true;
    fins(b, body, 0.05f, 0.33f, 6, 9, 0.022f, 0.35f, skinOf, 100);
    fins(b, body, 0.36f, 0.93f, 9, 15, 0.022f, 0.3f, skinOf, 150);
    b.body(body, skin, 300);
    b.ripples({84, 92}, 17, 600), b.ripples({182.5f, 54}, 10.5f, 640);
    const Head h{{36, 62}, 1.0f, 0.93f};
    b.plate(h.path({{2, -9}, {-7, -17}, {-10, -10}, {-20, -13}, {-17, -4}, {-25, 1}, {-14, 5}, {-15, 13}, {-3, 11}}),
            skinOf, low, 31, 1.2f);
    b.line(h.path({{0, -6}, {-9, -9}, {-18, -12}}), 0.8f, line),
        b.line(h.path({{0, 0}, {-12, 0}, {-22, 1}}), 0.8f, line);
    for (const std::vector<Spot>& q :
         {std::vector<Spot>{{8, 13}, {3, 20}, {0, 12}}, std::vector<Spot>{{16, 10}, {13, 16}, {10, 12}}})
        b.plate(h.path(q), skinOf, low, 35, 1.0f);
    face(b, h, {skin.c, skinOf, toneOf(0xa8805c), false, 1.05f}, low, 340);
    horn({{41, 55}, {49, 47}, {52, 36}, {61, 30}, {71, 27}, {81, 11}}, {{60, 31}, {61, 23}, {65, 14}}, 800);
    b.finish(parchment);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
