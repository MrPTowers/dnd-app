#include "core/themes.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include <nlohmann/json.hpp>

namespace dnd {

namespace {
// Status colors shared by the dark and the light themes (Charcoal's and Light's).
ThemeDef dark(const char* id, const char* name, std::uint32_t bg, std::uint32_t surface, std::uint32_t raised,
              std::uint32_t line, std::uint32_t frame, std::uint32_t text, std::uint32_t muted, std::uint32_t accent) {
    return {id,   name,  false,  bg,       surface,  raised,   line,    frame,
            text, muted, accent, 0x5cc28a, 0xe9a640, 0xe2605a, 0x68a0e2};
}
ThemeDef light(const char* id, const char* name, std::uint32_t bg, std::uint32_t surface, std::uint32_t raised,
               std::uint32_t line, std::uint32_t frame, std::uint32_t text, std::uint32_t muted, std::uint32_t accent) {
    return {id,   name,  true,   bg,       surface,  raised,   line,    frame,
            text, muted, accent, 0x228050, 0xa86608, 0xbe382c, 0x2c6cb0};
}

ThemeDef withGradient(ThemeDef t, std::vector<std::uint32_t> stops) {
    t.gradient = std::move(stops);
    return t;
}

double channel(std::uint32_t color, int shift) {
    const double c = static_cast<double>((color >> shift) & 0xff) / 255.0;
    return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}
double luminance(std::uint32_t color) {
    return 0.2126 * channel(color, 16) + 0.7152 * channel(color, 8) + 0.0722 * channel(color, 0);
}
} // namespace

const std::vector<ThemeDef>& themes() {
    static const std::vector<ThemeDef> list = {
        // The defaults (#222).
        dark("charcoal", "Charcoal", 0x101215, 0x191c21, 0x22262d, 0x2b3038, 0x3b414b, 0xebe8e1, 0x9aa0a8, 0xdcaa48),
        light("light", "Light", 0xe4e7ec, 0xf2f4f7, 0xffffff, 0xced3db, 0xaab1bc, 0x1c2026, 0x5c646f, 0x966a12),
        {"high-contrast", "High contrast", false, 0x000000, 0x0a0a0a, 0x1c1c1c, 0xc8c8c8, 0xffffff, 0xffffff, 0xd2d2d2,
         0xffd600, 0x50e650, 0xffaa00, 0xff5050, 0x6eb4ff},
        // The #222 mock-ups and the looks from before it.
        dark("warm-dark", "Warm dark", 0x0e0c0b, 0x1a1614, 0x262019, 0x332b24, 0x4d3e2c, 0xf4ecdc, 0xad9f88, 0xe8b34b),
        dark("midnight", "Midnight", 0x0b1020, 0x121a2d, 0x1b2540, 0x243150, 0x34446a, 0xeee8da, 0x9ba5bb, 0xe0b65a),
        dark("dark-fantasy", "Dark fantasy", 0x120f0d, 0x1c1815, 0x28221d, 0x3a3129, 0x5a4c3e, 0xece2ce, 0xa89a84,
             0xc89e50),
        light("parchment", "Parchment", 0xe2d6bc, 0xf0e7d2, 0xfaf4e4, 0xd2c3a3, 0xb5a27e, 0x30241a, 0x66533f, 0x842620),
        // Flavoured dark themes.
        dark("forest", "Forest", 0x0c120e, 0x142019, 0x1c2b22, 0x263a2d, 0x35503f, 0xe6eee4, 0x98ab9b, 0x8cc56a),
        dark("crimson", "Crimson", 0x140c0d, 0x211315, 0x2d1a1d, 0x3b2226, 0x563036, 0xf1e4e2, 0xb39c9d, 0xe66e73),
        dark("arcane", "Arcane", 0x100c18, 0x1a1426, 0x241c35, 0x2f2545, 0x44365f, 0xece6f5, 0xa69eb8, 0xb48cf0),
        dark("frost", "Frost", 0x0c1418, 0x132026, 0x1b2c34, 0x233a44, 0x33525f, 0xe6f1f4, 0x96adb5, 0x7cc8e8),
        dark("ember", "Ember", 0x120d0a, 0x1d1510, 0x291d16, 0x36261c, 0x4f3726, 0xf3e6da, 0xb19d8b, 0xf08a3c),
        dark("abyss", "Abyss", 0x081214, 0x0f1d20, 0x16292d, 0x1e363b, 0x2c4d54, 0xe2f0ee, 0x92aca9, 0x3fc1a8),
        dark("shadow", "Shadow", 0x0a0a0b, 0x141416, 0x1e1e21, 0x29292d, 0x3c3c42, 0xe8e8ea, 0x9d9da5, 0xc0c4cc),
        dark("rose", "Rose", 0x130d11, 0x20151c, 0x2c1d27, 0x3a2633, 0x54384a, 0xf3e6ee, 0xb59ead, 0xe88ab8),
        dark("royal", "Royal", 0x0d0b1a, 0x16132b, 0x201b3c, 0x2a2450, 0x3d3570, 0xeeeaf6, 0xa39dbd, 0xf0c24a),
        // Flavoured light themes.
        light("sandstone", "Sandstone", 0xe9dcc4, 0xf4ead6, 0xfbf5e8, 0xd8c6a4, 0xc2ab82, 0x3a2a18, 0x6a5539, 0x9c4a18),
        light("sylvan", "Sylvan", 0xdfe7da, 0xedf2ea, 0xf9fbf7, 0xc7d3c1, 0xaebca6, 0x1f2a1c, 0x535f4c, 0x3a7529),
        light("tide", "Tide", 0xdbe5ea, 0xebf1f4, 0xf9fbfc, 0xc3d1d9, 0xa8bac4, 0x182630, 0x4c5e69, 0x1d6a8e),
        // The classic elements (#470): fire, water, earth and air, plus light and shadow ("Light" and "Shadow" are
        // already themes, so these are Holy light and Deep shadow).
        dark("fire", "Fire", 0x150a06, 0x22110a, 0x30180e, 0x412015, 0x60301d, 0xf7e6d8, 0xbe9c88, 0xff6b2c),
        dark("water", "Water", 0x08101c, 0x0e1a2c, 0x15243c, 0x1d3150, 0x2a4670, 0xe4eef8, 0x93a8c0, 0x4aa8ff),
        dark("earth", "Earth", 0x100f0a, 0x1a1a11, 0x252619, 0x313322, 0x484b32, 0xeceadb, 0xa7a68c, 0xa3b84e),
        light("air", "Air", 0xe3e9f2, 0xeff3f9, 0xfbfcfe, 0xcbd6e4, 0xaebdd0, 0x18212e, 0x4c596b, 0x3a62c4),
        light("holy-light", "Holy light", 0xefe8d4, 0xf8f3e4, 0xfffdf6, 0xe0d4b4, 0xc8b78c, 0x2a2214, 0x635540,
              0x8a6400),
        dark("deep-shadow", "Deep shadow", 0x0b0910, 0x14111c, 0x1d1928, 0x272235, 0x3a334e, 0xebe6f2, 0xa29bb4,
             0x9aa6e0),
        // Gradient accents (#471): the four elements on a dark slate, and the spectrum on a light page.
        withGradient(dark("multi-elemental", "Multi-elemental", 0x0e0d10, 0x18161b, 0x221f26, 0x2d2932, 0x433d4a,
                          0xefeaf2, 0xa9a2b0, 0xe9a23b),
                     {0xff6b2c, 0xe9a23b, 0x9fc24a, 0x4aa8ff, 0xc9d8ff}),
        withGradient(
            light("rainbow", "Rainbow", 0xeceaf0, 0xf6f4f8, 0xffffff, 0xd9d4e0, 0xbdb5c9, 0x1e1a26, 0x585066, 0x6c3fc4),
            {0xc0392b, 0xb35400, 0x8a6d00, 0x2e7d32, 0x1565c0, 0x5e35b1, 0xad1457}),
    };
    return list;
}

const ThemeDef* findTheme(const std::string& id) {
    for (const auto& t : themes())
        if (id == t.id) return &t;
    return nullptr;
}

const ThemeDef& themeOrDefault(const std::string& id) {
    const ThemeDef* t = findTheme(id);
    return t ? *t : themes().front();
}

const std::vector<FrameDef>& frames() {
    static const std::vector<FrameDef> list = {
        {"", "Chamfered"},    {"rounded", "Rounded"}, {"square", "Square"},   {"double", "Double line"},
        {"gilded", "Gilded"}, {"ornate", "Ornate"},   {"notched", "Notched"}, {"bracket", "Corner brackets"},
        {"stone", "Stone"},   {"scroll", "Scroll"},   {"runic", "Runic"},     {"minimal", "Minimal"},
    };
    return list;
}

const FrameDef* findFrame(const std::string& id) {
    for (const auto& f : frames())
        if (id == f.id) return &f;
    return nullptr;
}

std::string framesJson() {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& f : frames()) list.push_back({{"id", f.id}, {"name", f.name}});
    return list.dump();
}

