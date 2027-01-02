#include "core/map_labels.h"

#include "core/config.h"
#include "core/stamp_decoration.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

// stb's own copy for the core library, as in world_map_file.cpp.
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wuseless-cast"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#endif
#include <imstb_truetype.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace dnd {

namespace {

constexpr double kPi = 3.14159265358979;
constexpr double kEm = 100;               // a letter's size, in its picture's units
constexpr int kRoom = kWidestOutline + 3; // around a letter, for its outline
constexpr double kHigh = 0.34;            // the middle of the letters over the line they stand on, in their size
constexpr double kBarText = 8.5;          // a scale bar's numbers
constexpr double kLine = 1.02;            // from one line to the next

struct Font {
    std::string bytes;
    stbtt_fontinfo info{};
    double unit = 0; // font units to a letter's size
    bool good = false;
};

const Font& fontOf(const std::string& id) {
    static std::mutex mutex;
    static std::map<std::string, std::unique_ptr<Font>> loaded;
    const std::lock_guard lock(mutex);
    auto& f = loaded[id];
    if (f) return *f;
    f = std::make_unique<Font>();
    const MapFont* found = &mapFonts().front();
    for (const MapFont& m : mapFonts())
        if (id == m.id) found = &m;
    if (auto bytes = readFile(assetPath(std::string("fonts/") + found->file))) f->bytes = std::move(*bytes);
    const auto* data = reinterpret_cast<const unsigned char*>(f->bytes.data());
    if (f->bytes.size() > 100 && stbtt_InitFont(&f->info, data, stbtt_GetFontOffsetForIndex(data, 0))) {
        f->unit = static_cast<double>(stbtt_ScaleForMappingEmToPixels(&f->info, 1));
        f->good = true;
    }
    return *f;
}

std::vector<int> lettersOf(const std::string& utf8) {
    std::vector<int> out;
    for (std::size_t i = 0; i < utf8.size();) {
        const auto byte = [&](std::size_t n) { return static_cast<unsigned char>(utf8[n]); };
        const unsigned char c = byte(i);
        const std::size_t more = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : 0;
        int code = more == 0 ? c : c & (0x3f >> more);
        for (std::size_t n = 1; n <= more && i + n < utf8.size(); ++n) code = code << 6 | (byte(i + n) & 0x3f);
        i += more + 1;
        if (code >= 32) out.push_back(code);
    }
    return out;
}

std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> out(1);
    for (const char c : text)
        if (c == '\n')
            out.emplace_back();
        else
            out.back() += c;
    while (out.size() > 1 && trim(out.back()).empty()) out.pop_back();
    return out;
}

// A line set in a font: where the middle of each letter's picture is from the start, in the letters' size.
struct Set {
    struct One {
        int code, glyph;
        double mid, up; // up: over the line they stand on
        double wide, tall;
    };
    std::vector<One> letters;
    double wide = 0;
    int gaps = 0; // where spacing goes
};
struct Bounds {
    int x0, y0, x1, y1; // in hundredths of its size
};
Bounds boundsOf(const Font& f, int glyph) {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!stbtt_GetGlyphBox(&f.info, glyph, &x0, &y0, &x1, &y1)) return {0, 0, 0, 0};
    const double k = f.unit * kEm;
    return {static_cast<int>(std::floor(x0 * k)) - kRoom, static_cast<int>(std::floor(y0 * k)) - kRoom,
            static_cast<int>(std::ceil(x1 * k)) + kRoom, static_cast<int>(std::ceil(y1 * k)) + kRoom};
}

Set setLine(const std::string& font, const std::string& text, double spacing) {
    Set out;
    const Font& f = fontOf(font);
    if (!f.good) return out;
    int last = -1;
    for (const int code : lettersOf(text)) {
        const int glyph = stbtt_FindGlyphIndex(&f.info, code);
        if (glyph == 0) continue; // not in this font
        if (last >= 0) {
            out.wide += stbtt_GetGlyphKernAdvance(&f.info, last, glyph) * f.unit + spacing;
            ++out.gaps;
        }
        int advance = 0, side = 0;
        stbtt_GetGlyphHMetrics(&f.info, glyph, &advance, &side);
        const Bounds b = boundsOf(f, glyph);
        if (b.x1 > b.x0)
            out.letters.push_back({code, glyph, out.wide + (b.x0 + b.x1) / 2.0 / kEm, (b.y0 + b.y1) / 2.0 / kEm,
                                   static_cast<double>(b.x1 - b.x0), static_cast<double>(b.y1 - b.y0)});
        out.wide += advance * f.unit;
        last = glyph;
    }
    return out;
}

