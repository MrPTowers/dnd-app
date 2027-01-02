// What wind and sand leave, as pen drawings (#552): spires, a rock arch, dunes, and the mouth of a cave.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

// Shade on the ground to the right of something, gone at its edge.
void groundShade(Drawn& d, Spot c, float rx, float ry, Tone tone, float strong) {
    Path oval = circle({0, 0}, 1, 40);
    for (Spot& s : oval) s = {c.x + s.x * rx, c.y + s.y * ry};
    d.fill(oval, [=](float x, float y) {
        return Ink{tone, strong * (1 - ease(0.35f, 1, std::hypot((x - c.x) / rx, (y - c.y) / ry)))};
    });
}

void pebble(Drawn& d, Spot c, float r, const PenColors& p, int n) {
    Path around;
    for (int i = 0; i < 7; ++i) {
        const float a = 2 * kPi * (static_cast<float>(i) + 0.5f * d.chance(n * 9 + i)) / 7,
                    q = r * (0.8f + 0.4f * d.chance(n * 9 + i + 400));
        around.push_back({c.x + q * std::cos(a), c.y + q * 0.72f * std::sin(a)});
    }
    d.fill(around, [&](float x, float y) {
        return Ink{mix(p.pale, p.dark, ease(-0.5f, 0.9f, ((x - c.x) + (y - c.y)) / r)), 1};
    });
    around.push_back(around.front());
    d.line(around, 0.55f, p.line, 1, 1, 0.9f);
}

// A spire: a narrow peak on a wide foot, with layers showing in its sides.
void spire(Drawn& d, float x, float foot, float half, float high, const PenColors& p, int salt) {
    groundShade(d, {x + half * 0.7f, foot}, half * 1.7f, half * 0.4f, p.line, 0.4f);
    const float lean = (d.chance(salt + 5) - 0.3f) * 0.05f;
    // Lower stumps grown onto it first.
    mount(d,
          {x + half * 0.62f, foot - 1, high * (0.44f + 0.16f * d.chance(salt + 1)), half * 0.75f, half * 0.7f, lean, 2,
           0.7f, 0.86f, 1.8f, 0.8f},
          p, salt + 3000);
    mount(d,
          {x - half * 0.55f, foot, high * (0.28f + 0.18f * d.chance(salt + 2)), half * 0.6f, half * 0.7f, lean, 2, 0.8f,
           0.86f, 1.8f, 0.9f},
          p, salt + 6000);
    mount(d, {x, foot + 0.5f, high, half * 1.05f, half * 1.1f, lean, 3, 0.5f, 0.88f, 2.1f, 0.5f}, p, salt);
    const auto wide = [&](float t) { return half * std::pow(1 - t, 2.0f) + 0.5f; };
    const int layers = static_cast<int>(high / 4.5f);
    for (int i = 0; i < layers; ++i) { // short, never all the way across
        const float t =
            0.06f + 0.8f * (static_cast<float>(i) + 0.8f * d.chance(salt + 90 + i)) / static_cast<float>(layers);
        const float w = wide(t), y = foot - high * t, from = -0.85f + 0.9f * d.chance(salt + 120 + i),
                    long_ = 0.35f + 0.5f * d.chance(salt + 150 + i);
        d.line({{x + from * w, y}, {x + (from + long_ * 0.5f) * w, y + 0.5f}, {x + (from + long_) * w, y - 0.2f}}, 0.6f,
               p.line, 0.6f, 0.1f, 0.8f);
    }
}

