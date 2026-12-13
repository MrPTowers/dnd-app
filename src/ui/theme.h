#pragma once

#include "core/settings.h"

#include <imgui.h>

#include <string>
#include <vector>

namespace MyApp {

// Named colour tokens shared by the theme and custom widgets.
struct Palette {
    std::vector<ImVec4> gradient; // gradient-accent themes (#471): the stops, left to right; empty otherwise
    ImVec4 background;            // app background behind everything
    ImVec4 surface;               // windows / pages
    ImVec4 surfaceRaised;         // cards, inputs
    ImVec4 surfaceHover;
    ImVec4 border;
    ImVec4 accent; // primary buttons, highlights
    ImVec4 accentHover;
    ImVec4 accentActive;
    ImVec4 onAccent; // text drawn on top of the accent colour
    ImVec4 text;
    ImVec4 textMuted;
    ImVec4 success;
    ImVec4 warning;
    ImVec4 danger;
    ImVec4 info;
    ImVec4 surfaceSunken;   // wells: input fields, bar tracks, list backgrounds
    ImVec4 borderStrong;    // emphasized outlines (selected or focused panels)
    ImVec4 accentMuted;     // accent-tinted backgrounds: selected rows, the active sidebar item
    ImVec4 focus;           // keyboard focus ring
    ImVec4 shadow;          // drop shadows under popups and raised cards
    float buttonBorder = 0; // edge on buttons (High contrast only; fields always have one)
    bool light = false;     // a light theme (dark text)
};

// Design tokens (#328). Sizes are in unscaled pixels: pass them through Px() (DPI scale) when drawing.
namespace ds {
// Spacing scale (4 px grid).
inline constexpr float kSpace1 = 4, kSpace2 = 8, kSpace3 = 12, kSpace4 = 16, kSpace5 = 24, kSpace6 = 32;
// Corner radii.
inline constexpr float kRadiusSm = 4, kRadiusMd = 6, kRadiusLg = 10;
// Type scale: font size multipliers of the base size (16 px). Titles use the heading font (Cinzel).
inline constexpr float kTextCaption = 0.8125f, kTextSmall = 0.875f, kTextBody = 1.0f, kTextLead = 1.125f;
inline constexpr float kTitleSmall = 1.25f, kTitle = 1.5f, kDisplay = 2.0f;
// Motion: how long a hover or press transition takes, in seconds.
inline constexpr float kMotionFast = 0.10f, kMotionNormal = 0.18f;
} // namespace ds

// A token size scaled for the monitor (ds::kSpace4 -> 16 px at 100%, 24 px at 150%).
float Px(float size); // DPI scale and zoom

// The colorblind-safe palette (#410), on top of any theme: good, warning, bad and info become Okabe-Ito blue,
// yellow, vermillion and reddish purple. Takes effect at the next ApplyTheme.
void SetColorblind(bool on);
// Applies colours and sizes for the theme. dpiScale is the monitor content scale.
void ApplyTheme(const std::string& theme, float dpiScale); // a theme id from core/themes.h
const Palette& palette();
// A character's look (#425) for what's drawn until PopLook: its theme ("" = the app's) and custom accent and
// background ("#rrggbb" or ""). Colors only; sizes stay.
void PushLook(const std::string& theme, const std::string& accent, const std::string& background,
              const std::string& frame = ""); // the boxes' frame style (#426)
void PopLook();

} // namespace MyApp