struct On { // a place on a line: where, and which way the line goes there
    double x, y, turn;
};
On along(double at, double wide, double bend) { // 0 is the line's middle
    if (std::fabs(bend) < 1e-4) return {at, 0, 0};
    const double r = wide / bend, a = at / r;
    return {r * std::sin(a), r * (1 - std::cos(a)), a};
}

// Letters of one line. `place` tells for how far along (from the middle) and how far up a letter's middle is.
template <class Place>
void addLetters(std::vector<Letter>& out, const Set& line, const std::string& font, double size, int outline,
                std::uint32_t color, const Place& place) {
    for (const Set::One& l : line.letters) {
        const On p = place((l.mid - line.wide / 2) * size, l.up * size);
        Letter n;
        n.at.id = std::string(kLetter) + font + ":" + std::to_string(l.code);
        n.at.variant = outline;
        n.at.x = p.x, n.at.y = p.y, n.at.turn = p.turn;
        n.at.size = size / kEm;
        n.at.wide = l.wide, n.at.tall = l.tall;
        n.color = color;
        out.push_back(std::move(n));
    }
}

struct Lines {
    std::vector<Set> sets;
    double wide = 0;
};
Lines setLabel(const MapLabel& l) {
    Lines out;
    for (const std::string& line : linesOf(l.text)) {
        out.sets.push_back(setLine(l.font, line, l.spacing));
        out.wide = std::max(out.wide, out.sets.back().wide);
    }
    return out;
}

// The arc of its longest line.
double arcOf(const MapLabel& l, const Lines& lines) { return std::max(lines.wide, 0.3) * l.size; }

// How far the arc's ends are apart and its middle stands out, for an arc 1 long.
double chordOf(double bend) { return std::fabs(bend) < 1e-4 ? 1 : 2 * std::sin(std::fabs(bend) / 2) / std::fabs(bend); }
double riseOf(double bend) { return std::fabs(bend) < 1e-4 ? bend / 8 : (1 - std::cos(bend / 2)) / bend; }

bool samePlace(const MapPlace& a, const MapPlace& b) {
    return a.note.empty() && b.note.empty() ? a.name == b.name : a.note == b.note;
}

// Wrapped to a width, at the spaces.
std::vector<Set> wrapped(const std::string& font, const std::string& text, double wide) {
    std::vector<Set> out;
    for (const std::string& line : linesOf(text)) {
        std::string now;
        for (std::size_t at = 0; at < line.size();) {
            const std::size_t end = std::min(line.size(), line.find(' ', at));
            const std::string word = line.substr(at, end - at);
            std::string longer = now;
            if (!now.empty()) longer += ' ';
            longer += word;
            if (!now.empty() && setLine(font, longer, 0).wide > wide) {
                out.push_back(setLine(font, now, 0));
                now = word;
            } else
                now = std::move(longer);
            at = end + 1;
        }
        out.push_back(setLine(font, now, 0));
    }
    return out;
}

std::string shortNumber(double v) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.10g", std::round(v * 1e6) / 1e6);
    return text;
}

} // namespace

const std::vector<MapFont>& mapFonts() {
    static const std::vector<MapFont> all = {
        {"fell-caps", "IM Fell small capitals", "maps/IMFeENsc28P.ttf"},
        {"fell-italic", "IM Fell italic", "maps/IMFeENit28P.ttf"},
        {"cinzel", "Cinzel", "Cinzel.ttf"},
        {"cinzel-decorative", "Cinzel Decorative", "maps/CinzelDecorative-Bold.ttf"},
        {"metamorphous", "Metamorphous", "maps/Metamorphous-Regular.ttf"},
        {"uncial", "Uncial Antiqua", "maps/UncialAntiqua-Regular.ttf"},
        {"medieval-sharp", "MedievalSharp", "maps/MedievalSharp.ttf"},
        {"almendra", "Almendra", "maps/Almendra-Bold.ttf"},
        {"pirata", "Pirata One", "maps/PirataOne-Regular.ttf"},
        {"fondamento", "Fondamento", "maps/Fondamento-Regular.ttf"},
        {"macondo", "Macondo", "maps/Macondo-Regular.ttf"},
        {"trade-winds", "Trade Winds", "maps/TradeWinds-Regular.ttf"}};
    return all;
}