// A bow of stone along `way`, with `thick` at each of its points: broken edges, and a ridge between the side in the
// light and the one in the shade.
void bow(Drawn& d, const Path& way, const std::vector<float>& thick, const PenColors& p, int salt) {
    Path outer, inner, ridge;
    const std::size_t n = way.size();
    for (std::size_t i = 0; i < n; ++i) {
        const Spot a = way[i ? i - 1 : 0], b = way[std::min(i + 1, n - 1)];
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(0.01f, std::hypot(dx, dy));
        const int k = salt + static_cast<int>(i) * 3;
        const auto off = [&](float by) { return Spot{way[i].x + dy / l * by, way[i].y - dx / l * by}; };
        outer.push_back(off(thick[i] * (0.72f + 0.62f * d.chance(k))));
        inner.push_back(off(-thick[i] * (0.72f + 0.55f * d.chance(k + 1))));
        ridge.push_back(off(thick[i] * (0.55f * d.chance(k + 2) - 0.3f)));
    }
    const float foot = std::max(way.front().y, way.back().y);
    const auto stone = [&](const Path& from, const Path& to, bool outside) {
        Path all = from;
        all.insert(all.end(), to.rbegin(), to.rend());
        d.fill(all, [&, outside](float x, float y) {
            const Near in = nearest(to, x, y), out = nearest(from, x, y);
            const float across = out.far / std::max(0.01f, in.far + out.far), a = kPi * out.along;
            // Which way the face looks: left on the left leg, up on top, right on the right one; the inner side away.
            const float sun = (outside ? 1.0f : -0.75f) * std::cos(a - kPi * 0.27f);
            const float block = paint::unitOf(
                paint::hashOf(static_cast<std::uint32_t>(salt), static_cast<int>(out.along * 9), outside));
            const float cloud = paint::fbm(static_cast<std::uint32_t>(salt) + 9, x / 6, y / 6) - 0.5f;
            const float light = 0.5f + 0.6f * sun + 0.5f * cloud + 0.28f * (block - 0.5f) - 0.35f * across;
            Tone t = mix(mix(p.dark, p.main, ease(0, 0.4f, light)), p.pale, 0.95f * ease(0.3f, 0.95f, light));
            if (d.speck(x, y, 3) < 0.28f) t = mix(t, light > 0.45f ? p.pale : p.line, 0.35f);
            return Ink{t, 1 - 0.9f * ease(foot - 5, foot + 1, y)};
        });
    };
    stone(outer, ridge, true), stone(ridge, inner, false);
    d.line(ridge, 0.75f, p.line, 0.2f, 0.2f, 0.8f);
    for (int i = 0; i < 11; ++i) { // cracks across it, each a part of the way and askew
        const float t = 0.05f + 0.9f * (static_cast<float>(i) + 0.7f * d.chance(salt + 200 + i)) / 11;
        const float slant = 0.07f * (d.chance(salt + 220 + i) - 0.5f);
        const bool above = d.chance(salt + 240 + i) < 0.6f;
        const Spot a = spotAlong(above ? outer : inner, t), b = spotAlong(above ? inner : outer, t + slant);
        const float stop = 0.3f + 0.45f * d.chance(salt + 260 + i), bent = (d.chance(salt + 280 + i) - 0.5f) * 1.8f;
        const Spot m{a.x + (b.x - a.x) * stop * 0.5f + bent, a.y + (b.y - a.y) * stop * 0.5f - bent};
        d.line({a, m, {a.x + (b.x - a.x) * stop, a.y + (b.y - a.y) * stop}}, 0.8f, p.line, 1, 0.1f, 0.9f);
    }
    for (int i = 0; i < 12; ++i) { // and short strokes along it, in the shade
        const float t = 0.05f + 0.86f * d.chance(salt + 300 + i), k = 0.2f + 0.55f * d.chance(salt + 330 + i);
        const Spot a = spotAlong(inner, t), b = spotAlong(inner, t + 0.06f), c = spotAlong(ridge, t),
                   e = spotAlong(ridge, t + 0.06f);
        d.line({{a.x + (c.x - a.x) * k, a.y + (c.y - a.y) * k}, {b.x + (e.x - b.x) * k, b.y + (e.y - b.y) * k}}, 0.55f,
               p.line, 0.4f, 0.2f, 0.8f);
    }
    d.line(outer, 1.0f, p.line, 0.5f, 0.5f);
    d.line(inner, 1.1f, p.line, 0.5f, 0.5f);
}

