#include "ui/theme.h"

namespace MyApp {

namespace {
Palette g_palette;

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); }

ImVec4 withAlpha(ImVec4 c, float a) { return ImVec4(c.x, c.y, c.z, a); }

// Dark (charcoal, #222): neutral gray-blue surfaces with a gold accent.
Palette darkFantasy() {
    Palette p;
    p.background = rgb(16, 18, 21);
    p.surface = rgb(25, 28, 33);
    p.surfaceRaised = rgb(34, 38, 45);
    p.surfaceHover = rgb(44, 49, 58);
    p.border = rgb(50, 56, 66);
    p.accent = rgb(220, 170, 72);
    p.accentHover = rgb(234, 190, 100);
    p.accentActive = rgb(192, 146, 56);
    p.onAccent = rgb(23, 19, 10);
    p.text = rgb(235, 232, 225);
    p.textMuted = rgb(154, 160, 168);
    p.success = rgb(92, 194, 138);
    p.warning = rgb(233, 166, 64);
    p.danger = rgb(226, 96, 90);
    p.info = rgb(104, 160, 226);
    p.surfaceSunken = rgb(18, 20, 24);
    p.borderStrong = rgb(78, 86, 99);
    p.accentMuted = rgb(220, 170, 72, 0.16f);
    p.focus = rgb(234, 190, 100, 0.85f);
    p.shadow = rgb(0, 0, 0, 0.45f);
    return p;
}

// Light: the same roles on cool light grays, with a darker gold for contrast on white.
Palette parchment() {
    Palette p;
    p.background = rgb(228, 231, 236);
    p.surface = rgb(242, 244, 247);
    p.surfaceRaised = rgb(255, 255, 255);
    p.surfaceHover = rgb(232, 235, 240);
    p.border = rgb(206, 211, 219);
    p.accent = rgb(150, 106, 18);
    p.accentHover = rgb(170, 124, 30);
    p.accentActive = rgb(126, 88, 12);
    p.onAccent = rgb(255, 252, 244);
    p.text = rgb(28, 32, 38);
    p.textMuted = rgb(92, 100, 111);
    p.success = rgb(34, 128, 80);
    p.warning = rgb(168, 102, 8);
    p.danger = rgb(190, 56, 44);
    p.info = rgb(44, 108, 176);
    p.surfaceSunken = rgb(235, 238, 242);
    p.borderStrong = rgb(170, 177, 188);
    p.accentMuted = rgb(150, 106, 18, 0.12f);
    p.focus = rgb(150, 106, 18, 0.85f);
    p.shadow = rgb(30, 36, 48, 0.18f);
    return p;
}

Palette highContrast() {
    Palette p;
    p.buttonBorder = 1;
    p.background = rgb(0, 0, 0);
    p.surface = rgb(10, 10, 10);
    p.surfaceRaised = rgb(28, 28, 28);
    p.surfaceHover = rgb(48, 48, 48);
    p.border = rgb(200, 200, 200);
    p.accent = rgb(255, 214, 0);
    p.accentHover = rgb(255, 230, 80);
    p.accentActive = rgb(230, 190, 0);
    p.onAccent = rgb(0, 0, 0);
    p.text = rgb(255, 255, 255);
    p.textMuted = rgb(210, 210, 210);
    p.success = rgb(80, 230, 80);
    p.warning = rgb(255, 170, 0);
    p.danger = rgb(255, 80, 80);
    p.info = rgb(110, 180, 255);
    p.surfaceSunken = rgb(0, 0, 0);
    p.borderStrong = rgb(255, 255, 255);
    p.accentMuted = rgb(255, 214, 0, 0.25f);
    p.focus = rgb(255, 214, 0);
    p.shadow = rgb(0, 0, 0, 0.6f);
    return p;
}
} // namespace

const Palette& palette() { return g_palette; }