const std::vector<LabelStyle>& labelStyles() {
    static const std::vector<LabelStyle> all = {
        {"region", "Region", "fell-caps", 88, 0.3, 0xfaf0d7, 0x2d2014, 0x4a2a1a, 0xf0e2c0},
        {"city", "City", "fell-caps", 50, 0.02, 0xfaf0d7, 0x2d2014, 0x3a2216, 0xf0e2c0},
        {"town", "Town", "fell-caps", 36, 0.02, 0xfaf0d7, 0x2d2014, 0x3a2216, 0xf0e2c0},
        {"sea", "Sea", "fell-italic", 84, 0.14, 0xe2f0f4, 0x173a50, 0x365260, 0xdad8c0},
        {"river", "River", "fell-italic", 32, 0.06, 0xdcf0f8, 0x173a50, 0x365260, 0xf0e2c0},
        {"mountains", "Mountains", "fell-caps", 52, 0.22, 0xf0e6d6, 0x3a322c, 0x55463c, 0xf0e2c0},
        {"title", "Title", "cinzel-decorative", 150, 0.03, 0xf6e2ae, 0x3a1e12, 0x7a2e20, 0xf0e2c0}};
    return all;
}

const LabelStyle& labelStyle(const std::string& id) {
    for (const LabelStyle& s : labelStyles())
        if (id == s.id) return s;
    return labelStyles().front();
}

bool MapLabel::operator==(const MapLabel& o) const {
    return text == o.text && style == o.style && font == o.font && x == o.x && y == o.y && size == o.size &&
           spacing == o.spacing && bend == o.bend && turn == o.turn && color == o.color && outline == o.outline &&
           outlineWide == o.outlineWide && glow == o.glow && note == o.note && city == o.city;
}

MapLabel newLabel(const std::string& style) {
    const LabelStyle& s = labelStyle(style);
    MapLabel l;
    l.style = s.id;
    l.font = s.font;
    l.size = s.size;
    l.spacing = s.spacing;
    l.glow = true;
    return l;
}

std::uint32_t labelColor(const MapLabel& l, PaintLook look) {
    const LabelStyle& s = labelStyle(l.style);
    return l.color.value_or(look == PaintLook::Ink ? s.inkColor : s.color);
}
std::uint32_t labelOutline(const MapLabel& l, PaintLook look) {
    const LabelStyle& s = labelStyle(l.style);
    return l.outline.value_or(look == PaintLook::Ink ? s.inkOutline : s.outline);
}

std::vector<Letter> labelLetters(const MapLabel& l, PaintLook look) {
    const Lines lines = setLabel(l);
    const double arc = arcOf(l, lines), c = std::cos(l.turn), n = std::sin(l.turn);
    std::vector<Letter> out;
    for (const bool letters : {false, true}) {
        if (!letters && l.outlineWide <= 0) continue;
        for (std::size_t i = 0; i < lines.sets.size(); ++i) {
            const double low =
                (static_cast<double>(i) - static_cast<double>(lines.sets.size() - 1) / 2) * kLine * l.size;
            addLetters(out, lines.sets[i], l.font, l.size,
                       letters ? 0 : std::min(l.outlineWide, kWidestOutline) + (l.glow ? kGlow : 0),
                       letters ? labelColor(l, look) : labelOutline(l, look), [&](double at, double up) {
                           const On p = along(at, arc, l.bend);
                           const double down = low + kHigh * l.size - up;
                           const double x = p.x - down * std::sin(p.turn), y = p.y + down * std::cos(p.turn);
                           return On{l.x + x * c - y * n, l.y + x * n + y * c, l.turn + p.turn};
                       });
        }
    }
    return out;
}

bool takesText(const std::string& id) { return id == "banner" || id == "scroll"; }

