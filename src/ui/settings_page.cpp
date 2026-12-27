#include "core/changelog.h"
#include "core/log.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/app_update.h"
#include "ui/application.h"
#include "ui/backups.h"
#include "ui/cloud_sync.h"
#include "ui/fonts.h"
#include "ui/help_panel.h"
#include "ui/markdown_view.h"
#include "ui/setup_window.h"
#include "ui/shell.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/tour.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <cmath>

#include "changelog_text.h"

#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif

namespace MyApp {

namespace {
const std::vector<dnd::ChangelogEntry>& Changelog() {
    static const std::vector<dnd::ChangelogEntry> entries = [] {
        std::string text;
        for (const char* const* chunk = kChangelogChunks; *chunk != nullptr; ++chunk) text += *chunk;
        return dnd::parseChangelog(text);
    }();
    return entries;
}

void DrawChangelogEntries(const std::vector<dnd::ChangelogEntry>& entries) {
    for (const auto& e : entries) {
        {
            ScopedFont heading(fonts().heading, 1.25f);
            ImGui::Text("v%s", e.version.c_str());
        }
        if (!e.date.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(palette().textMuted, "%s", e.date.c_str());
        }
        MarkdownContext md;
        RenderMarkdown(e.body, md);
        ImGui::Spacing();
    }
}

bool& WhatsNewForced() {
    static bool forced = false;
    return forced;
}
void DrawAppearance(ToolContext& ctx) {
    dnd::Settings& s = ctx.settings;

    ui::SectionLabel("Theme");
    // The whole theme library (#424), each tile in its own colors.
    if (ui::ThemeSwatches("theme", s.theme)) {
        ReapplyTheme();
        saveSettings();
    }

    ImGui::Spacing();
    ui::SectionLabel("Zoom");
    // Text and every size together (#406), in the steps Ctrl + / Ctrl - go through.
    static const float zooms[] = {0.8f, 0.9f, 1.0f, 1.1f, 1.25f, 1.5f};
    for (int i = 0; i < 6; ++i) {
        const std::string label = std::to_string(static_cast<int>(std::lround(zooms[i] * 100))) + "%";
        if (i) ui::FlowSameLine(ui::ButtonWidth(label.c_str()));
        const bool on = std::fabs(s.fontScale - zooms[i]) < 0.001f;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, palette().accentMuted);
        if (ui::Button(label.c_str())) RequestZoom(zooms[i]);
        if (on) ImGui::PopStyleColor();
    }
    ui::WrapText(palette().textMuted, "Ctrl + and Ctrl - zoom in and out, Ctrl 0 goes back to 100%.");

    ImGui::Spacing();
    if (ImGui::Checkbox("Colorblind-safe colors", &s.colorblind)) {
        SetColorblind(s.colorblind);
        ReapplyTheme();
        saveSettings();
    }
    ui::Tooltip("Blue, yellow and vermillion for good, warning and bad, instead of green, amber and red; on top of any "
                "theme");
    bool calm = !s.animations; // reduced motion (#408): the same setting, said the other way round
    if (ImGui::Checkbox("Reduce motion", &calm)) {
        s.animations = !calm;
        saveSettings();
    }
    ui::Tooltip("No counting-up dice results, eased hover fades, sliding toasts or sliding history drawer");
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
    const float help = ImGui::CalcTextSize(ICON_FA_CIRCLE_QUESTION).x + ImGui::GetStyle().ItemSpacing.x;
    if (ui::CheckboxWrapped("Let tool windows be dragged outside the main window", &s.viewports, help)) saveSettings();
    ImGui::SameLine();
    ui::HelpMarker("Popped-out tools and workspace tabs can become separate OS windows. Takes effect after a restart. "
                   "Not available when running as a Wayland window.");
}

void DrawLayout(ToolContext& ctx) {
    if (ui::Button(ICON_FA_TABLE_COLUMNS "  Reset workspace layout")) {
        RequestWorkspaceReset();
        Toast("The workspace layout will be reset next time you open it", ToastKind::Info);
    }
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_ROTATE_LEFT "  Reset all settings")) {
        ui::RequestConfirm("Reset all settings?",
                           "Theme, zoom and other preferences go back to their defaults. "
                           "Spell lists and favourites are kept.",
                           "Reset", [&ctx] {
                               dnd::Settings& s = ctx.settings;
                               const dnd::Settings defaults = dnd::loadSettings(dnd::configPath(), "");
                               const std::string dataDir = s.fivetoolsDir, list = s.currentSpellList;
                               s = defaults;
                               s.fivetoolsDir = dataDir;
                               s.currentSpellList = list;
                               ImGui::GetStyle().FontScaleMain = s.fontScale;
                               SetColorblind(s.colorblind);
                               ReapplyTheme();
                               saveSettings();
                               Toast("Settings reset", ToastKind::Success);
                           });
    }
}