const std::vector<BackgroundDef>& backgrounds() {
    // The same ids as cmake/embed_player_page.cmake's list.
    static const std::vector<BackgroundDef> list = {
        {"tavern", "Tavern"},       {"forest", "Forest"}, {"dungeon", "Dungeon"},  {"sea", "Stormy sea"},
        {"mountains", "Mountains"}, {"city", "City"},     {"peaks", "Sea of fog"}, {"inferno", "Inferno"},
        {"ruins", "Ruins"},         {"desert", "Desert"},
    };
    return list;
}

const BackgroundDef* findBackground(const std::string& id) {
    for (const auto& b : backgrounds())
        if (id == b.id) return &b;
    return nullptr;
}

std::string backgroundsJson() {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& b : backgrounds()) list.push_back({{"id", b.id}, {"name", b.name}});
    return list.dump();
}

struct EmbeddedImage {
    const char* id;
    const unsigned char* data;
    unsigned long size;
};
extern const EmbeddedImage kBackgroundImages[]; // generated (cmake/embed_player_page.cmake), ends with a null id

const unsigned char* backgroundImage(const std::string& id, unsigned long& size) {
    for (const EmbeddedImage* i = kBackgroundImages; i->id; ++i)
        if (id == i->id) {
            size = i->size;
            return i->data;
        }
    size = 0;
    return nullptr;
}