// A dune: a long back in the light, and the hollow that the wind leaves behind it in shade.
void dune(Drawn& d, Spot at, float size, const PenColors& p, int salt) {
    const auto s = [&](float x, float y) { return Spot{at.x + x * size, at.y + y * size}; };
    const float tip = (d.chance(salt) - 0.5f) * 0.16f;
    const Path back = curve({s(-1, 0.06f), s(-0.62f, -0.06f), s(-0.28f, -0.33f), s(0.02f + tip, -0.46f)}, 8);
    const Path crest =
        curve({s(0.02f + tip, -0.46f), s(0.1f, -0.3f), s(-0.1f, -0.12f), s(0.02f, 0.1f), s(0.26f, 0.24f)}, 8);
    const Path far = curve({s(0.02f + tip, -0.46f), s(0.36f, -0.34f), s(0.66f, -0.1f), s(1, 0.04f)}, 8);
    Path lit = back;
    lit.insert(lit.end(), crest.begin(), crest.end());
    lit.push_back(s(-0.3f, 0.27f)), lit.push_back(s(-0.75f, 0.2f));
    d.fill(lit, [&](float x, float y) {
        const float u = (x - at.x) / size, v = (y - at.y) / size,
                    ripple = paint::noise(static_cast<std::uint32_t>(salt), u * 3, v * 22 + u * 5);
        Tone t = mix(p.pale, p.main, 0.55f * ease(-0.25f, 0.25f, v) + 0.14f * (ripple - 0.5f));
        if (d.speck(x, y, 4) < 0.16f) t = mix(t, p.main, 0.35f);
        return Ink{t, (1 - ease(-0.02f, 0.26f, v)) * ease(-1, -0.6f, u)};
    });
    Path lee = crest;
    lee.insert(lee.end(), far.rbegin(), far.rend());
    d.fill(lee, [&](float x, float y) {
        const float u = (x - at.x) / size, v = (y - at.y) / size;
        const Near edge = nearest(crest, x, y);
        Tone t = mix(p.dark, p.main, ease(0, 0.55f, edge.far / size));
        if (d.speck(x, y, 5) < 0.2f) t = mix(t, p.line, 0.25f);
        return Ink{t, 0.95f * (1 - ease(0.35f, 0.98f, u)) * (1 - ease(0.02f, 0.26f, v))};
    });
    const float w = 0.5f + size * 0.012f;
    d.line(back, w, p.line, 0.1f, 1, 0.95f);
    d.line(crest, w, p.line, 1, 0.1f, 0.95f);
    d.line(far, w, p.line, 1, 0.1f, 0.95f);
    for (int i = 0; i < 3; ++i) {
        const float x = -0.55f + 0.17f * static_cast<float>(i), y = 0.05f + 0.03f * static_cast<float>(i);
        d.line(curve({s(x, y), s(x + 0.12f, y - 0.05f), s(x + 0.25f, y - 0.03f)}, 4), 0.45f, p.line, 0.2f, 0.1f, 0.6f);
    }
}

} // namespace

Model::Picture spires(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant == 0 ? 46.0f : 82.0f, 88, scale, 7100 + static_cast<std::uint32_t>(variant) * 17);
    const PenColors p = penColors(color, 0xf2cc98);
    if (variant == 0) {
        spire(d, 16, 82, 11.5f, 76, p, 1);
        pebble(d, {5, 84}, 1.7f, p, 1), pebble(d, {25, 84.5f}, 1.3f, p, 2);
    } else if (variant == 1) {
        spire(d, 47, 76, 10, 48, p, 1);
        spire(d, 24, 82, 13.5f, 74, p, 200);
        pebble(d, {41, 83}, 1.9f, p, 1), pebble(d, {10, 83.5f}, 1.5f, p, 2);
    } else {
        spire(d, 45, 73, 11, 64, p, 1);
        spire(d, 19, 76, 9, 42, p, 200);
        spire(d, 32, 83, 11.5f, 54, p, 400);
        spire(d, 55, 82, 8, 25, p, 600);
        pebble(d, {18, 84}, 2, p, 1), pebble(d, {46, 85}, 1.5f, p, 2);
    }
    return d.finish(parchment, color);
}