void DrawAbout() {
    const Palette& p = palette();
    ImGui::Text("DnD Toolbox v%s", DND_APP_VERSION);
    ImGui::TextColored(p.textMuted, "Settings, spell lists and layout: %s", dnd::userConfigDir().c_str());
    ImGui::SameLine();
    ui::CopyButton("copy_dir", dnd::userConfigDir(), "Copy the folder path");
    ImGui::TextColored(p.textMuted, "Log file: %s", dnd::log::path().c_str());
    ImGui::SameLine();
    ui::CopyButton("copy_log", dnd::log::path(), "Copy the log file path");
    ui::WrapText(
        p.textMuted,
        "Fonts: Inter, Cinzel, and on world maps IM Fell English, Cinzel Decorative, Metamorphous, Uncial Antiqua, "
        "MedievalSharp, Almendra, Pirata One, Fondamento, Macondo and Trade Winds (SIL OFL); Font Awesome "
        "Free. 5etools data is not bundled.");
    if (ImGui::CollapsingHeader(ICON_FA_LIST "  Changelog")) {
        ImGui::Indent();
        DrawChangelogEntries(Changelog());
        ImGui::Unindent();
    }
}
} // namespace

namespace {
void DrawSettingsCards(ToolContext& ctx);
}

// One readable column (like Obsidian's settings): the cards stop at about 56 em on a wide window.
void DrawSettingsPage(ToolContext& ctx) {
    const float width = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 56);
    ImGui::BeginChild("settings_column", ImVec2(width, 0), ImGuiChildFlags_AutoResizeY);
    DrawSettingsCards(ctx);
    ImGui::EndChild();
}

