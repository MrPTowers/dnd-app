// Mountains as colored pen drawings (#548): broad bands that fall from a ridge in the light, long spurs in the shade.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

float sway(const Drawn& d, int n, float a) { return (d.chance(n) - .5f) * 2 * a; }

Path shaky(const Path& p, int per, const Drawn& d, int salt, float shake) {
    Path o;
    const int n = static_cast<int>(p.size());
    for (int i = 0; i + 1 < n; ++i) {
        const Spot a = p[std::max(0, i - 1)], b = p[i], c = p[i + 1], e = p[std::min(n - 1, i + 2)];
        for (int s = 0; s < per; ++s) {
            const float t = static_cast<float>(s) / per, t2 = t * t, t3 = t2 * t;
            auto f = [&](float w, float x, float y, float z) {
                return .5f * (2 * x + (y - w) * t + (2 * w - 5 * x + 4 * y - z) * t2 + (3 * x - w - 3 * y + z) * t3);
            };
            const float q = (i == 0 && s == 0) ? 0 : shake;
            o.push_back({f(a.x, b.x, c.x, e.x) + sway(d, salt + i * per + s, q),
                         f(a.y, b.y, c.y, e.y) + sway(d, salt + 500 + i * per + s, q)});
        }
    }
    o.push_back(p.back());
    return o;
}