std::vector<Letter> stampLetters(const MapStamp& s, PaintLook look, const MapScale& scale) {
    std::vector<Letter> out;
    const bool ink = look == PaintLook::Ink;
    // The letters stand in the stamp's drawing as it's seen, so a flipped banner still reads from left to right.
    const auto onMap = [&](const On& p) {
        MapStamp seen = s;
        seen.flip = false;
        const auto [x, y] = toMap(seen, p.x, p.y);
        return On{x, y, s.turn + p.turn};
    };
    const auto shrink = [&](std::size_t from) {
        for (std::size_t i = from; i < out.size(); ++i) out[i].at.size *= s.size;
    };
    if (s.id == "scalebar") {
        const stamps::ScaleBar bar = stamps::scaleBarFor(scale.unitsPerPixel, 120 * s.size);
        if (bar.parts <= 0) return out;
        const double each = bar.pixels / s.size / bar.parts;
        for (const bool letters : {false, true})
            for (int i = 0; i <= bar.parts; ++i) {
                std::string text = shortNumber(bar.each * i);
                const Set number = setLine("cinzel", text, 0);
                if (i == bar.parts) text += " " + scale.unit;
                const Set line = setLine("cinzel", text, 0);
                const int step = s.flip ? bar.parts - i : i;
                // The unit hangs over: the number itself stands on its mark.
                const double x = 6 + each * step + (line.wide - number.wide) / 2 * kBarText;
                addLetters(out, line, "cinzel", kBarText, letters ? 0 : 10,
                           letters ? (ink ? 0x3a2216 : 0xfaf0d7) : (ink ? 0xf0e2c0 : 0x2d2014),
                           [&](double at, double up) { return onMap({x + at, 4.8 - up, 0}); });
            }
        shrink(0);
        return out;
    }
    if (!takesText(s.id) || trim(s.text).empty()) return out;
    const std::string font = s.font.empty() ? "cinzel-decorative" : s.font;
    // Dark on a light banner, light on a dark one.
    const std::uint32_t paper = s.color;
    const double light = ((paper >> 16 & 255) * 0.3 + (paper >> 8 & 255) * 0.59 + (paper & 255) * 0.11) / 255;
    const std::uint32_t color = s.textColor.value_or(light > 0.55 || (ink && light > 0.42) ? 0x3a2216 : 0xfaf0d7);
    if (s.id == "banner") {
        std::string text = s.text;
        std::replace(text.begin(), text.end(), '\n', ' ');
        const Set line = setLine(font, text, 0.03);
        if (line.wide <= 0) return out;
        const double size = std::min(16.5, 96 / line.wide);
        const auto middle = [&](double x) { // of the band
            const double from = s.flip ? s.wide - x : x;
            return static_cast<double>(stamps::bannerMiddle(s.variant, static_cast<float>(from)));
        };
        addLetters(out, line, font, size, 0, color, [&](double at, double up) {
            const double x = s.wide / 2 + at, turn = std::atan2(middle(x + 1) - middle(x - 1), 2),
                         down = kHigh * size - up;
            return onMap({x - down * std::sin(turn), middle(x) + down * std::cos(turn), turn});
        });
    } else { // as large as fits on the paper, on as many lines as that takes
        const stamps::Paper room = stamps::scrollPaper(s.variant);
        double size = 0;
        std::vector<Set> best;
        for (double fit = 34; fit >= 3 && size == 0; fit *= 0.95) {
            auto lines = wrapped(font, s.text, static_cast<double>(room.wide) / fit);
            double wide = 0;
            for (const Set& l : lines) wide = std::max(wide, l.wide);
            if (wide * fit > static_cast<double>(room.wide) ||
                static_cast<double>(lines.size()) * kLine * fit > static_cast<double>(room.tall))
                continue;
            size = fit;
            best = std::move(lines);
        }
        for (std::size_t i = 0; i < best.size(); ++i) {
            const double y = s.tall / 2 +
                             (static_cast<double>(i) - static_cast<double>(best.size() - 1) / 2) * kLine * size +
                             kHigh * size;
            addLetters(out, best[i], font, size, 0, color,
                       [&](double at, double up) { return onMap({s.wide / 2 + at, y - up, 0}); });
        }
    }
    shrink(0);
    return out;
}

Letter discLetter(double x, double y, double radius, std::uint32_t color) {
    Letter n;
    n.at.id = std::string(kLetter) + "disc:0";
    n.at.x = x, n.at.y = y;
    n.at.size = 2 * radius / kEm;
    n.at.wide = n.at.tall = kEm + 2;
    n.color = color;
    return n;
}

