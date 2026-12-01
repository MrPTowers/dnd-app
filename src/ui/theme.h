#pragma once

#include "core/settings.h"

#include <imgui.h>

namespace MyApp {

// Named colour tokens shared by the theme and custom widgets.
struct Palette {
    ImVec4 background;    // app background behind everything
    ImVec4 surface;       // windows / pages
    ImVec4 surfaceRaised; // cards, inputs
    ImVec4 surfaceHover;
    ImVec4 border;
    ImVec4 accent;        // primary buttons, highlights
    ImVec4 accentHover;
    ImVec4 accentActive;
    ImVec4 onAccent;      // text drawn on top of the accent colour
    ImVec4 text;
    ImVec4 textMuted;
    ImVec4 success;
    ImVec4 warning;
    ImVec4 danger;
    ImVec4 info;
};

// Applies colours and sizes for the theme. dpiScale is the monitor content scale.
void ApplyTheme(dnd::ThemeId theme, float dpiScale);
const Palette& palette();
const char* themeName(dnd::ThemeId theme);

} // namespace MyApp
