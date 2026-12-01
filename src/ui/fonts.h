#pragma once

#include <imgui.h>

namespace MyApp {

// Fonts loaded at startup. Both have Font Awesome icons merged in.
struct Fonts {
    ImFont* ui = nullptr;      // Inter: body text
    ImFont* heading = nullptr; // Cinzel: titles and big results
    ImFont* bold = nullptr;    // Inter Bold (markdown **bold**)
    ImFont* italic = nullptr;  // Inter Italic
    ImFont* boldItalic = nullptr;
};

inline constexpr float kBaseFontSize = 16.0f;

// Must be called after ImGui::CreateContext() and before the first frame.
void LoadFonts();
const Fonts& fonts();

// RAII helper: ScopedFont f(fonts().heading, 2.0f) draws at twice the base size.
class ScopedFont {
public:
    ScopedFont(ImFont* font, float sizeMultiplier = 1.0f) {
        ImGui::PushFont(font, ImGui::GetStyle().FontSizeBase * sizeMultiplier);
    }
    ~ScopedFont() { ImGui::PopFont(); }
    ScopedFont(const ScopedFont&) = delete;
    ScopedFont& operator=(const ScopedFont&) = delete;
};

} // namespace MyApp