namespace {
struct Peak {
    float x, foot, high, left, right;
    int bands = 5;
};
void bandedPeak(Drawn& d, const Peak& m, const PenColors& c, int salt, const Tone& ground, float much = 1) {
    const float H = m.high, U = H / 100;
    auto at = [&](float u, float v) { return Spot{m.x + u * U, m.foot - H + v * U}; }; // from the peak, v down
    const int n = m.bands;
    std::vector<Spot> rid, out; // where each band's upper edge meets the ridge and the outline
    const float wl = m.left / U, wr = m.right / U;
    float us[8];
    {
        float sum = 0;
        for (int i = 1; i <= n; ++i) sum += (us[i] = .55f + 1.1f * d.chance(salt + 150 + i));
        us[0] = 0;
        for (int i = 1; i <= n; ++i) us[i] = us[i - 1] + us[i] / sum;
    }
    for (int i = 0; i <= n; ++i) {
        const float u = us[i];
        rid.push_back(i == 0 ? at(0, 0)
                             : at(2 + 9 * std::pow(u, .9f) + sway(d, salt + i, 3.5f),
                                  2 + 84 * std::pow(u, 1.18f) + sway(d, salt + 20 + i, 3.5f)));
        const float v = 36 + 73 * std::pow(u, .85f) + (i == n ? 0 : sway(d, salt + 40 + i, 3.5f));
        out.push_back(at(-wl * std::pow(v / 100, 1.08f) + sway(d, salt + 60 + i, 1.5f), v));
    }
    // the ridge bulges to the right between the bands
    Path ridge;
    for (int i = 0; i < n; ++i) {
        const Spot a = rid[i], b = rid[i + 1];
        const float bulge = (3.2f + sway(d, salt + 80 + i, 2)) * U;
        Path s = shaky({a,
                        {a.x + (b.x - a.x) * .25f + bulge * .62f, a.y + (b.y - a.y) * .27f},
                        {a.x + (b.x - a.x) * .6f + bulge, a.y + (b.y - a.y) * .62f},
                        {b.x + bulge * .25f, b.y - (b.y - a.y) * .06f},
                        b},
                       5, d, salt + 700 + i * 40, .25f * U);
        ridge.insert(ridge.end(), s.begin(), s.end());
    }
    // ---- the shaded side: long spurs that run down to the right, each lying over the one before
    const int k = n;
    Path outR{at(0, 0),
              at(wr * .11f + 1.5f, 11),
              at(wr * .19f + 4, 24),
              at(wr * .34f + 3, 38),
              at(wr * .48f + 4, 55),
              at(wr * .68f + 3, 73),
              at(wr * .85f, 87),
              at(wr * 1.05f, 101)};
    for (size_t i = 1; i + 1 < outR.size(); ++i) {
        outR[i].x += sway(d, salt + 200 + static_cast<int>(i), 1.6f) * U;
        outR[i].y += sway(d, salt + 220 + static_cast<int>(i), 1.6f) * U;
    }
    const Path edgeR = shaky(outR, 4, d, salt + 900, .45f * U);
    std::vector<Path> spur{edgeR};
    for (int i = 1; i <= k; ++i) {
        const float u = static_cast<float>(i) / (k + .15f);
        const Spot a = spotAlong(ridge, std::min(.97f, u * .98f + sway(d, salt + 240 + i, .03f)));
        const Spot b = at(wr * (1.02f - .93f * u) + sway(d, salt + 260 + i, 4),
                          101 + 4 * std::sin(u * 3) + sway(d, salt + 280 + i, 2));
        const float dx = b.x - a.x, dy = b.y - a.y;
        spur.push_back(shaky({a,
                              {a.x + dx * .18f + 1 * U, a.y + dy * .13f},
                              {a.x + dx * .40f + 2.5f * U, a.y + dy * .40f},
                              {a.x + dx * .66f + 1 * U, a.y + dy * .70f},
                              b},
                             4, d, salt + 1000 + i * 40, .7f * U));
    }
    for (int i = 0; i + 1 < static_cast<int>(spur.size()); ++i) {
        Path f = spur[i];
        const Path& low = spur[i + 1];
        f.insert(f.end(), low.rbegin(), low.rend()); // back up the ridge
        {
            const float y0 = low.front().y, y1 = spur[i].front().y;
            for (auto it = ridge.rbegin(); it != ridge.rend(); ++it)
                if (it->y < y0 && it->y > y1 + 1.5f * U) f.push_back({it->x - .6f * U, it->y});
        }
        const float own = d.chance(salt + 300 + i);
        d.fill(f, [&, own](float x, float y) {
            const Near up = nearest(spur[i], x, y), dn = nearest(spur[i + 1], x, y);
            const float ac = up.far / std::max(.01f, up.far + dn.far), t = std::max(up.along, dn.along);
            const float cloud = paint::fbm(static_cast<std::uint32_t>(salt) + 5, x / (8 * U), y / (8 * U)),
                        g = d.speck(x, y, 3);
            // a spur's top edge catches some light, then it falls into the shade
            float deep = ease(.06f, .62f, ac + .25f * (cloud - .5f)) * (1 - .45f * ease(.75f, 1, ac)) +
                         .22f * (own - .5f) - .30f * ease(.35f, 1, t);
            Ink o;
            o.tone = mix(mix(c.main, c.dark, .12f), c.dark, std::clamp(deep * 1.25f + .12f, 0.f, 1.f));
            if (g < .34f * (1 - deep)) o.tone = mix(o.tone, c.main, .6f);
            if (g > 1 - .3f * deep) o.tone = mix(o.tone, c.line, .38f);
            // The ground shows further down, first beside the spurs' dark edges.
            const float bare =
                ease(.44f, .60f, t + .45f * (cloud - .5f) + .32f * (ac - .5f) + .12f * (own - .5f)) * much;
            o.tone = mix(o.tone, lit(ground, 1.02f - .26f * deep + .12f * (g - .5f)), .93f * bare);
            o.solid = 1 - ease(.78f, 1.f, t + .12f * (cloud - .5f));
            return o;
        });
    }
    // ---- the lit side: broad bands
    std::vector<Path> edge;
    for (int i = 0; i <= n; ++i) {
        const Spot a = rid[i], b = out[i];
        const float dx = b.x - a.x, dy = b.y - a.y;
        if (i == 0) {
            edge.push_back(shaky(
                {a, {a.x + dx * .30f - .6f * U, a.y + dy * .36f}, {a.x + dx * .62f + .8f * U, a.y + dy * .70f}, b}, 5,
                d, salt + 1400, .35f * U));
            continue;
        }
        const float w = sway(d, salt + 320 + i, 2) * U;
        edge.push_back(shaky({a,
                              {a.x + dx * .13f, a.y + dy * .06f - .6f * U},
                              {a.x + dx * (.30f + .1f * d.chance(salt + 170 + i)), a.y + dy * .40f + w},
                              {a.x + dx * (.50f + .08f * d.chance(salt + 180 + i)), a.y + dy * .52f - w * .4f},
                              {a.x + dx * .70f, a.y + dy * .84f + w * .5f},
                              {a.x + dx * .88f, a.y + dy * .90f},
                              b},
                             2, d, salt + 1400 + i * 50, 1.15f * U));
    }
    // outline from a band's lower end to the next: a ledge, then a steep drop
    std::vector<Path> drop;
    for (int i = 0; i < n; ++i) {
        const Spot a = out[i], b = out[i + 1];
        drop.push_back(shaky(
            {a, {a.x - 2.2f * U, a.y + 1.2f * U}, {a.x + (b.x - a.x) * .42f + .6f * U, a.y + (b.y - a.y) * .5f}, b}, 4,
            d, salt + 1900 + i * 30, .4f * U));
    }
    auto band = [&](int i) {
        const Path& up = edge[i];
        Path f = up;
        if (i < n) {
            f.insert(f.end(), drop[i].begin(), drop[i].end());
            f.insert(f.end(), edge[i + 1].rbegin(), edge[i + 1].rend());
            const float y0 = rid[i + 1].y, y1 = rid[i].y;
            for (auto it = ridge.rbegin(); it != ridge.rend(); ++it)
                if (it->y < y0 && it->y > y1) f.push_back(*it);
        }
        return f;
    };
    for (int i = 0; i < n; ++i) {
        const float own = d.chance(salt + 340 + i);
        const Path &up = edge[i], &dn = edge[i + 1];
        const float deepest = static_cast<float>(i) / n;
        d.fill(band(i), [&, own, i](float x, float y) {
            const Near a = nearest(up, x, y), b = nearest(dn, x, y);
            const float ac = a.far / std::max(.01f, a.far + b.far), t = std::min(a.along, b.along);
            const float cloud = paint::fbm(static_cast<std::uint32_t>(salt) + 9, x / (9 * U), y / (6 * U)),
                        g = d.speck(x, y, 1);
            float light = .96f - 1.12f * ac + .35f * (cloud - .5f) + .3f * (own - .5f) +
                          .42f * ease(.35f, 1, t) * (1 - ac) - .12f * deepest + (i == 0 ? .22f : 0);
            Ink o;
            o.tone = mix(mix(c.main, c.dark, .16f), c.pale, ease(.34f, 1.15f, light) * .9f);
            if (g < .55f * ease(.1f, .8f, light)) o.tone = mix(o.tone, c.pale, .55f);
            if (g > 1 - .30f * ease(.3f, 1, ac)) o.tone = mix(o.tone, c.dark, .5f);
            o.tone = mix(o.tone, c.dark, .62f * ease(.58f, 1, ac) * (.5f + .5f * ease(.2f, .7f, cloud)));
            const float v = (y - (m.foot - H)) / H;
            const float bare = ease(.50f, .86f, .62f * v + .34f * ac + .75f * (cloud - .5f) + .10f * t) * much;
            o.tone = mix(o.tone, lit(ground, .92f + .24f * ease(.2f, 1, light) + .12f * (g - .5f)), .88f * bare);
            o.solid = 1 - ease(.86f, 1.03f, v + .14f * (cloud - .5f));
            return o;
        });
    }
    // ---- lines
    const float P = H * .0185f;
    for (int i = 1; i <= n; ++i) {
        const float end = i == n ? .55f : d.chance(salt + 360 + i) < .45f ? .42f + .2f * d.chance(salt + 370 + i) : 1;
        Path l;
        for (int s = 0; s <= 16; ++s) l.push_back(spotAlong(edge[i], end * s / 16));
        d.line(l, P * .80f, c.line, 1, .15f, i == n ? .0f : 1);
        if (end < 1 && i < n) {
            Path r;
            for (int s = 0; s <= 6; ++s) r.push_back(spotAlong(edge[i], .74f + .26f * s / 6));
            d.line(r, P * .7f, c.line, .3f, .9f);
        }
    }
    // short inner strokes that follow the bands
    for (int i = 0; i < n; ++i)
        for (int q = 0; q < 3; ++q) {
            const int z = salt + 400 + i * 4 + q;
            const float w = .3f + .5f * d.chance(z), f = .08f + .55f * d.chance(z + 50),
                        t = f + .18f + .22f * d.chance(z + 90);
            Path l;
            for (int s = 0; s <= 5; ++s) {
                const Spot a = spotAlong(edge[i], f + (t - f) * s / 5), b = spotAlong(edge[i + 1], f + (t - f) * s / 5);
                l.push_back({a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w});
            }
            d.line(l, P * .55f, c.line, .9f, .1f, .8f);
        }
    for (int i = 1; i < static_cast<int>(spur.size()); ++i) {
        const float end = .80f + .2f * d.chance(salt + 380 + i);
        Path l;
        for (int s = 0; s <= 16; ++s) l.push_back(spotAlong(spur[i], end * s / 16));
        d.line(l, P * .78f, c.line, 1, .08f);
    }
    for (int i = 0; i + 1 < static_cast<int>(spur.size()); ++i)
        for (int q = 0; q < 2; ++q) {
            const int z = salt + 600 + i * 4 + q;
            const float w = .3f + .5f * d.chance(z), f = .25f + .4f * d.chance(z + 50),
                        t = f + .12f + .2f * d.chance(z + 90);
            Path l;
            for (int s = 0; s <= 5; ++s) {
                const Spot a = spotAlong(spur[i], f + (t - f) * s / 5), b = spotAlong(spur[i + 1], f + (t - f) * s / 5);
                l.push_back({a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w});
            }
            d.line(l, P * .5f, c.line, .6f, .05f, .8f);
        }
    d.line(ridge, P * .85f, c.line, 1, .35f);
    for (int i = 0; i < n; ++i) d.line(drop[i], P * (i >= n - 1 ? .75f : 1.1f), c.line, 1, i >= n - 1 ? .1f : 1);
    d.line(edge[0], P * 1.25f, c.line, 1, .9f);
    d.line(edgeR, P * 1.3f, c.line, 1, .06f);
}
// ---- a grey crag: pale facets falling to the left, grassy slopes to the right
} // namespace

