#include "ui/fonts.h"

#include "core/config.h"

#include <IconsFontAwesome6.h>

#include <cstdio>
#include <filesystem>
#include <string>

namespace MyApp {

namespace {
Fonts g_fonts;

// Inter has its own glyphs in the Private Use Area, some at Font Awesome codepoints (U+E2CA, the wand, #314).
// Leave that whole area to the icon font.
const ImWchar kIconRange[] = {0xE000, 0xF8FF, 0};

ImFont* addFontWithIcons(const std::string& textFont) {
    ImGuiIO& io = ImGui::GetIO();
    ImFont* font = nullptr;
    if (std::filesystem::exists(textFont)) {
        ImFontConfig textCfg;
        textCfg.GlyphExcludeRanges = kIconRange;
        font = io.Fonts->AddFontFromFileTTF(textFont.c_str(), kBaseFontSize, &textCfg);
    }
    if (!font) {
        std::fprintf(stderr, "Font not found: %s (using the built-in font)\n", textFont.c_str());
        font = io.Fonts->AddFontDefault();
    }

    const std::string iconFont = dnd::assetPath("fonts/" FONT_ICON_FILE_NAME_FAS);
    if (std::filesystem::exists(iconFont)) {
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.GlyphMinAdvanceX = kBaseFontSize * 1.15f; // fixed-width icons line up in lists
        cfg.GlyphOffset = ImVec2(0.0f, 0.0f);         // icon centers line up with capital letters
        io.Fonts->AddFontFromFileTTF(iconFont.c_str(), kBaseFontSize * 0.9f, &cfg);
    }
    return font;
}
} // namespace

void LoadFonts() {
    ImGui::GetStyle().FontSizeBase = kBaseFontSize;
    g_fonts.ui = addFontWithIcons(dnd::assetPath("fonts/Inter-Regular.ttf"));
    g_fonts.heading = addFontWithIcons(dnd::assetPath("fonts/Cinzel.ttf"));
    g_fonts.bold = addFontWithIcons(dnd::assetPath("fonts/Inter-Bold.ttf"));
    g_fonts.italic = addFontWithIcons(dnd::assetPath("fonts/Inter-Italic.ttf"));
    g_fonts.boldItalic = addFontWithIcons(dnd::assetPath("fonts/Inter-BoldItalic.ttf"));
    ImGui::GetIO().FontDefault = g_fonts.ui;
}

const Fonts& fonts() { return g_fonts; }

} // namespace MyApp