LabelLine labelLine(const MapLabel& l) {
    const double arc = arcOf(l, setLabel(l)), c = std::cos(l.turn), n = std::sin(l.turn);
    const auto at = [&](double s) {
        const On p = along(s, arc, l.bend);
        return std::pair{l.x + p.x * c - p.y * n, l.y + p.x * n + p.y * c};
    };
    return {at(-arc / 2), {l.x, l.y}, at(arc / 2), arc};
}

void pullLabel(MapLabel& l, bool farEnd, double x, double y) {
    const LabelLine now = labelLine(l);
    const auto [fx, fy] = farEnd ? now.from : now.to;
    const double dx = farEnd ? x - fx : fx - x, dy = farEnd ? y - fy : fy - y, chord = std::hypot(dx, dy);
    if (chord < 1) return;
    l.turn = std::atan2(dy, dx);
    int gaps = 0; // of the longest line: that's the one that reaches from end to end
    double wide = 0;
    for (const std::string& line : linesOf(l.text))
        if (const Set s = setLine(l.font, line, l.spacing); s.wide > wide) wide = s.wide, gaps = s.gaps;
    if (gaps > 0) {
        const double wanted = chord / chordOf(l.bend) / l.size, bare = wide - gaps * l.spacing;
        l.spacing = std::clamp((wanted - bare) / gaps, kLeastSpacing, kMostSpacing);
    }
    // The other end back to where it was.
    const LabelLine after = labelLine(l);
    const auto [ax, ay] = farEnd ? after.from : after.to;
    l.x += fx - ax;
    l.y += fy - ay;
}

void bendLabel(MapLabel& l, double x, double y) {
    const LabelLine now = labelLine(l);
    const double mx = (now.from.first + now.to.first) / 2, my = (now.from.second + now.to.second) / 2;
    const double nx = std::sin(l.turn), ny = -std::cos(l.turn); // up from the line its ends are on
    const double rise = ((x - mx) * nx + (y - my) * ny) / now.long_;
    double lo = 0, hi = kMostBend;
    for (int i = 0; i < 40; ++i) {
        const double mid = (lo + hi) / 2;
        (riseOf(mid) < std::fabs(rise) ? lo : hi) = mid;
    }
    l.bend = std::fabs(rise) < 0.006 ? 0 : std::copysign(lo, rise); // straight is easy to find again
    l.x = mx + nx * riseOf(l.bend) * now.long_;
    l.y = my + ny * riseOf(l.bend) * now.long_;
}

bool labelAt(const MapLabel& l, double x, double y, double slack) {
    const auto all = labelLetters(l, PaintLook::Painted);
    return std::any_of(all.begin(), all.end(), [&](const Letter& n) {
        const auto [u, v] = toDrawing(n.at, x, y);
        const double room = kRoom - 6 - slack / n.at.size; // somewhat past the letter itself
        return u > room && v > room && u < n.at.wide - room && v < n.at.tall - room;
    });
}

StampBox labelBox(const MapLabel& l) {
    StampBox out{l.x, l.y, l.x, l.y};
    for (const Letter& n : labelLetters(l, PaintLook::Painted)) {
        const StampBox b = stampBox(n.at);
        out = {std::min(out.x0, b.x0), std::min(out.y0, b.y0), std::max(out.x1, b.x1), std::max(out.y1, b.y1)};
    }
    return out;
}

