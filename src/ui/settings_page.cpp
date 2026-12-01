#include "core/log.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/fonts.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

namespace MyApp {

namespace {
void DrawAppearance(ToolContext& ctx) {
    dnd::Settings& s = ctx.settings;

    ui::SectionLabel("Theme");
    const char* themes[] = {ICON_FA_MOON "  Dark fantasy", ICON_FA_SCROLL "  Parchment",
                            ICON_FA_CIRCLE_HALF_STROKE "  High contrast"};
    int theme = static_cast<int>(s.theme);
    if (ui::SegmentedControl("theme", themes, 3, &theme)) {
        s.theme = static_cast<dnd::ThemeId>(theme);
        ApplyTheme(s.theme, ctx.dpiScale);
        saveSettings();
    }

    ImGui::Spacing();
    ui::SectionLabel("Text size");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    float percent = s.fontScale * 100.0f;
    if (ImGui::SliderFloat("##text_size", &percent, 90.0f, 150.0f, "%.0f%%")) {
        s.fontScale = percent / 100.0f;
        ImGui::GetStyle().FontScaleMain = s.fontScale;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        s.fontScale = 1.0f;
        ImGui::GetStyle().FontScaleMain = 1.0f;
        saveSettings();
    }

    ImGui::Spacing();
    if (ImGui::Checkbox("Animations", &s.animations)) saveSettings();
    ui::Tooltip("Counting-up results and the sliding history drawer");
    if (ImGui::Checkbox("Collapse the sidebar to icons", &s.sidebarCollapsed)) saveSettings();
    if (ImGui::Checkbox("Always start maximized", &s.startMaximized)) saveSettings();

    ImGui::Spacing();
    ui::SectionLabel("Window frame");
    const char* frames[] = {"Automatic", "Themed (app-drawn)", "System"};
    if (ui::SegmentedControl("frame", frames, 3, &s.frameStyle)) {
        saveSettings();
        RequestCustomFrame(WantsCustomFrame(s.frameStyle));
    }
    ImGui::SameLine();
    ui::HelpMarker("Automatic uses the system frame. In the native Windows build it is coloured to match the theme and "
                   "supports Snap. Themed draws the app's own title bar instead; under WSL this can make clicks land "
                   "slightly below the mouse when the window isn't maximized.");
    ui::Tooltip("Off: reopen at the size and position you left it");
    if (ImGui::Checkbox("Let tool windows be dragged outside the main window", &s.viewports)) saveSettings();
    ImGui::SameLine();
    ui::HelpMarker("Popped-out tools and workspace tabs can become separate OS windows. Takes effect after a restart. "
                   "Not available when running as a Wayland window.");
}

void DrawLayout(ToolContext& ctx) {
    if (ImGui::Button(ICON_FA_TABLE_COLUMNS "  Reset workspace layout")) {
        RequestWorkspaceReset();
        Toast("The workspace layout will be reset next time you open it", ToastKind::Info);
    }
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_ROTATE_LEFT "  Reset all settings")) {
        ui::RequestConfirm("Reset all settings?",
                           "Theme, text size and other preferences go back to their defaults. "
                           "Spell lists and favourites are kept.",
                           "Reset", [&ctx] {
                               dnd::Settings& s = ctx.settings;
                               const dnd::Settings defaults = dnd::loadSettings(dnd::configPath(), "");
                               const std::string dataDir = s.fivetoolsDir, list = s.currentSpellList;
                               s = defaults;
                               s.fivetoolsDir = dataDir;
                               s.currentSpellList = list;
                               ImGui::GetStyle().FontScaleMain = s.fontScale;
                               ApplyTheme(s.theme, ctx.dpiScale);
                               saveSettings();
                               Toast("Settings reset", ToastKind::Success);
                           });
    }
}

void DrawAbout() {
    const Palette& p = palette();
#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif
    ImGui::Text("DnD Toolbox v%s", DND_APP_VERSION);
    ImGui::TextColored(p.textMuted, "Settings, spell lists and layout: %s", dnd::userConfigDir().c_str());
    ImGui::SameLine();
    ui::CopyButton("copy_dir", dnd::userConfigDir(), "Copy the folder path");
    ImGui::TextColored(p.textMuted, "Log file: %s", dnd::log::path().c_str());
    ImGui::SameLine();
    ui::CopyButton("copy_log", dnd::log::path(), "Copy the log file path");
    ImGui::TextColored(p.textMuted, "Fonts: Inter, Cinzel (SIL OFL), Font Awesome Free. 5etools data is not bundled.");
}
} // namespace

void DrawSettingsPage(ToolContext& ctx) {
    ui::BeginCard("appearance", "Appearance", ICON_FA_PALETTE);
    DrawAppearance(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("rules", "Rules", ICON_FA_SCALE_BALANCED);
    {
        int edition = settings().rulesEdition == 2024 ? 1 : 0;
        const char* editions[] = {"2014 rules", "2024 rules"};
        if (ui::SegmentedControl("edition", editions, 2, &edition)) {
            settings().rulesEdition = edition == 1 ? 2024 : 2014;
            saveSettings();
        }
        ImGui::SameLine();
        ui::HelpMarker("Which monsters the encounter tracker offers (2014 Monster Manual or the 2024 one, with\n"
                       "older monsters that weren't reprinted) and how encounter difficulty is calculated.");
    }
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("data", "5etools data", ICON_FA_DATABASE);
    DrawDataSettings(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("vault", "Obsidian vault", ICON_FA_BOOK_ATLAS);
    DrawVaultSettings(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("shortcuts", "Keyboard shortcuts", ICON_FA_KEYBOARD);
    DrawShortcutTable();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("layout", "Layout & reset", ICON_FA_SLIDERS);
    DrawLayout(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("about", "About", ICON_FA_CIRCLE_INFO);
    DrawAbout();
    ui::EndCard();
}

} // namespace MyApp