Model::Picture rockArch(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(124, 78, scale, 7400 + static_cast<std::uint32_t>(variant) * 19);
    const PenColors p = penColors(color, 0xf2cc98);
    const auto arch = [&](const Path& through, float foot, float top, int salt) {
        const Path way = curve(through, 3);
        std::vector<float> thick;
        for (std::size_t i = 0; i < way.size(); ++i) {
            const float t = 2 * static_cast<float>(i) / static_cast<float>(way.size() - 1) - 1;
            thick.push_back(top + (foot - top) * std::pow(std::abs(t), 2.2f));
        }
        groundShade(d, {way.front().x + foot, way.front().y}, foot * 1.9f, foot * 0.55f, p.line, 0.45f);
        groundShade(d, {way.back().x + foot * 0.7f, way.back().y}, foot * 1.9f, foot * 0.55f, p.line, 0.45f);
        bow(d, way, thick, p, salt);
        // Broken rock heaped around its feet.
        for (const Spot& at : {way.front(), way.back()}) {
            const int k = salt + static_cast<int>(at.x) * 100;
            mount(d,
                  {at.x - foot * 0.75f, at.y + 2, foot * (1.1f + 0.5f * d.chance(k)), foot * 0.75f, foot * 0.8f, 0.15f,
                   3, 1.6f, 0.86f},
                  p, k + 1);
            mount(d,
                  {at.x + foot * 0.6f, at.y + 2.5f, foot * (0.8f + 0.5f * d.chance(k + 1)), foot * 0.75f, foot * 0.85f,
                   0.15f, 3, 1.6f, 0.86f},
                  p, k + 2001);
        }
    };
    if (variant == 0) {
        arch({{24, 70}, {24, 46}, {34, 24}, {56, 16}, {76, 26}, {83, 46}, {84, 66}}, 10.5f, 6.5f, 1);
        pebble(d, {42, 72}, 2.6f, p, 1), pebble(d, {37, 74.5f}, 1.6f, p, 2), pebble(d, {98, 69}, 2, p, 3);
    } else if (variant == 1) { // low and long, one leg a tower
        spire(d, 91, 68, 14, 50, p, 700);
        arch({{18, 71}, {19, 54}, {34, 37}, {56, 33}, {76, 38}, {88, 47}, {91, 62}}, 9, 5.5f, 100);
        pebble(d, {34, 73}, 2.2f, p, 1), pebble(d, {71, 72}, 2.8f, p, 2);
    } else { // two, one behind the other
        arch({{56, 62}, {56, 44}, {65, 28}, {79, 24}, {92, 33}, {96, 50}, {96, 62}}, 7.5f, 4.5f, 200);
        arch({{16, 72}, {16, 46}, {26, 22}, {44, 15}, {60, 27}, {65, 48}, {65, 71}}, 9.5f, 6, 300);
        pebble(d, {31, 74}, 2.2f, p, 1), pebble(d, {80, 71}, 2.2f, p, 2);
    }
    return d.finish(parchment, color);
}

Model::Picture dunes(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(variant == 0 ? 76.0f : 104.0f, variant == 0 ? 32.0f : 46.0f, scale,
            7700 + static_cast<std::uint32_t>(variant) * 23);
    PenColors p = penColors(color, 0xfff3d8);
    p.dark = mix(lit(p.main, 0.72f), toneOf(0x8d8578), 0.5f);
    if (variant == 0) {
        dune(d, {37, 20}, 35, p, 1);
    } else if (variant == 1) {
        dune(d, {66, 19}, 32, p, 1);
        dune(d, {38, 34}, 36, p, 100);
    } else {
        dune(d, {28, 15}, 24, p, 1);
        dune(d, {72, 20}, 29, p, 100);
        dune(d, {42, 36}, 33, p, 200);
    }
    return d.finish(parchment, color);
}