stamps::Model::Picture drawLetter(const std::string& id, int outline, int scale) {
    const bool glow = outline >= kGlow;
    if (glow) outline -= kGlow;
    stamps::Model::Picture out;
    const std::size_t from = std::string_view(kLetter).size(), colon = id.rfind(':');
    if (id.rfind(kLetter, 0) != 0 || colon < from || scale <= 0) return out;
    const std::string font = id.substr(from, colon - from);
    if (font == "disc") { // round, as wide as a letter is high, with a pixel's room
        out.w = out.h = (static_cast<int>(kEm) + 2) * scale;
        out.rgba.assign(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4, 255);
        const double mid = out.w / 2.0, r = kEm / 2 * scale;
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
                out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) *
                             4 +
                         3] =
                    static_cast<std::uint8_t>(
                        std::lround(std::clamp(r + 0.5 - std::hypot(x + 0.5 - mid, y + 0.5 - mid), 0.0, 1.0) * 255));
        return out;
    }
    const Font& f = fontOf(font);
    const int glyph = f.good ? stbtt_FindGlyphIndex(&f.info, std::atoi(id.c_str() + colon + 1)) : 0;
    if (glyph == 0) return out;
    const Bounds b = boundsOf(f, glyph);
    if (b.x1 <= b.x0) return out;
    // Twice as fine, for smooth outlines.
    const int fine = outline > 0 ? 2 : 1, k = scale * fine, w = (b.x1 - b.x0) * k, h = (b.y1 - b.y0) * k;
    const auto at = [w](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
    };
    std::vector<unsigned char> cover(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    const auto s = static_cast<float>(f.unit * kEm * k);
    int gx0 = 0, gy0 = 0, gx1 = 0, gy1 = 0;
    stbtt_GetGlyphBitmapBox(&f.info, glyph, s, s, &gx0, &gy0, &gx1, &gy1);
    const int ox = gx0 - b.x0 * k, oy = gy0 + b.y1 * k;
    if (ox < 0 || oy < 0 || ox + gx1 - gx0 > w || oy + gy1 - gy0 > h) return out;
    stbtt_MakeGlyphBitmap(&f.info, &cover[at(ox, oy)], gx1 - gx0, gy1 - gy0, w, s, s, glyph);
    std::vector<float> alpha(cover.size());
    if (outline <= 0)
        std::transform(cover.begin(), cover.end(), alpha.begin(),
                       [](unsigned char c) { return static_cast<float>(c) / 255; });
    else {
        // How far every pixel is from the letter, by columns and then along rows (Felzenszwalb and Huttenlocher).
        static constexpr float kFar = 1e12f; // static: MSVC wants it captured otherwise
        std::vector<float> far(cover.size());
        const auto pass = [](const std::vector<float>& in, std::vector<float>& result, std::vector<int>& v,
                             std::vector<float>& z, int n) {
            int q = 0;
            v[0] = 0, z[0] = -kFar, z[1] = kFar;
            const auto value = [&](int i) { return in[static_cast<std::size_t>(i)]; };
            const auto cut = [&](int a, int c) {
                return (value(a) + static_cast<float>(a) * static_cast<float>(a) - value(c) -
                        static_cast<float>(c) * static_cast<float>(c)) /
                       static_cast<float>(2 * (a - c));
            };
            for (int i = 1; i < n; ++i) {
                float t = cut(i, v[static_cast<std::size_t>(q)]);
                while (q > 0 && t <= z[static_cast<std::size_t>(q)]) t = cut(i, v[static_cast<std::size_t>(--q)]);
                ++q;
                v[static_cast<std::size_t>(q)] = i;
                z[static_cast<std::size_t>(q)] = t, z[static_cast<std::size_t>(q) + 1] = kFar;
            }
            q = 0;
            for (int i = 0; i < n; ++i) {
                while (z[static_cast<std::size_t>(q) + 1] < static_cast<float>(i)) ++q;
                const auto d = static_cast<float>(i - v[static_cast<std::size_t>(q)]);
                result[static_cast<std::size_t>(i)] = d * d + value(v[static_cast<std::size_t>(q)]);
            }
        };
        const auto most = static_cast<std::size_t>(std::max(w, h));
        std::vector<float> line(most), done(most), z(most + 1);
        std::vector<int> v(most);
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y) line[static_cast<std::size_t>(y)] = cover[at(x, y)] >= 128 ? 0 : 1e9f;
            pass(line, done, v, z, h);
            for (int y = 0; y < h; ++y) far[at(x, y)] = done[static_cast<std::size_t>(y)];
        }
        const float wide = static_cast<float>(outline * k), soft = std::max(1.0f, 1.6f * static_cast<float>(k));
        for (int y = 0; y < h; ++y) {
            std::copy_n(&far[at(0, y)], w, line.begin());
            pass(line, done, v, z, w);
            for (int x = 0; x < w; ++x) {
                const float from = std::sqrt(done[static_cast<std::size_t>(x)]);
                if (glow) { // reaches further than an outline does, and fades all the way
                    const float t =
                        std::clamp(1 - from / std::min(wide * 1.5f, static_cast<float>((kRoom - 1) * k)), 0.0f, 1.0f);
                    alpha[at(x, y)] = std::min(0.95f, 1.5f * t * std::sqrt(t));
                } else
                    alpha[at(x, y)] = std::clamp((wide - from) / soft + 0.5f, 0.0f, 1.0f);
            }
        }
    }
    out.w = w / fine, out.h = h / fine;
    out.rgba.assign(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4, 255);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            float sum = 0;
            for (int j = 0; j < fine; ++j)
                for (int i = 0; i < fine; ++i) sum += alpha[at(x * fine + i, y * fine + j)];
            out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) * 4 +
                     3] = static_cast<std::uint8_t>(std::lround(sum / static_cast<float>(fine * fine) * 255));
        }
    return out;
}