std::uint32_t mixColor(std::uint32_t a, std::uint32_t b, double t) {
    std::uint32_t out = 0;
    for (int shift = 16; shift >= 0; shift -= 8) {
        const double x = static_cast<double>((a >> shift) & 0xff), y = static_cast<double>((b >> shift) & 0xff);
        const auto v = static_cast<std::uint32_t>(std::lround(std::clamp(x + (y - x) * t, 0.0, 255.0)));
        out |= v << shift;
    }
    return out;
}

double contrastRatio(std::uint32_t a, std::uint32_t b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

std::uint32_t textOn(std::uint32_t background) {
    constexpr std::uint32_t darkText = 0x17130a, lightText = 0xfffcf4;
    return contrastRatio(background, darkText) >= contrastRatio(background, lightText) ? darkText : lightText;
}

std::string hexColor(std::uint32_t color) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%06x", static_cast<unsigned>(color & 0xffffff));
    return buf;
}

bool parseHexColor(const std::string& text, std::uint32_t& out) {
    std::string s = text;
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() != 6 || !std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; }))
        return false;
    out = static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
    return true;
}

std::string themesCss() {
    std::string css;
    for (const auto& t : themes()) {
        // Derived roles, as the page's own Charcoal and Light rules have them: a darker accent ("gold"), the sticky
        // header and the bottom bar.
        const std::uint32_t gold = mixColor(t.accent, t.bg, 0.4);
        const std::uint32_t head = t.light ? t.raised : mixColor(t.bg, t.surface, 0.4);
        const std::uint32_t barBase = t.bg;
        char bar[40];
        std::snprintf(bar, sizeof bar, "rgba(%u,%u,%u,.96)", static_cast<unsigned>((barBase >> 16) & 0xff),
                      static_cast<unsigned>((barBase >> 8) & 0xff), static_cast<unsigned>(barBase & 0xff));
        css += std::string("html[data-theme=\"") + t.id + "\"] { --bg:" + hexColor(t.bg) +
               "; --surface:" + hexColor(t.surface) + "; --raised:" + hexColor(t.raised) +
               "; --text:" + hexColor(t.text) + "; --muted:" + hexColor(t.muted) + "; --accent:" + hexColor(t.accent) +
               "; --ok:" + hexColor(t.ok) + "; --warn:" + hexColor(t.warn) + "; --bad:" + hexColor(t.bad) +
               "; --info:" + hexColor(t.info) + "; --line:" + hexColor(t.line) + "; --frame:" + hexColor(t.frame) +
               "; --gold:" + hexColor(gold) + "; --head:" + hexColor(head) +
               "; --onaccent:" + hexColor(textOn(t.accent)) + "; --bar:" + bar +
               // Gradient themes (#471): accent fills, frame edges and the healthy HP bar sweep through the stops.
               (t.gradient.empty() ? std::string()
                                   : "; --accent-grad:" + themeGradientCss(t, 90) +
                                         "; --frame-grad:" + themeGradientCss(t, 135, t.light ? 0.45 : 0.5) +
                                         "; --hp-grad:" + themeGradientCss(t, 90)) +
               "; color-scheme:" + (t.light ? "light" : "dark") + "; }\n";
        // ...and its accent fills: primary and selected buttons sweep through the stops, the text in one color.
        if (!t.gradient.empty())
            css += std::string("html[data-theme=\"") + t.id +
                   "\"] :is(button.primary, .seg button.on, .shown button.on, .mrow button.on, #sectionsBtn) "
                   "{ background:var(--accent-grad); border-color:transparent; }\n";
    }
    return css;
}

std::string themeGradientCss(const ThemeDef& t, int angle, double towardBg) {
    if (t.gradient.empty()) return "";
    std::string css = "linear-gradient(" + std::to_string(angle) + "deg";
    for (const std::uint32_t c : t.gradient) css += "," + hexColor(towardBg > 0 ? mixColor(c, t.bg, towardBg) : c);
    return css + ")";
}

std::string themesJson() {
    nlohmann::json list = nlohmann::json::array();
    for (const auto& t : themes())
        list.push_back({{"id", t.id},
                        {"name", t.name},
                        {"light", t.light},
                        {"bg", hexColor(t.bg)},
                        {"surface", hexColor(t.surface)},
                        {"accent", hexColor(t.accent)},
                        {"text", hexColor(t.text)},
                        {"gradient", themeGradientCss(t, 90)}});
    return list.dump();
}

} // namespace dnd