Model::Picture tawnyMountain(float scale, bool parchment, std::uint32_t color, int v, std::uint32_t ground) {
    Drawn d(150, 112, scale, static_cast<std::uint32_t>(5100 + v * 41));
    PenColors c = penColors(color, 0xf4e6cc);
    c.pale = mix(c.main, toneOf(0xfff2dc), 0.86f); // as bright as it gets
    c.line = mix(lit(toneOf(color), .52f), toneOf(0x4a2a0a), .35f);
    c.dark = mix(lit(toneOf(color), .62f), toneOf(0x8a4a1c), .3f);
    const Tone under = ground ? toneOf(ground) : mix(c.main, toneOf(0xa08a52), 0.6f);
    switch (v) {
    case 0: bandedPeak(d, {62, 106, 98, 54, 86, 4}, c, 1, under); break;
    case 1:
        bandedPeak(d, {98, 100, 76, 46, 50, 4}, c, 1, under);
        bandedPeak(d, {56, 107, 98, 52, 66, 3}, c, 3000, under);
        break;
    case 2:
        bandedPeak(d, {88, 106, 98, 64, 58, 3}, c, 1, under);
        bandedPeak(d, {40, 108, 64, 36, 46, 4}, c, 3000, under);
        break;
    case 3: bandedPeak(d, {60, 106, 92, 54, 88, 4}, c, 7000, under); break;
    case 4: bandedPeak(d, {62, 106, 99, 56, 86, 4}, c, 9000, under); break;
    default: bandedPeak(d, {66, 106, 96, 58, 82, 3}, c, 11000, under);
    }
    return d.finish(parchment, color);
}

