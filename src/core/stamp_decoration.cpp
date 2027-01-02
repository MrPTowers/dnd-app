// The stamps that decorate a map (#261): compass roses, title banners, scrolls, scale bars and borders.

#include "core/stamp_decoration.h"

#include "core/stamp_flat.h"
#include "core/stamps.h"
#include "core/world_paint_piece.h"

#include <algorithm>
#include <cmath>

namespace dnd::stamps {

namespace {

constexpr std::uint32_t kPaper = 0xecdcb4, kInk = 0x3a2a20;

Spot around(Spot c, float r, float turn) { // turn 0 is north, clockwise
    return {c.x + r * std::sin(turn), c.y - r * std::cos(turn)};
}

// One point of a star: its left half light, its right half in color.
void starPoint(Sheet& s, Spot c, float turn, float reach, float waist, float half, std::uint32_t color, bool main) {
    const Spot tip = around(c, reach, turn), l = around(c, waist, turn - half), r = around(c, waist, turn + half);
    s.fill({c, l, tip}, kPaper);
    s.fill({c, r, tip}, color, main);
    s.line({l, tip, r}, 0.75f);
    s.line({c, tip}, 0.5f);
}

void letter(Sheet& s, char which, Spot at, float h) {
    const auto p = [&](float x, float y) { return Spot{at.x + x * h, at.y + y * h}; };
    const float thick = h * 0.17f, thin = h * 0.09f;
    const auto foot = [&](float x, float y) { s.line({p(x - 0.14f, y), p(x + 0.14f, y)}, thin); };
    switch (which) {
    case 'N':
        s.line({p(-0.32f, 0.5f), p(-0.32f, -0.5f)}, thin);
        s.line({p(-0.34f, -0.5f), p(0.32f, 0.5f)}, thick);
        s.line({p(0.32f, 0.5f), p(0.32f, -0.5f)}, thin);
        foot(-0.32f, 0.5f), foot(-0.36f, -0.5f), foot(0.32f, -0.5f);
        break;
    case 'E':
        s.line({p(-0.2f, 0.5f), p(-0.2f, -0.5f)}, thick);
        for (const float y : {-0.5f, 0.0f, 0.5f}) s.line({p(-0.32f, y), p(y == 0.0f ? 0.16f : 0.28f, y)}, thin);
        for (const float y : {-0.5f, 0.5f}) s.line({p(0.28f, y), p(0.28f, y * 0.65f)}, thin);
        break;
    case 'S':
        s.line(curve({p(0.24f, -0.3f), p(0.02f, -0.5f), p(-0.24f, -0.28f), p(0, 0), p(0.26f, 0.26f), p(0, 0.5f),
                      p(-0.26f, 0.28f)}),
               h * 0.13f);
        break;
    default:
        s.line({p(-0.46f, -0.5f), p(-0.22f, 0.5f)}, thick);
        s.line({p(-0.22f, 0.5f), p(0, -0.35f)}, thin);
        s.line({p(0, -0.35f), p(0.22f, 0.5f)}, thick);
        s.line({p(0.22f, 0.5f), p(0.46f, -0.5f)}, thin);
        foot(-0.46f, -0.5f), foot(0.46f, -0.5f);
    }
}

Model::Picture compass(float scale, bool parchment, std::uint32_t color, int variant) {
    Sheet s(118, 124, 31 + static_cast<std::uint32_t>(variant));
    const Spot c{59, 64};
    if (variant == 0) { // sixteen points in a ring
        s.shape(circle(c, 34), kPaper, false, 0.9f);
        for (int i = 0; i < 32; i += 2) {
            const float from = (static_cast<float>(i) - 0.5f) * kPi / 16, to = from + kPi / 16;
            Path p = arc(c, 34, from, to, 4);
            const Path in = arc(c, 31, to, from, 4);
            p.insert(p.end(), in.begin(), in.end());
            s.fill(p, kInk);
        }
        s.shape(circle(c, 31), 0xdfc998, false, 0.6f);
        s.line(arc(c, 20, 0, 2 * kPi, 48), 0.5f);
        for (int i = 0; i < 8; ++i)
            starPoint(s, c, (static_cast<float>(i) + 0.5f) * kPi / 4, 24, 7, 0.32f, kInk, false);
        for (int i = 0; i < 4; ++i)
            starPoint(s, c, (static_cast<float>(i) + 0.5f) * kPi / 2, 33, 8.5f, 0.48f, 0xb08a45, false);
        for (int i = 0; i < 4; ++i)
            starPoint(s, c, static_cast<float>(i) * kPi / 2, i ? 45.0f : 49.0f, 11, kPi / 4, color, true);
        s.shape(circle(c, 3.6f, 24), 0xc9a24f, false, 0.7f);
        letter(s, 'N', {c.x, c.y - 55}, 9);
        letter(s, 'E', {c.x + 51, c.y}, 7);
        letter(s, 'S', {c.x, c.y + 52}, 7);
        letter(s, 'W', {c.x - 52, c.y}, 7);
    } else {                           // a sun, and an arrow to the north
        for (int i = 0; i < 16; ++i) { // rays, straight and wavy in turn
            const float a = static_cast<float>(i) * kPi / 8;
            if (i % 4 == 0) continue;
            Path left, right;
            const float reach = i % 2 ? 26.0f : 33.0f;
            for (int k = 0; k <= 10; ++k) {
                const float t = static_cast<float>(k) / 10, r = 11 + (reach - 11) * t,
                            sway = i % 2 ? 0.0f : 1.7f * std::sin(t * 2 * kPi), w = 2.4f * (1 - t);
                left.push_back(around(c, r, a + (sway - w) / r));
                right.push_back(around(c, r, a + (sway + w) / r));
            }
            left.insert(left.end(), right.rbegin(), right.rend());
            s.shape(left, i % 2 ? 0xc99a3e : 0xe0b95c, false, 0.6f);
        }
        for (int i = 1; i < 4; ++i) starPoint(s, c, static_cast<float>(i) * kPi / 2, 41, 11, 0.42f, color, true);
        starPoint(s, c, 0, 47, 11, 0.46f, color, true);
        s.shape(circle(c, 12.5f), kPaper, false, 0.9f);
        s.line(arc(c, 10.6f, 0, 2 * kPi, 40), 0.45f);
        for (int i = 0; i < 8; ++i)
            starPoint(s, c, static_cast<float>(i) * kPi / 4, i % 2 ? 6.5f : 9.6f, 2.8f, 0.4f, color, true);
        letter(s, 'N', {c.x, c.y - 54}, 9.5f);
    }
    return s.draw(scale, parchment);
}

constexpr float kBannerWide = 170, kBand = 22;
float bannerTop(int variant, float x) { // the ribbon's upper edge
    const float u = (x - kBannerWide / 2) / 60;
    if (variant == 0) return 10.0f;
    if (variant == 1) return 6 + 13 * u * u * (1 - 0.18f * u * u);
    return 13 + 5 * std::sin(u * kPi);
}

Model::Picture banner(float scale, bool parchment, std::uint32_t color, int variant) {
    constexpr float kWide = kBannerWide;
    Sheet s(kWide, 52, 41 + static_cast<std::uint32_t>(variant));
    const auto top = [&](float x) { return bannerTop(variant, x); };
    const auto band = [&](float from, float to, float down, bool cut) { // `cut`: its far end is a swallow's tail
        Path up, low;
        for (int i = 0; i <= 24; ++i) {
            const float x = from + (to - from) * static_cast<float>(i) / 24;
            up.push_back({x, top(x) + down});
            low.push_back({x, top(x) + down + kBand});
        }
        if (cut) up.insert(up.begin(), {from + (to > from ? 8.0f : -8.0f), top(from) + down + kBand / 2});
        up.insert(up.end(), low.rbegin(), low.rend());
        return up;
    };
    const float left = 32, right = kWide - 32;
    for (const float side : {-1.0f, 1.0f}) {
        const float inner = side < 0 ? left + 13 : right - 13, outer = side < 0 ? 5 : kWide - 5,
                    edge = side < 0 ? left : right;
        s.shape(band(outer, inner, 8, true), color, true, 0.9f, [=](float x, float) { // darker towards the fold
            return 0.84f - 0.22f * ease(24, 0, std::fabs(x - inner));
        });
        for (int i = 0; i < 4; ++i) {
            const float x = edge + side * (2.0f + 2.6f * static_cast<float>(i)), y = top(x) + 8 + kBand;
            s.line({{x, y - 0.6f}, {x + side * 0.6f, y - 9 + 2 * static_cast<float>(i)}}, 0.5f, 0.8f);
        }
        // Where it folds back under the front.
        s.shape({{edge, top(edge) + kBand}, {inner, top(inner) + kBand}, {inner, top(inner) + kBand + 8}}, color, true,
                0.8f, [](float, float) { return 0.42f; });
    }
    s.shape(band(left, right, 0, false), color, true, 1.0f, [=](float x, float y) {
        const float t = (y - top(x)) / kBand;
        return 1.14f - 0.2f * t - 0.16f * ease(18, 0, std::min(x - left, right - x));
    });
    for (const float y : {2.2f, kBand - 2.2f}) {
        Path l;
        for (float x = left + 2.5f; x <= right - 2; x += 3) l.push_back({x, top(x) + y});
        s.line(l, 0.5f, 0, 0.75f);
    }
    for (int i = 0; i < 5; ++i) // short strokes at its ends
        for (const float side : {-1.0f, 1.0f}) {
            const float x = (side < 0 ? left : right) - side * (1.6f + 0.2f * static_cast<float>(i)),
                        y = top(x) + 4.5f + 3.2f * static_cast<float>(i);
            s.line({{x, y}, {x - side * (6 - 2.2f * std::fabs(static_cast<float>(i) - 2)), y + 0.4f}}, 0.45f, 0.8f);
        }
    return s.draw(scale, parchment);
}

// A roll of paper lying from one end to the other, its spiral showing at both ends.
void rolled(Sheet& s, Spot a, Spot b, float r, std::uint32_t color) {
    const float dx = b.x - a.x, dy = b.y - a.y, len = std::hypot(dx, dy), ux = dx / len, uy = dy / len;
    const auto at = [&](float along, float off) {
        return Spot{a.x + ux * along - uy * off, a.y + uy * along + ux * off};
    };
    Path p;
    for (int i = 0; i <= 10; ++i) {
        const float t = kPi * static_cast<float>(i) / 10;
        p.push_back(at(-r * 0.42f * std::sin(t), -r * std::cos(t)));
    }
    for (int i = 0; i <= 10; ++i) {
        const float t = kPi * static_cast<float>(i) / 10;
        p.push_back(at(len + r * 0.42f * std::sin(t), r * std::cos(t)));
    }
    s.shape(p, color, true, 0.95f, [=](float x, float y) {
        const float off = (-(x - a.x) * uy + (y - a.y) * ux) / r; // across it
        return 1.0f - 0.32f * off * off - 0.10f * off * (std::fabs(ux) > 0.5f ? 1.0f : -1.0f);
    });
    for (const float end : {0.0f, len}) {
        Path in;
        for (int i = 0; i <= 26; ++i) {
            const float t = static_cast<float>(i) / 26, turn = t * 4.2f * kPi, q = r * (1 - 0.86f * t);
            in.push_back(at(end + q * 0.42f * std::sin(turn), -q * std::cos(turn)));
        }
        s.line(in, 0.6f, 0.3f);
    }
}

Model::Picture scroll(float scale, bool parchment, std::uint32_t color, int variant) {
    const bool upright = variant == 1;
    const float w = upright ? 104.0f : 156.0f, h = upright ? 132.0f : 92.0f;
    Sheet s(w, h, 51 + static_cast<std::uint32_t>(variant));
    const auto stain = [=](float x, float y) { // browner at its edges
        const float edge = std::min(std::min(x, w - x), std::min(y, h - y));
        return 1.04f - 0.2f * ease(22, 7, edge + 7 * paint::fbm(95, x / 6, y / 6));
    };
    if (variant == 2) { // a torn sheet
        Path p;
        const auto side = [&](Spot a, Spot b) {
            const float len = std::hypot(b.x - a.x, b.y - a.y), nx = (b.y - a.y) / len, ny = -(b.x - a.x) / len;
            const int n = static_cast<int>(len / 2.2f);
            for (int i = 0; i < n; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(n);
                const float x = a.x + (b.x - a.x) * t, y = a.y + (b.y - a.y) * t;
                const float in = 6 * paint::fbm(96, x / 9, y / 9) + 1.8f * paint::noise(97, x / 1.5f, y / 1.5f) - 3;
                const float at = in * ease(0, 0.05f, std::min(t, 1 - t));
                p.push_back({x - nx * at, y - ny * at});
            }
        };
        side({8, 9}, {w - 8, 7}), side({w - 8, 7}, {w - 9, h - 8}), side({w - 9, h - 8}, {8, h - 7}),
            side({8, h - 7}, {8, 9});
        s.shape(p, color, true, 0.95f, stain);
        for (int i = 0; i < 5; ++i) { // creases and tears
            const float x = 22 + 27 * static_cast<float>(i) + 8 * paint::noise(98, static_cast<float>(i) * 3.3f, 1);
            const bool up = i % 2;
            const float y = up ? 10.0f : h - 10, way = up ? 1.0f : -1.0f;
            s.line({{x, y}, {x + 1.6f, y + 4 * way}, {x + 0.7f, y + 8 * way}}, 0.55f, 0.85f);
        }
    } else {
        const float roll = 7, in = 13;
        Path p;
        const auto edge = [&](float t) { return 1.3f * std::sin(t * 9) + 1.2f * std::sin(t * 23 + 1); };
        for (int i = 0; i <= 30; ++i) {
            const float t = static_cast<float>(i) / 30;
            p.push_back(upright ? Spot{12 + edge(t), in + (h - 2 * in) * t}
                                : Spot{in + (w - 2 * in) * t, 11 + edge(t)});
        }
        for (int i = 30; i >= 0; --i) {
            const float t = static_cast<float>(i) / 30;
            p.push_back(upright ? Spot{w - 12 + edge(t + 2), in + (h - 2 * in) * t}
                                : Spot{in + (w - 2 * in) * t, h - 11 + edge(t + 2)});
        }
        s.shape(p, color, true, 0.9f, [=](float x, float y) { // darker where it goes into the rolls
            const float to = upright ? std::min(y - in, h - in - y) : std::min(x - in, w - in - x);
            return stain(x, y) * (1 - 0.2f * ease(13, 5, to));
        });
        if (upright) {
            rolled(s, {8, in}, {w - 8, in}, roll, color);
            rolled(s, {8, h - in}, {w - 8, h - in}, roll, color);
        } else {
            rolled(s, {in, 7}, {in, h - 7}, roll, color);
            rolled(s, {w - in, 7}, {w - in, h - 7}, roll, color);
        }
        for (const float side : {0.0f, 1.0f}) // a few strokes beside the rolls
            for (int i = 0; i < 7; ++i) {
                const float t = 0.12f + 0.12f * static_cast<float>(i) +
                                0.05f * paint::noise(99, static_cast<float>(i) * 2.7f, side),
                            len = 3 + 5 * paint::noise(100, static_cast<float>(i) * 3.1f, side);
                const float from = in + roll + 0.4f, way = side > 0 ? -1.0f : 1.0f;
                if (upright) {
                    const float y = side > 0 ? h - from : from;
                    s.line({{w * t, y}, {w * t, y + way * len}}, 0.45f, 0.85f);
                } else {
                    const float x = side > 0 ? w - from : from;
                    s.line({{x, h * t}, {x + way * len, h * t}}, 0.45f, 0.85f);
                }
            }
    }
    return s.draw(scale, parchment);
}

Model::Picture sampleBar(float scale, bool parchment, std::uint32_t color, int variant) {
    return scaleBar(120, 4, color, variant).draw(scale, parchment);
}

Path square(float x0, float y0, float x1, float y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }

} // namespace

float bannerMiddle(int variant, float x) { return bannerTop(variant, x) + kBand / 2; }

Paper scrollPaper(int variant) { return variant == 1 ? Paper{72, 88} : Paper{104, 60}; }

ScaleBar scaleBarFor(double unitsPerPixel, double room) {
    const double most = unitsPerPixel * room;
    if (!(most > 0) || !std::isfinite(most)) return {};
    ScaleBar best;
    const double ten = std::pow(10.0, std::floor(std::log10(most)) - 1);
    for (const double size : {1.0, 10.0, 100.0})
        for (const double step : {1.0, 2.0, 2.5, 5.0})
            for (const int parts : {4, 5, 3}) {
                const double each = ten * size * step, all = each * parts;
                if (all <= most * (1 + 1e-9) && all > best.each * best.parts * (1 + 1e-9))
                    best = {each, parts, all / unitsPerPixel};
            }
    return best;
}

Sheet scaleBar(float length, int parts, std::uint32_t color, int style) {
    constexpr float kSide = 6, kTop = 9;
    const float each = length / static_cast<float>(parts);
    Sheet s(length + 2 * kSide, 24, 61 + static_cast<std::uint32_t>(style));
    const float end = kSide + length;
    if (style == 0) { // two rows, light and dark in turn; the first part in finer steps
        constexpr float kRow = 3.6f;
        s.fill(square(kSide, kTop, end, kTop + 2 * kRow), kPaper);
        const auto dark = [&](float from, float to, int n) {
            const float y = kTop + (n % 2 ? kRow : 0);
            s.fill(square(from, y, to, y + kRow), color, true);
        };
        for (int i = 0; i < 4; ++i)
            dark(kSide + each * static_cast<float>(i) / 4, kSide + each * static_cast<float>(i + 1) / 4, i);
        for (int i = 1; i < parts; ++i)
            dark(kSide + each * static_cast<float>(i), kSide + each * static_cast<float>(i + 1), i + 1);
        s.line({{kSide, kTop + kRow}, {end, kTop + kRow}}, 0.45f);
        s.line({{kSide, kTop}, {end, kTop}, {end, kTop + 2 * kRow}, {kSide, kTop + 2 * kRow}, {kSide, kTop}}, 0.85f);
        for (int i = 0; i <= parts; ++i) {
            const float x = kSide + each * static_cast<float>(i);
            s.line({{x, kTop - 2.6f}, {x, kTop + 2 * kRow}}, 0.7f);
        }
        return s;
    }
    // A staff with a point at each end.
    s.shape(square(kSide, kTop + 2.6f, end, kTop + 5), color, true, 0.75f);
    for (int i = 0; i <= parts; ++i) {
        const float x = kSide + each * static_cast<float>(i);
        const bool tip = i == 0 || i == parts;
        if (tip)
            s.shape({{x, kTop - 2}, {x + 2.8f, kTop + 3.8f}, {x, kTop + 9.6f}, {x - 2.8f, kTop + 3.8f}}, kPaper, false,
                    0.75f);
        else
            s.shape(circle({x, kTop + 3.8f}, 2.3f, 20), kPaper, false, 0.7f);
        if (i < parts) s.line({{x + each / 2, kTop + 0.8f}, {x + each / 2, kTop + 6.8f}}, 0.6f);
    }
    return s;
}

Sheet listPanel(float wide, float tall) {
    Sheet s(wide, tall, 83);
    s.fill(square(1, 1, wide - 1, tall - 1), kPaper, false, [=](float x, float y) { // darker towards its edges
        const float d = std::min(std::min(x, wide - x), std::min(y, tall - y));
        return 1.03f - 0.13f * std::exp(-d / 5);
    });
    const auto frame = [&](float d, float width) {
        s.line({{d, d}, {wide - d, d}, {wide - d, tall - d}, {d, tall - d}, {d, d}}, width);
    };
    frame(1.4f, 1.2f), frame(4, 0.5f);
    for (const float x : {4.0f, wide - 4})
        for (const float y : {4.0f, tall - 4})
            s.shape({{x, y - 2}, {x + 2, y}, {x, y + 2}, {x - 2, y}}, 0x7a2e20, true, 0.5f);
    return s;
}

Sheet mapBorder(float wide, float tall, std::uint32_t color, int style) {
    Sheet s(wide, tall, 71 + static_cast<std::uint32_t>(style));
    constexpr float kOut = 1, kIn = kBorderWide;
    const auto frame = [&](float d, float width, float strong = 1) {
        s.line({{d, d}, {wide - d, d}, {wide - d, tall - d}, {d, tall - d}, {d, d}}, width, 0, strong);
    };
    const auto bands = [&](float from, float to, std::uint32_t paint, bool main) {
        for (const Path& p : {square(from, from, wide - from, to), square(from, tall - to, wide - from, tall - from),
                              square(from, from, to, tall - from), square(wide - to, from, wide - from, tall - from)})
            s.fill(p, paint, main);
    };
    bands(-3, style == 2 ? 2.5f : kOut + 0.5f, kInk, false); // nothing of the map shows outside
    const Spot corners[] = {{0, 0}, {wide, 0}, {wide, tall}, {0, tall}};
    // Along a side, from corner to corner: `d` inwards.
    const auto side = [&](int n, float along, float d) {
        switch (n) {
        case 0: return Spot{along, d};
        case 1: return Spot{wide - d, along};
        case 2: return Spot{along, tall - d};
        default: return Spot{d, along};
        }
    };
    const auto lengthOf = [&](int n) { return n % 2 ? tall : wide; };
    if (style == 0) { // light and dark in turn, as on old charts
        bands(kOut, kIn, kPaper, false);
        for (int n = 0; n < 4; ++n) {
            const float from = kIn + 1.5f, room = lengthOf(n) - 2 * from;
            const int count = 2 * std::max(1, static_cast<int>(std::lround(room / 28))) + 1; // the same at both ends
            for (int i = 0; i < count; i += 2) {
                const float a = from + room * static_cast<float>(i) / static_cast<float>(count),
                            b = from + room * static_cast<float>(i + 1) / static_cast<float>(count);
                s.fill({side(n, a, 2.7f), side(n, b, 2.7f), side(n, b, kIn - 1.7f), side(n, a, kIn - 1.7f)}, color,
                       true);
            }
        }
        frame(kOut, 1.1f), frame(2.7f, 0.5f), frame(kIn - 1.7f, 0.5f), frame(kIn, 0.8f);
        for (const Spot& c : corners) {
            const float x = c.x > 0 ? wide - kOut - 7.5f : kOut, y = c.y > 0 ? tall - kOut - 7.5f : kOut;
            s.shape(square(x, y, x + 7.5f, y + 7.5f), kPaper, false, 0.9f);
            for (int i = 0; i < 4; ++i)
                starPoint(s, {x + 3.75f, y + 3.75f}, static_cast<float>(i) * kPi / 2, 3.3f, 1.1f, 0.785f, color, true);
        }
    } else if (style == 1) { // a band between lines, curls in the corners
        bands(kOut, 4.2f, color, true);
        frame(kOut, 1.1f), frame(4.2f, 0.8f), frame(6, 0.45f);
        for (const Spot& c : corners) {
            const float sx = c.x > 0 ? -1.0f : 1.0f, sy = c.y > 0 ? -1.0f : 1.0f;
            const auto at = [&](float x, float y) { return Spot{c.x + sx * x, c.y + sy * y}; };
            for (const bool turned : {false, true}) {
                const auto q = [&](float x, float y) { return turned ? at(y, x) : at(x, y); };
                Path p{q(9, 9), q(15, 8), q(23, 8.6f), q(29, 11.5f)};
                for (int i = 1; i <= 14; ++i) { // winds in
                    const float t = static_cast<float>(i) / 14, a = -0.9f + t * 7.2f, r = 4.4f * (1 - 0.82f * t);
                    p.push_back(q(26.5f + r * std::cos(a), 14.8f + r * std::sin(a)));
                }
                s.line(curve(p, 4), 1.1f, 0.6f);
                Path small{q(17, 8.2f)};
                for (int i = 0; i <= 9; ++i) {
                    const float t = static_cast<float>(i) / 9, a = -1.2f + t * 5.6f, r = 2.9f * (1 - 0.8f * t);
                    small.push_back(q(16.8f + r * std::cos(a), 12.6f + r * std::sin(a)));
                }
                s.line(curve(small, 4), 0.8f, 0.6f);
            }
            s.shape({at(9, 5), at(13, 9), at(9, 13), at(5, 9)}, kPaper, false, 0.8f);
            s.shape({at(9, 7.2f), at(10.8f, 9), at(9, 10.8f), at(7.2f, 9)}, color, true, 0.5f);
        }
    } else { // a ship's rope, knotted at the corners
        constexpr float kMid = 4, kHalf = 2.4f;
        const auto round = [=](float x, float y) {
            const float d = std::min(std::min(x, wide - x), std::min(y, tall - y)), t = (d - kMid) / kHalf;
            return 1.08f - 0.34f * t * t;
        };
        for (int n = 0; n < 4; ++n) {
            const float room = lengthOf(n) - 2 * kMid;
            s.fill({side(n, kMid, kMid - kHalf), side(n, kMid + room, kMid - kHalf), side(n, kMid + room, kMid + kHalf),
                    side(n, kMid, kMid + kHalf)},
                   color, true, round);
            for (const float d : {kMid - kHalf, kMid + kHalf})
                s.line({side(n, kMid, d), side(n, kMid + room, d)}, 0.9f);
            const int count = static_cast<int>(room / 3.4f);
            for (int i = 0; i < count; ++i) {
                const float a = kMid + room * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
                s.line(curve({side(n, a - 2, kMid + kHalf), side(n, a - 0.9f, kMid + 0.9f),
                              side(n, a + 0.9f, kMid - 0.9f), side(n, a + 2, kMid - kHalf)},
                             4),
                       0.65f);
            }
        }
        for (const Spot& c : corners) {
            const Spot k{c.x > 0 ? wide - 7 : 7, c.y > 0 ? tall - 7 : 7};
            const auto ring = [&](float r) {
                s.fill(circle(k, r), color, true, [=](float x, float y) {
                    const float t = (std::hypot(x - k.x, y - k.y) - r + 1.5f) / 1.5f;
                    return 1.06f - 0.3f * std::min(1.0f, t * t);
                });
                s.line(arc(k, r, 0, 2 * kPi, 40), 0.85f);
                const int count = static_cast<int>(r * 2.6f);
                for (int i = 0; i < count; ++i) {
                    const float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(count);
                    s.line({around(k, r, a + 0.9f / r), around(k, r - 3, a - 0.9f / r)}, 0.55f);
                }
            };
            ring(5.8f), ring(2.9f);
        }
    }
    return s;
}

const std::vector<Stamp>& decoration() {
    static const std::vector<Stamp> all = {
        {"compass", "Compass rose", 2, 0x833e33, nullptr, {}, compass},
        {"banner", "Title banner", 3, 0x8b3f35, nullptr, {}, banner},
        {"scroll", "Scroll", 3, 0xc1b391, nullptr, {}, scroll},
        {"scalebar", "Scale bar", 2, 0x3e2f25, nullptr, {}, sampleBar},
    };
    return all;
}

} // namespace dnd::stamps