namespace {
void DrawSettingsCards(ToolContext& ctx) {
    ui::BeginCard("setup_help", "Setup and help", ICON_FA_COMPASS);
    if (ui::Button(ICON_FA_LIST_CHECK "  Open the setup")) OpenSetup();
    ui::Tooltip(
        "The steps of the first start: vault, rules data, campaign and player pages. Nothing you have is lost.");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_CIRCLE_QUESTION "  Help"));
    if (ui::Button(ICON_FA_CIRCLE_QUESTION "  Help")) OpenHelp("");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_COMPASS "  Take the tour"));
    if (ui::Button(ICON_FA_COMPASS "  Take the tour")) StartTour();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("appearance", "Appearance", ICON_FA_PALETTE);
    DrawAppearance(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("dice_rolls", "Dice rolls", ICON_FA_DICE_D20);
    {
        const char* targets[] = {ICON_FA_DESKTOP "  In the app", ICON_FA_DICE_D20 "  In TaleSpire"};
        if (ui::SegmentedControl("roll_target", targets, 2, &settings().rollTarget)) saveSettings();
        ImGui::Dummy(ImVec2(0, Px(ds::kSpace1)));
        ImGui::PushStyleColor(ImGuiCol_Text, palette().textMuted);
        ImGui::TextWrapped("In TaleSpire: dice buttons and dice links (Dice page, stat blocks, dice in notes, the "
                           "palette) open a talespire://dice link, so the dice land in TaleSpire's tray where your "
                           "players see them. Rolls are named (\"Goblin 2 Scimitar\"). Formulas TaleSpire can't "
                           "take (keep/drop, exploding, rerolls) and hidden GM rolls are rolled in the app. "
                           "Right-click a dice link, or use the button next to Roll, to roll in the other place "
                           "just once.");
        ImGui::PopStyleColor();
        ImGui::Spacing();
        if (ImGui::Checkbox("Show my rolls in the players' roll feed", &settings().shareDmRolls)) saveSettings();
        ui::Tooltip("The players' pages show the party's rolls. With this on, your rolls show there too (as \"DM\"), "
                    "except GM rolls (the eye toggle on the Dice page), which never do.");
    }
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("music_settings", "Music", ICON_FA_MUSIC);
    { // the Discord music bot's command, copied before a track's link (#473)
        ui::SectionLabel("Music bot command");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
        ImGui::InputTextWithHint("##music_bot_command", "e.g. /play", &settings().musicBotCommand);
        if (ImGui::IsItemDeactivatedAfterEdit()) saveSettings();
        ui::WrapText(palette().textMuted,
                     "Clicking a track on the Music tab copies this command, a space and the link, so you paste "
                     "it in Discord and press Enter. Leave it empty to copy the link alone.");
    }
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("cloud_pages", "Player pages anywhere", ICON_FA_CLOUD);
    DrawCloudSettings();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("player_links", "Player links", ICON_FA_LINK);
    DrawPlayerLinksSettings();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("talespire_symbiote", "TaleSpire Symbiote", ICON_FA_PLUG);
    DrawSymbioteSettings();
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
        ImGui::PushStyleColor(ImGuiCol_Text, palette().textMuted);
        ImGui::TextWrapped("Follows this setting: the monsters offered by the encounter tracker and the World page's "
                           "random encounters (the 2014 Monster Manual, or the 2024 one plus older monsters that "
                           "weren't reprinted), encounter difficulty, ancestry bonuses on the Ability Scores page "
                           "and NPC stat blocks. The Reference, Loot and Shops have their own edition filter "
                           "(both editions by default). Homebrew is offered in both.");
        ImGui::PopStyleColor();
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

    ui::BeginCard("move_share", "Move or share a campaign", ICON_FA_BOX_ARCHIVE);
    DrawMoveOrShare();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("backups", "Backups", ICON_FA_CLOCK_ROTATE_LEFT);
    DrawBackupSettings();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("vault_health", "Vault health", ICON_FA_STETHOSCOPE);
    DrawVaultHealth(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("shortcuts", "Keyboard shortcuts", ICON_FA_KEYBOARD);
    DrawShortcutSettings();
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("layout", "Layout & reset", ICON_FA_SLIDERS);
    DrawLayout(ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("about", "About", ICON_FA_CIRCLE_INFO);
    DrawAbout();
    DrawUpdateSettings(ctx);
    ui::EndCard();
}
} // namespace

void ShowWhatsNew() { WhatsNewForced() = true; }

void DrawChangelog(const std::vector<dnd::ChangelogEntry>& entries) { DrawChangelogEntries(entries); }

void DrawWhatsNewDialog(ToolContext& ctx) {
    static bool checked = false, open = false;
    static std::vector<dnd::ChangelogEntry> changes;
    if (!checked || WhatsNewForced()) {
        const std::string current = DND_APP_VERSION;
        const std::string seen = WhatsNewForced() ? "" : ctx.settings.lastSeenVersion;
        // A fresh install has nothing "new"; only an update shows the notice.
        if (WhatsNewForced() || (!seen.empty() && dnd::compareVersions(seen, current) < 0)) {
            changes = dnd::changesSince(Changelog(), seen, current);
            if (WhatsNewForced() && changes.size() > 1) changes.resize(1);
            open = !changes.empty();
        }
        if (!WhatsNewForced() && seen != current && current != "dev" && !IsScreenshotMode()) {
            ctx.settings.lastSeenVersion = current;
            saveSettings();
        }
        checked = true;
        WhatsNewForced() = false;
    }
    if (open) {
        ImGui::OpenPopup("What's new");
        open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(560 * ctx.dpiScale, 460 * ctx.dpiScale), ImGuiCond_Appearing);
    bool keepOpen = true; // the title bar's X
    if (!ImGui::BeginPopupModal("What's new", &keepOpen, ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::TextColored(palette().textMuted, "DnD Toolbox was updated to v%s.", DND_APP_VERSION);
    ImGui::BeginChild("changes", ImVec2(0, 0));
    DrawChangelogEntries(changes);
    ImGui::EndChild();
    // A click anywhere outside the window closes it too.
    const bool outside = ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                         !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows |
                                                 ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                         !ImGui::IsWindowAppearing();
    if (outside || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace MyApp