Model::Picture canyonRocks(float scale, bool parchment, std::uint32_t color, int v, std::uint32_t ground) {
    Drawn d(140, 66, scale, static_cast<std::uint32_t>(6300 + v * 43));
    PenColors c = penColors(color, 0xf0cba6);
    c.line = mix(lit(toneOf(color), .45f), toneOf(0x3a1a0c), .35f);
    c.dark = lit(toneOf(color), .62f);
    const Tone under = ground ? toneOf(ground) : c.main;
    auto k = [&](float x, float f, float h, float l, float r, int z) {
        bandedPeak(d, {x, f, h, l, r, 3}, c, z, under, .6f);
    };
    switch (v) {
    case 0:
        k(122, 44, 26, 18, 16, 1);
        k(98, 48, 38, 24, 26, 9000);
        k(72, 50, 46, 26, 30, 18000);
        k(44, 52, 34, 22, 28, 27000);
        k(22, 58, 22, 15, 20, 36000);
        k(84, 62, 24, 20, 26, 45000);
        k(54, 63, 18, 16, 22, 54000);
        break;
    case 1:
        k(106, 46, 42, 22, 28, 1);
        k(78, 52, 38, 24, 30, 9000);
        k(50, 58, 30, 22, 28, 18000);
        k(104, 62, 24, 20, 26, 27000);
        break;
    default:
        k(84, 50, 34, 20, 24, 1);
        k(58, 54, 42, 22, 30, 9000);
        k(76, 62, 22, 18, 22, 18000);
    }
    return d.finish(parchment, color);
}

} // namespace dnd::stamps