Model::Picture caveMouth(float scale, bool parchment, std::uint32_t color, int variant) {
    Drawn d(96, 76, scale, 8000 + static_cast<std::uint32_t>(variant) * 29);
    const PenColors p = penColors(color, 0xe6dfd6);
    // The mound and the hole in it, both from the left foot over the top to the right foot.
    const Path mound = variant == 0 ? curve({{6, 62}, {9, 40}, {20, 20}, {42, 9}, {64, 14}, {80, 31}, {90, 58}}, 6)
                                    : curve({{4, 64}, {13, 47}, {24, 36}, {38, 16}, {58, 11}, {76, 27}, {92, 62}}, 6);
    const Path hole = variant == 0 ? curve({{43, 66}, {41, 49}, {47, 36}, {57, 32}, {66, 39}, {70, 52}, {69, 66}}, 6)
                                   : curve({{34, 68}, {33, 56}, {39, 46}, {51, 42}, {63, 46}, {69, 56}, {68, 68}}, 6);
    Path rough = mound;
    for (std::size_t i = 1; i + 1 < rough.size(); ++i) {
        rough[i].x += (d.chance(static_cast<int>(i)) - 0.5f) * 2.6f;
        rough[i].y += (d.chance(static_cast<int>(i) + 90) - 0.5f) * 3.2f;
    }
    const auto between = [&](float t, float k) {
        const Spot a = spotAlong(hole, t), b = spotAlong(rough, t);
        return Spot{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k};
    };
    groundShade(d, {58, 64}, 37, 9, p.line, 0.5f);
    d.fill(rough, [&](float x, float y) {
        const Near in = nearest(hole, x, y), out = nearest(rough, x, y);
        const float k = in.far / std::max(0.01f, in.far + out.far), cloud = paint::fbm(91, x / 8, y / 8) - 0.5f;
        // Folds around the hole, each lit at its outer side; the left and the top are in the light.
        const float fold = k * 3.2f + cloud * 1.3f, in1 = fold - std::floor(fold);
        const float sun = 1 - ease(0.35f, 1, in.along) * 1.05f;
        Tone t = mix(p.main, p.pale, std::clamp(0.2f + 0.75f * sun * in1 + cloud * 0.5f, 0.0f, 1.0f));
        t = mix(t, p.dark, std::clamp(0.75f * (1 - sun) + 0.5f * ease(0.3f, 0, in1) + cloud * 0.4f, 0.0f, 1.0f));
        if (d.speck(x, y, 6) < 0.2f) t = mix(t, sun > 0.5f ? p.pale : p.line, 0.3f);
        return Ink{t, 1 - ease(48, 66, y + 5 * cloud)};
    });
    d.fill(hole, [&](float x, float y) {
        const Near edge = nearest(hole, x, y);
        Tone t = mix(toneOf(0x17110e), p.dark, 0.65f * ease(44, 68, y));
        t = mix(p.dark, t, ease(0, 4.5f, edge.far * (edge.along < 0.4f ? 2.0f : 0.9f)));
        return Ink{t, 1 - ease(58, 67, y)};
    });
    for (int i = 0; i < 17; ++i) { // lines that run around the hole, broken
        const float k = 0.12f + 0.78f * d.chance(200 + i), from = 0.03f + 0.72f * d.chance(230 + i),
                    to = std::min(0.97f, from + 0.1f + 0.2f * d.chance(260 + i));
        Path line;
        for (int s = 0; s <= 8; ++s)
            line.push_back(between(from + (to - from) * static_cast<float>(s) / 8,
                                   k + 0.05f * (d.chance(300 + i * 9 + s) - 0.5f)));
        d.line(line, 1.0f, p.line, 0.3f, 0.1f, 0.85f);
    }
    for (int i = 0; i < 6; ++i) // and some into it
        d.line(
            {between(0.15f + 0.14f * static_cast<float>(i), 0.3f), between(0.16f + 0.135f * static_cast<float>(i), 0)},
            0.9f, p.line, 0.2f, 1, 0.85f);
    d.line(rough, 1.25f, p.line, 0.1f, 0.1f);
    d.line(hole, 1.5f, p.line, 0.3f, 0.3f);
    pebble(d, {28, 67}, 2, p, 1), pebble(d, {77, 67}, 2.6f, p, 2), pebble(d, {82, 70}, 1.5f, p, 3);
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
