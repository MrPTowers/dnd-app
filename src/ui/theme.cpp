#include "ui/theme.h"

namespace MyApp {

namespace {
Palette g_palette;

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.0f) {
    return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

ImVec4 withAlpha(ImVec4 c, float a) { return ImVec4(c.x, c.y, c.z, a); }

Palette darkFantasy() {
    Palette p;
    p.background = rgb(18, 15, 13);
    p.surface = rgb(28, 24, 21);
    p.surfaceRaised = rgb(40, 34, 29);
    p.surfaceHover = rgb(54, 46, 39);
    p.border = rgb(70, 60, 50);
    p.accent = rgb(196, 154, 76);
    p.accentHover = rgb(214, 174, 96);
    p.accentActive = rgb(170, 130, 58);
    p.onAccent = rgb(24, 18, 12);
    p.text = rgb(236, 226, 206);
    p.textMuted = rgb(160, 148, 128);
    p.success = rgb(110, 176, 98);
    p.warning = rgb(222, 166, 64);
    p.danger = rgb(196, 70, 62);
    p.info = rgb(102, 150, 210);
    return p;
}

Palette parchment() {
    Palette p;
    p.background = rgb(226, 214, 188);
    p.surface = rgb(240, 231, 210);
    p.surfaceRaised = rgb(250, 244, 228);
    p.surfaceHover = rgb(232, 220, 194);
    p.border = rgb(190, 172, 140);
    p.accent = rgb(132, 38, 32);
    p.accentHover = rgb(154, 52, 44);
    p.accentActive = rgb(112, 30, 26);
    p.onAccent = rgb(250, 242, 226);
    p.text = rgb(48, 36, 26);
    p.textMuted = rgb(112, 96, 78);
    p.success = rgb(56, 120, 50);
    p.warning = rgb(170, 110, 20);
    p.danger = rgb(160, 40, 34);
    p.info = rgb(40, 90, 150);
    return p;
}

Palette highContrast() {
    Palette p;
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
    return p;
}
} // namespace

const Palette& palette() { return g_palette; }

const char* themeName(dnd::ThemeId theme) {
    switch (theme) {
    case dnd::ThemeId::DarkFantasy: return "Dark fantasy";
    case dnd::ThemeId::Parchment: return "Parchment";
    case dnd::ThemeId::HighContrast: return "High contrast";
    }
    return "Unknown";
}

void ApplyTheme(dnd::ThemeId theme, float dpiScale) {
    switch (theme) {
    case dnd::ThemeId::Parchment: g_palette = parchment(); break;
    case dnd::ThemeId::HighContrast: g_palette = highContrast(); break;
    default: g_palette = darkFantasy(); break;
    }
    const Palette& p = g_palette;

    ImGuiStyle& style = ImGui::GetStyle();
    const float fontScaleMain = style.FontScaleMain;
    const float fontSizeBase = style.FontSizeBase;
    style = ImGuiStyle();
    style.FontScaleMain = fontScaleMain;
    style.FontSizeBase = fontSizeBase;

    // Sizes (4 px grid).
    style.WindowPadding = ImVec2(16, 16);
    style.FramePadding = ImVec2(10, 6);
    style.CellPadding = ImVec2(8, 6);
    style.ItemSpacing = ImVec2(8, 8);
    style.ItemInnerSpacing = ImVec2(6, 6);
    style.IndentSpacing = 20;
    style.ScrollbarSize = 12;
    style.GrabMinSize = 12;
    style.WindowRounding = 6;
    style.ChildRounding = 6;
    style.FrameRounding = 4;
    style.PopupRounding = 6;
    style.ScrollbarRounding = 6;
    style.GrabRounding = 4;
    style.TabRounding = 4;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = theme == dnd::ThemeId::HighContrast ? 1.0f : 0.0f;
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
    c[ImGuiCol_FrameBg] = p.surfaceRaised;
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
    c[ImGuiCol_Header] = withAlpha(p.accent, 0.22f);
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
    c[ImGuiCol_NavCursor] = p.accent;
    c[ImGuiCol_NavWindowingHighlight] = p.accent;
    c[ImGuiCol_NavWindowingDimBg] = withAlpha(p.background, 0.6f);
    c[ImGuiCol_ModalWindowDimBg] = withAlpha(p.background, 0.6f);

    style.ScaleAllSizes(dpiScale);
    style.FontScaleDpi = dpiScale;
}

} // namespace MyApp
