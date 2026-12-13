#include "ui/theme.h"

#include "core/themes.h"
#include "ui/widgets.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace MyApp {

namespace {
Palette g_palette;

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); }

ImVec4 withAlpha(ImVec4 c, float a) { return ImVec4(c.x, c.y, c.z, a); }

ImVec4 col(std::uint32_t c, float a = 1.0f) {
    return rgb(static_cast<int>((c >> 16) & 0xff), static_cast<int>((c >> 8) & 0xff), static_cast<int>(c & 0xff), a);
}

// A palette from the theme library (#424): the table's colors, and the hover, pressed and well shades mixed from
// them (toward the text color for hovers, toward the background for wells).
Palette fromTheme(const dnd::ThemeDef& t) {
    const bool contrast = std::string(t.id) == dnd::kHighContrastTheme;
    Palette p;
    p.light = t.light;
    p.buttonBorder = contrast ? 1.0f : 0.0f;
    p.background = col(t.bg);
    p.surface = col(t.surface);
    p.surfaceRaised = col(t.raised);
    p.surfaceHover = col(dnd::mixColor(t.raised, t.text, t.light ? 0.06 : contrast ? 0.12 : 0.07));
    p.border = col(t.line);
    p.borderStrong = col(t.frame);
    p.surfaceSunken = col(contrast ? t.bg : dnd::mixColor(t.bg, t.surface, t.light ? 0.6 : 0.25));
    p.accent = col(t.accent);
    p.accentHover = col(dnd::mixColor(t.accent, t.light ? 0x000000 : 0xffffff, 0.15));
    p.accentActive = col(dnd::mixColor(t.accent, 0x000000, 0.13));
    p.onAccent = col(dnd::textOn(t.accent));
    p.text = col(t.text);
    p.textMuted = col(t.muted);
    p.success = col(t.ok);
    p.warning = col(t.warn);
    p.danger = col(t.bad);
    p.info = col(t.info);
    p.accentMuted = col(t.accent, contrast ? 0.25f : t.light ? 0.12f : 0.16f);
    p.focus = contrast ? col(t.accent) : withAlpha(p.accentHover, 0.85f);
    for (const std::uint32_t stop : t.gradient) p.gradient.push_back(col(stop));
    p.shadow = t.light ? rgb(30, 36, 48, 0.18f) : rgb(0, 0, 0, contrast ? 0.6f : 0.45f);
    return p;
}
bool g_colorblind = false;
std::string g_themeId = dnd::kDefaultTheme;

void applyColorblind(Palette& pal) {
    if (!g_colorblind) return;
    { // Okabe-Ito: no red against green (#410); deeper shades on the light theme
        const bool light = pal.light;
        pal.success = light ? rgb(0, 114, 178) : rgb(86, 180, 233);
        pal.warning = light ? rgb(138, 122, 0) : rgb(240, 228, 66);
        pal.danger = light ? rgb(179, 71, 0) : rgb(213, 94, 0);
        pal.info = light ? rgb(161, 81, 126) : rgb(204, 121, 167);
    }
}

void setColors(ImVec4* c, const Palette& p) {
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
}

// A character's look (#425) on top of a theme: a custom background (panels mixed from it, text that reads on it) and
// accent, the same way the player page does it.
dnd::ThemeDef lookTheme(const std::string& theme, const std::string& accent, const std::string& background) {
    dnd::ThemeDef t = dnd::themeOrDefault(dnd::findTheme(theme) ? theme : g_themeId);
    std::uint32_t c = 0;
    if (dnd::parseHexColor(background, c)) {
        const std::uint32_t text = dnd::textOn(c);
        t.light = text != 0xfffcf4;
        t.bg = c;
        t.surface = dnd::mixColor(c, text, 0.05);
        t.raised = dnd::mixColor(c, text, 0.1);
        t.line = dnd::mixColor(c, text, 0.16);
        t.frame = dnd::mixColor(c, text, 0.26);
        t.text = text;
        t.muted = dnd::mixColor(text, c, 0.36);
    }
    if (dnd::parseHexColor(accent, c)) t.accent = c;
    return t;
}

struct SavedLook {
    Palette palette;
    std::string frame;
    ImVec4 colors[ImGuiCol_COUNT];
};
std::vector<SavedLook> g_looks;
} // namespace

const Palette& palette() { return g_palette; }

// DPI scale times the zoom (#406), which lives in FontScaleMain (ImGui overwrites FontScaleDpi on DPI changes).
float Px(float size) { return size * ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

void SetColorblind(bool on) { g_colorblind = on; }

void ApplyTheme(const std::string& theme, float dpiScale) {
    g_themeId = theme;
    g_palette = fromTheme(dnd::themeOrDefault(theme));
    applyColorblind(g_palette);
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

    setColors(style.Colors, p);

    style.ScaleAllSizes(dpiScale * fontScaleMain); // the zoom scales every size along with the text (#406)
    style.FontScaleDpi = dpiScale;
}

} // namespace MyApp

namespace MyApp {
void PushLook(const std::string& theme, const std::string& accent, const std::string& background,
              const std::string& frame) {
    ImGuiStyle& style = ImGui::GetStyle();
    SavedLook saved;
    saved.palette = g_palette;
    saved.frame = ui::FrameStyle();
    ui::SetFrameStyle(frame);
    std::copy(std::begin(style.Colors), std::end(style.Colors), std::begin(saved.colors));
    g_looks.push_back(saved);
    if (theme.empty() && accent.empty() && background.empty()) return; // the app's own colors (the frame is set)
    g_palette = fromTheme(lookTheme(theme, accent, background));
    applyColorblind(g_palette);
    setColors(style.Colors, g_palette);
}

void PopLook() {
    if (g_looks.empty()) return;
    ImGuiStyle& style = ImGui::GetStyle();
    g_palette = g_looks.back().palette;
    ui::SetFrameStyle(g_looks.back().frame);
    std::copy(std::begin(g_looks.back().colors), std::end(g_looks.back().colors), std::begin(style.Colors));
    g_looks.pop_back();
}
} // namespace MyApp