std::vector<MapPlace> labelPlaces(const std::vector<MapLabel>& labels, const std::vector<MapStamp>& all) {
    std::vector<MapPlace> out;
    for (const MapLabel& l : labels) {
        if (l.note.empty()) continue;
        MapPlace p;
        for (const char c : trim(l.text)) p.name += c == '\n' ? ' ' : c;
        if (p.name.empty()) continue;
        p.note = l.note;
        p.city = l.city;
        p.at = {l.x, l.y};
        if (l.style == "city" || l.style == "town") { // the nearest town beside the name
            const StampBox box = labelBox(l);
            double nearest = l.size * 2;
            for (const MapStamp& s : all) {
                const auto& towns = stamps::places();
                if (std::none_of(towns.begin(), towns.end(), [&](const auto& t) { return s.id == t.id; })) continue;
                const StampBox b = stampBox(s);
                const double dx = std::max({0.0, box.x0 - b.x1, b.x0 - box.x1}),
                             dy = std::max({0.0, box.y0 - b.y1, b.y0 - box.y1}), far = std::hypot(dx, dy);
                if (far < nearest) {
                    nearest = far;
                    p.at = {s.x, s.y};
                }
            }
        }
        out.push_back(std::move(p));
    }
    return out;
}

std::vector<MapPlace> regionPlaces(const std::vector<MapRegion>& regions, const std::vector<MapLabel>& labels) {
    std::vector<MapPlace> out;
    for (const MapRegion& g : regions) {
        const std::string name = trim(g.name);
        if (name.empty() || g.note.empty() ||
            std::any_of(labels.begin(), labels.end(), [&](const MapLabel& l) { return l.note == g.note; }))
            continue;
        const auto [x, y] = regionMiddle(g.points);
        out.push_back({name, {x, y}, g.note});
    }
    return out;
}

std::vector<MapPlace> stampPlaces(const std::vector<MapStamp>& all, const std::vector<MapLabel>& labels) {
    std::vector<MapPlace> out;
    for (const MapStamp& s : all) {
        if (s.note.empty() || s.building()) continue;
        const auto same = [&](const auto& o) { return o.note == s.note; };
        if (std::any_of(labels.begin(), labels.end(), same) || std::any_of(out.begin(), out.end(), same)) continue;
        MapPlace p;
        p.name = s.note;
        p.at = {s.x, s.y};
        p.note = s.note;
        p.city = s.city;
        out.push_back(std::move(p));
    }
    return out;
}

std::vector<MapPlace> mergeLabelPlaces(const std::vector<MapPlace>& now, const std::vector<MapPlace>& made,
                                       const std::vector<MapPlace>& fresh) {
    const auto in = [](const std::vector<MapPlace>& list, const MapPlace& p) {
        return std::find_if(list.begin(), list.end(), [&](const MapPlace& o) { return samePlace(o, p); });
    };
    std::vector<MapPlace> out;
    for (const MapPlace& p : now) {
        const auto was = in(made, p);
        if (was == made.end()) {
            out.push_back(p); // the user's own
            continue;
        }
        if (const auto f = in(fresh, p); f != fresh.end()) {
            out.push_back(*f);
            if (f->city == was->city) out.back().city = p.city;
            if (f->battles == was->battles) out.back().battles = p.battles;
        }
    }
    for (const MapPlace& p : fresh)
        if (in(out, p) == out.end()) out.push_back(p);
    return out;
}

} // namespace dnd