// DPI scale times the zoom (#406), which lives in FontScaleMain (ImGui overwrites FontScaleDpi on DPI changes).
float Px(float size) { return size * ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

static bool g_colorblind = false;
void SetColorblind(bool on) { g_colorblind = on; }

void ApplyTheme(dnd::ThemeId theme, float dpiScale) {
    switch (theme) {
    case dnd::ThemeId::Parchment: g_palette = parchment(); break;
    case dnd::ThemeId::HighContrast: g_palette = highContrast(); break;
    default: g_palette = darkFantasy(); break;
    }
    if (g_colorblind) { // Okabe-Ito: no red against green (#410); deeper shades on the light theme
        const bool light = theme == dnd::ThemeId::Parchment;
        g_palette.success = light ? rgb(0, 114, 178) : rgb(86, 180, 233);
        g_palette.warning = light ? rgb(138, 122, 0) : rgb(240, 228, 66);
        g_palette.danger = light ? rgb(179, 71, 0) : rgb(213, 94, 0);
        g_palette.info = light ? rgb(161, 81, 126) : rgb(204, 121, 167);
    }
    const Palette& p = g_palette;

    ImGuiStyle& style = ImGui::GetStyle();
    const float fontScaleMain = style.FontScaleMain;
    const float fontSizeBase = style.FontSizeBase;
    style = ImGuiStyle();
    style.FontScaleMain = fontScaleMain;
    style.FontSizeBase = fontSizeBase;

    // Sizes (4 px grid).
    style.WindowPadding = ImVec2(ds::kSpace5, ds::kSpace4 + 2);
    style.FramePadding = ImVec2(ds::kSpace3, 7);
    style.CellPadding = ImVec2(ds::kSpace3 - 2, 7);
    style.ItemSpacing = ImVec2(ds::kSpace3 - 2, ds::kSpace3 - 2);
    style.ItemInnerSpacing = ImVec2(ds::kSpace2, 6);
    style.IndentSpacing = 20;
    style.ScrollbarSize = 12;
    style.GrabMinSize = 8; // a slim grab, so less of the value text sits under it
    style.WindowRounding = ds::kRadiusLg;
    style.ChildRounding = ds::kRadiusLg;
    style.FrameRounding = ds::kRadiusMd;
    style.PopupRounding = ds::kRadiusLg;
    style.ScrollbarRounding = 6;
    style.GrabRounding = ds::kRadiusSm;
    style.TabRounding = ds::kRadiusMd;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 1.0f; // fields, combos and checkboxes get a hairline edge (buttons draw their own fill)
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    style.SeparatorTextBorderSize = 1;
    style.HoverDelayShort = 0.25f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = p.text;
    c[ImGuiCol_TextDisabled] = p.textMuted;
    c[ImGuiCol_WindowBg] = p.surface;
    c[ImGuiCol_ChildBg] = withAlpha(p.surface, 0.0f);
    c[ImGuiCol_PopupBg] = p.surfaceRaised;
    c[ImGuiCol_Border] = p.border;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = p.surfaceSunken;
    c[ImGuiCol_FrameBgHovered] = p.surfaceHover;
    c[ImGuiCol_FrameBgActive] = p.surfaceHover;
    c[ImGuiCol_TitleBg] = p.background;
    c[ImGuiCol_TitleBgActive] = p.surfaceRaised;
    c[ImGuiCol_TitleBgCollapsed] = p.background;
    c[ImGuiCol_MenuBarBg] = p.background;
    c[ImGuiCol_ScrollbarBg] = withAlpha(p.background, 0.0f);
    c[ImGuiCol_ScrollbarGrab] = p.border;
    c[ImGuiCol_ScrollbarGrabHovered] = p.textMuted;
    c[ImGuiCol_ScrollbarGrabActive] = p.accent;
    c[ImGuiCol_CheckMark] = p.accent;
    c[ImGuiCol_SliderGrab] = p.accent;
    c[ImGuiCol_SliderGrabActive] = p.accentActive;
    c[ImGuiCol_Button] = p.surfaceRaised;
    c[ImGuiCol_ButtonHovered] = p.surfaceHover;
    c[ImGuiCol_ButtonActive] = withAlpha(p.accent, 0.45f);
    c[ImGuiCol_Header] = p.accentMuted;
    c[ImGuiCol_HeaderHovered] = withAlpha(p.accent, 0.32f);
    c[ImGuiCol_HeaderActive] = withAlpha(p.accent, 0.45f);
    c[ImGuiCol_Separator] = p.border;
    c[ImGuiCol_SeparatorHovered] = p.accentHover;
    c[ImGuiCol_SeparatorActive] = p.accent;
    c[ImGuiCol_ResizeGrip] = withAlpha(p.accent, 0.20f);
    c[ImGuiCol_ResizeGripHovered] = withAlpha(p.accent, 0.60f);
    c[ImGuiCol_ResizeGripActive] = p.accent;
    c[ImGuiCol_InputTextCursor] = p.text;
    c[ImGuiCol_Tab] = p.surface;
    c[ImGuiCol_TabHovered] = p.surfaceHover;
    c[ImGuiCol_TabSelected] = p.surfaceRaised;
    c[ImGuiCol_TabSelectedOverline] = p.accent;
    c[ImGuiCol_TabDimmed] = p.surface;
    c[ImGuiCol_TabDimmedSelected] = p.surfaceRaised;
    c[ImGuiCol_TabDimmedSelectedOverline] = withAlpha(p.accent, 0.5f);
    c[ImGuiCol_DockingPreview] = withAlpha(p.accent, 0.5f);
    c[ImGuiCol_DockingEmptyBg] = p.background;
    c[ImGuiCol_PlotLines] = p.accent;
    c[ImGuiCol_PlotLinesHovered] = p.accentHover;
    c[ImGuiCol_PlotHistogram] = p.accent;
    c[ImGuiCol_PlotHistogramHovered] = p.accentHover;
    c[ImGuiCol_TableHeaderBg] = p.surfaceRaised;
    c[ImGuiCol_TableBorderStrong] = p.border;
    c[ImGuiCol_TableBorderLight] = withAlpha(p.border, 0.5f);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = withAlpha(p.surfaceRaised, 0.5f);
    c[ImGuiCol_TextLink] = p.accent;
    c[ImGuiCol_TextSelectedBg] = withAlpha(p.accent, 0.35f);
    c[ImGuiCol_TreeLines] = p.border;
    c[ImGuiCol_DragDropTarget] = p.accent;
    c[ImGuiCol_NavCursor] = p.focus;
    c[ImGuiCol_NavWindowingHighlight] = p.accent;
    c[ImGuiCol_NavWindowingDimBg] = withAlpha(p.background, 0.6f);
    c[ImGuiCol_ModalWindowDimBg] = withAlpha(p.background, 0.6f);

    style.ScaleAllSizes(dpiScale * fontScaleMain); // the zoom scales every size along with the text (#406)
    style.FontScaleDpi = dpiScale;
}

} // namespace MyApp
