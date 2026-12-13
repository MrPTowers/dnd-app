#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dnd {

// The theme library (#424): one table for the app (src/ui/theme.cpp builds its palette from it) and the player page
// (the page CSS and its theme list are generated from it when the page is served). Colors are 0xRRGGBB.
struct ThemeDef {
    const char* id;                    // stable, saved in settings and on characters: "charcoal"
    const char* name;                  // shown: "Charcoal"
    bool light;                        // light background (dark text)
    std::uint32_t bg, surface, raised; // the page background, panels, cards and fields
    std::uint32_t line, frame;         // hairlines, and stronger edges
    std::uint32_t text, muted, accent;
    std::uint32_t ok, warn, bad, info; // status colors
    // Gradient accents (#471): when set, accent fills (primary and selected buttons, bars, the healthy HP bar) and
    // frame edges sweep through these colors; text stays in one color. Empty for single-accent themes.
    std::vector<std::uint32_t> gradient = {};
};
// A theme's gradient as a CSS linear-gradient(...) at `angle` degrees; `towardBg` mixes each stop toward the
// background (0 = the stops as they are). "" when the theme has no gradient.
std::string themeGradientCss(const ThemeDef& t, int angle, double towardBg = 0.0);

const std::vector<ThemeDef>& themes();            // Charcoal first (the default)
const ThemeDef* findTheme(const std::string& id); // nullptr when unknown
const ThemeDef& themeOrDefault(const std::string& id);
inline constexpr const char* kDefaultTheme = "charcoal";
inline constexpr const char* kHighContrastTheme = "high-contrast";

// Frame styles for the sheet's boxes (#426), drawn by the app (ui::DrawFrame) and the page (style.css, html.fr-<id>).
struct FrameDef {
    const char* id;   // "" = chamfered corners, the default
    const char* name; // "Chamfered"
};
const std::vector<FrameDef>& frames();
const FrameDef* findFrame(const std::string& id);
std::string framesJson(); // [{"id":..,"name":..}] for the page's picker

// Bundled sheet backgrounds (#427): assets/backgrounds/<id>.jpg (sources and licenses in SOURCES.md), compiled in and
// served to the page as bg-<id>.jpg.
struct BackgroundDef {
    const char* id;   // "tavern"
    const char* name; // "Tavern"
};
const std::vector<BackgroundDef>& backgrounds();
const BackgroundDef* findBackground(const std::string& id);
std::string backgroundsJson(); // [{"id":..,"name":..}] for the page's picker
// The JPEG bytes of a bundled background (nullptr when unknown).
const unsigned char* backgroundImage(const std::string& id, unsigned long& size);

// Colors as numbers.
std::uint32_t mixColor(std::uint32_t a, std::uint32_t b, double t); // t = 0 -> a, 1 -> b
double contrastRatio(std::uint32_t a, std::uint32_t b);             // WCAG: 1 .. 21
std::uint32_t textOn(std::uint32_t background);                     // near-black or near-white, whichever reads better
std::string hexColor(std::uint32_t color);                          // "#1a2b3c"
bool parseHexColor(const std::string& text, std::uint32_t& out);    // "#1a2b3c" or "1a2b3c"

// The page: one CSS rule per theme (html[data-theme="id"] { --bg:...; }) and the picker's list as JSON
// ([{"id":..,"name":..,"light":..,"bg":..,"surface":..,"accent":..,"text":..}]).
std::string themesCss();
std::string themesJson();

} // namespace dnd
