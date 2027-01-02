// Application shell: sidebar navigation, top bar, status bar and the main content area,
// which shows either one tool page or a docking workspace with several tools.

#include "ui/application.h"
#include "ui/application_internal.h"
#include "ui/cloud_sync.h"
#include "ui/internet_share.h"
#include "ui/note_ids.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"

#include "core/help.h"
#include "core/nav_history.h"
#include "core/rng.h"
#include "core/text.h"
#include "core/themes.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/app_update.h"
#include "ui/autosave.h"
#include "ui/backups.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/help_panel.h"
#include "ui/history.h"
#include "ui/setup_window.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/tour.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder API

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif

namespace MyApp {

namespace app {

void DrawQuickToolsPage(ToolContext& ctx);
void goTo(AppState& app, const char* id);

AppState& state() {
    static AppState s = [] {
        AppState a;
        a.pages = {
            {"home", ICON_FA_HOUSE, "Home", "Your DM toolbox at a glance", DrawHomePage, false},
            {"campaign", ICON_FA_BOOK_ATLAS, "Campaign", "Party, saved encounters and loot log in your Obsidian vault",
             DrawCampaignPage, false},
            {"characters", ICON_FA_USERS, "Characters", "Character sheets for the party: stats, rolls, spells and gear",
             DrawCharactersPage, false},
            {"session", ICON_FA_CLIPBOARD_LIST, "Session",
             "Tonight: session note, prep, planned NPCs and places, encounters, hooks and the timer", DrawSessionPage,
             true},
            {"notes", ICON_FA_NOTE_STICKY, "Notes", "Browse, search and read your Obsidian vault", DrawNotesPage, true},
            {"world", ICON_FA_EARTH_AMERICAS, "World",
             "Random encounters, weather, travel, calendar, maps and the world timeline", DrawWorldPage},
            {"tables", ICON_FA_TABLE_LIST, "Tables", "Roll on your vault tables, 5etools tables and tables you make",
             DrawTablesPage},
            {"reference", ICON_FA_BOOK, "Reference", "Spells, items, monsters, rules and character options",
             DrawReferencePage},
            {"homebrew", ICON_FA_FLASK, "Homebrew",
             "Your world's own monsters, items, spells, feats, classes, species and backgrounds, and homebrew to "
             "download",
             DrawHomebrewPage},
            {"quicktools", ICON_FA_TOOLBOX, "Quick Tools",
             "Dice, DCs, abilities, spells, names, NPCs, loot, shops, slabs, music and the NPC graph",
             DrawQuickToolsPage},
            {"dice", ICON_FA_DICE, "Dice Roller", "Any formula, advantage, macros, statistics and note tables",
             DrawDicePage},
            {"dc", ICON_FA_DICE_D20, "DC Randomizer", "Roll a difficulty class for any challenge", DrawDCPage},
            {"abilities", ICON_FA_DUMBBELL, "Ability Scores",
             "Roll, point-buy or assign the standard array, with bonuses", DrawAbilityPage},
            {"spells", ICON_FA_BOOK_OPEN, "Spells", "Manage spell lists and prepare spells at random", DrawSpellPage},
            {"names", ICON_FA_SIGNATURE, "Names", "Names for NPCs, places and last-minute characters", DrawNamePage},
            {"npcs", ICON_FA_USER_SECRET, "NPCs", "Quick NPCs with personality, a stat block and a vault note",
             DrawNpcPage},
            {"encounter", ICON_FA_KHANDA, "Encounter", "Initiative, turns, hit points and conditions",
             DrawEncounterPage},
            {"maps", ICON_FA_MAP, "Maps", "Battle maps with walls and rooms, and world maps you paint yourself",
             DrawMapsPage},
            {"loot", ICON_FA_COINS, "Loot", "Treasure for individual monsters and hoards", DrawLootPage},
            {"shops", ICON_FA_STORE, "Shops", "Merchant stock by settlement, with prices, haggling and a shopkeeper",
             DrawShopPage},
            {"slabs", ICON_FA_CUBES, "Slabs", "Your TaleSpire builds: search them and copy one to paste in TaleSpire",
             DrawSlabsPage},
            {"music", ICON_FA_MUSIC, "Music", "Tracks from your Music note by scene, with links for the music bot",
             DrawMusicPage},
            {"relations", ICON_FA_DIAGRAM_PROJECT, "NPC graph",
             "Who knows, hates or owes whom, from the links and Relationships sections of your NPC notes",
             DrawRelationsPage},
            {"reports", ICON_FA_BUG, "Reports",
             "Problem reports from you and the players, each with its status and GitHub issue", DrawReportsPage},
            {"gallery", ICON_FA_SWATCHBOOK, "Widget gallery", "Every shared widget (developer page)", DrawGalleryPage,
             false, false, false, true},
        };
        a.settingsPage = {"settings", ICON_FA_GEAR, "Settings", "Appearance and data sources", DrawSettingsPage, false};
        for (Page& p : a.pages) {
            p.inWorkspace = !std::strcmp(p.id, "dc") || !std::strcmp(p.id, "abilities") ||
                            !std::strcmp(p.id, "encounter") || !std::strcmp(p.id, "loot");
            static const char* const quickTools[] = {"dice", "dc",    "abilities", "spells", "names",    "npcs",
                                                     "loot", "shops", "slabs",     "music",  "relations"};
            p.quickTool = std::any_of(std::begin(quickTools), std::end(quickTools),
                                      [&p](const char* id) { return !std::strcmp(p.id, id); });
        }
        return a;
    }();
    return s;
}

// Sidebar entries: Quick Tools on a single page, its tools one by one in workspace mode.
bool listedInSidebar(const AppState& app, const Page& page) {
    if (page.hidden) return false;
    if (page.quickTool) return app.workspace;
    if (!std::strcmp(page.id, "quicktools")) return !app.workspace;
    return true;
}

// Pages with Ctrl+number shortcuts (the single-page list, so the numbers never shift).
bool hasPageShortcut(const Page& page) { return !page.hidden && !page.quickTool; }

Page* findPage(const std::string& id) {
    AppState& app = state();
    if (id == app.settingsPage.id) return &app.settingsPage;
    for (Page& p : app.pages)
        if (id == p.id) return &p;
    return nullptr;
}

ImU32 col(const ImVec4& c) { return ImGui::GetColorU32(c); }

std::string workspaceWindowName(const Page& page) {
    return std::string(page.icon) + "  " + page.label + "###ws_" + page.id;
}

void BuildWorkspaceLayout(AppState& app, ImGuiID dockspace, const ImVec2& size) {
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, size);
    ImGuiID left = 0, right = 0;
    ImGui::DockBuilderSplitNode(dockspace, ImGuiDir_Left, 0.6f, &left, &right);
    ImGuiID rightTop = 0, rightBottom = 0;
    ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.5f, &rightTop, &rightBottom);
    for (const Page& page : app.pages) {
        const std::string id = page.id;
        const ImGuiID target = id == "encounter" || id == "spells" || id == "names" ? left
                               : id == "loot"                                       ? rightBottom
                                                                                    : rightTop;
        ImGui::DockBuilderDockWindow(workspaceWindowName(page).c_str(), target);
    }
    ImGui::DockBuilderFinish(dockspace);
}

void DrawWorkspace(AppState& app, ToolContext& ctx) {
    const ImGuiID dockspace = ImGui::GetID("##workspace_dockspace");
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (app.resetWorkspaceLayout || ImGui::DockBuilderGetNode(dockspace) == nullptr) {
        BuildWorkspaceLayout(app, dockspace, size);
        app.resetWorkspaceLayout = false;
    }
    ImGui::DockSpace(dockspace, size);

    // Every page can be a workspace tab ("poppable" is only about separate OS windows).
    for (Page& page : app.pages) {
        if (!page.inWorkspace || page.poppedOut || page.hidden) continue;
        ImGui::SetNextWindowDockID(dockspace, ImGuiCond_FirstUseEver);
        if (page.focusTab > 0) {
            ImGui::SetNextWindowFocus();
            --page.focusTab;
        }
        if (ImGui::Begin(workspaceWindowName(page).c_str(), &page.inWorkspace)) page.draw(ctx);
        ImGui::End();
    }
}

// The quick tools as tabs (in page order: rolling, people, treasure); the last tab is remembered across launches.
} // namespace app

using namespace app;

std::vector<PageInfo> ListedPages() {
    std::vector<PageInfo> out;
    for (const auto& page : state().pages)
        if (!page.hidden) out.push_back({page.id, page.icon, page.label, page.subtitle});
    return out;
}

namespace app {

void DrawQuickToolsPage(ToolContext& ctx) {
    AppState& app = state();
    dnd::Settings& prefs = settings();
    const auto tabName = [](const Page& page) {
        return !std::strcmp(page.id, "dice")        ? "Dice"
               : !std::strcmp(page.id, "dc")        ? "DC"
               : !std::strcmp(page.id, "abilities") ? "Abilities"
                                                    : page.label;
    };
    // Icons only (the name on hover) when the named tabs don't fit the width, rather than cut names.
    std::vector<std::string> names;
    for (const Page& page : app.pages)
        if (page.quickTool) names.push_back(std::string(page.icon) + "  " + tabName(page));
    const bool iconsOnly = !ui::TabNamesFit(names);
    if (!ImGui::BeginTabBar("##quicktools", ImGuiTabBarFlags_FittingPolicyMixed)) return;
    const bool selecting = app.selectQuickTab;
    for (Page& page : app.pages) {
        if (!page.quickTool) continue;
        const ImGuiTabItemFlags flags = selecting && prefs.quickToolsTab == page.id ? ImGuiTabItemFlags_SetSelected : 0;
        const bool open =
            ui::TabItem(page.icon, tabName(page), (std::string("qt_") + page.id).c_str(), iconsOnly, flags);
        if (!open) continue;
        if (!selecting && prefs.quickToolsTab != page.id) {
            prefs.quickToolsTab = page.id;
            saveSettings();
        }
        ImGui::Spacing();
        ImGui::BeginChild(("##qt_page_" + std::string(page.id)).c_str(), ImVec2(0, 0), ImGuiChildFlags_None);
        page.draw(ctx);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    app.selectQuickTab = false;
    ImGui::EndTabBar();
}

void DrawPageContent(AppState& app, Page& page, ToolContext& ctx) {
    if (page.poppedOut) {
        const Palette& p = palette();
        ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 4));
        ImGui::TextColored(p.textMuted, ICON_FA_UP_RIGHT_FROM_SQUARE "  %s is open in its own window.", page.label);
        if (ui::Button(ICON_FA_DOWN_LEFT_AND_UP_RIGHT_TO_CENTER "  Bring it back here")) page.poppedOut = false;
        return;
    }
    ImGui::BeginChild(("##page_" + std::string(page.id)).c_str(), ImVec2(0, 0), ImGuiChildFlags_None);
    page.draw(ctx);
    ImGui::EndChild();
    (void)app;
}

void DrawMainArea(AppState& app, ToolContext& ctx, const ImVec2& pos, const ImVec2& size) {
    if (const Page* tool = findPage(app.current); tool && tool->quickTool) goTo(app, tool->id);
    Page* page = findPage(app.current);
    if (!page) {
        app.current = "home";
        page = findPage(app.current);
    }

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, MapMakerFills() ? ImVec2(10, 10) : ImVec2(24, 18));
    ImGui::Begin("##main", nullptr, kHostFlags);
    ImGui::PopStyleVar(3);

    if (MapMakerFills()) { // only the map editor (#260)
        DrawMapMaker(ctx);
        ImGui::End();
        return;
    }
    DrawTopBar(app, page);
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 4));

    if (app.workspace)
        DrawWorkspace(app, ctx);
    else
        DrawPageContent(app, *page, ctx);

    ImGui::End();
}

void DrawStatusBar(const ImVec2& pos, const ImVec2& size) {
    const Palette& p = palette();
    FiveToolsStore& data = fiveTools();

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 3));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##statusbar", nullptr, kHostFlags);

    // Data status dot + summary.
    const bool loaded = data.hasSpells() || data.hasLoot();
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const float r = ImGui::GetFontSize() * 0.22f;
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(cursor.x + r, cursor.y + ImGui::GetFontSize() * 0.55f), r,
                                                col(loaded ? p.success : (data.attempted ? p.warning : p.textMuted)));
    ImGui::Dummy(ImVec2(r * 2 + 4, 0));
    ImGui::SameLine();
    if (const auto st = dataUpdater().status(); dataUpdater().running())
        ImGui::TextColored(p.textMuted, ICON_FA_DOWNLOAD "  5etools: %s",
                           st.total > 0
                               ? (std::to_string(st.done) + " / " + std::to_string(st.total) + " files").c_str()
                               : "checking for updates");
    else if (data.loading()) {
        ImGui::TextColored(p.textMuted, "Loading 5etools %s", data.step().c_str());
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetFontSize() * 0.3f);
        ImGui::ProgressBar(static_cast<float>(data.progress()) / 100.0f,
                           ImVec2(ImGui::GetFontSize() * 6, ImGui::GetFontSize() * 0.5f), "");
    } else if (!data.attempted)
        ImGui::TextColored(p.textMuted, "5etools data not loaded yet");
    else if (loaded)
        ImGui::TextColored(p.textMuted, "5etools: %zu spells, %zu items, %zu monsters", data.data.spells.size(),
                           data.hasItems() ? data.data.items->items.size() : 0, data.data.monsters.size());
    else
        ImGui::TextColored(p.warning, "5etools data not found - see Settings");
    if (campaigns().active()) {
        ImGui::SameLine(0, 24);
        ui::FitTextColored(p.textMuted, ICON_FA_BOOK_ATLAS "  " + campaigns().campaign->name(),
                           std::max(ImGui::GetFontSize() * 2, ImGui::GetContentRegionAvail().x));
    }
    if (SymbioteListening()) {
        ImGui::SameLine(0, 24);
        DrawSymbioteStatus();
    }
    DrawUpdateStatus();
    if (const std::string problem = BackupProblem(); !problem.empty()) {
        ImGui::SameLine(0, 24);
        ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  Backups stopped");
        ui::Tooltip(
            ("Your files are still saved, but no earlier versions are kept: " + problem + ". See Settings > Backups.")
                .c_str());
    }

    // Now playing (#472) and the ambience (#338) take the room up to the version; the settings folder steps aside
    // while they show.
    const bool music = NowPlayingActive() || AmbienceLayersPlaying() > 0;
    constexpr float kNowPlayingEm = 12.0f; // the least room for a track: a few letters of its name and its buttons
    const float lineY = ImGui::GetCursorStartPos().y; // the buttons shouldn't push the version down
    const float leftEnd = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 24.0f;
    const auto startOf = [](const std::string& text) {
        return ImGui::GetWindowWidth() - ImGui::CalcTextSize(text.c_str()).x - 12.0f;
    };
    const std::string version = "v" DND_APP_VERSION,
                      withFolder = "Settings: " + dnd::userConfigDir() + "    " + version;
    const std::string right = music || startOf(withFolder) < leftEnd ? version : withFolder;
    const float rightX = startOf(right);
    if (AmbienceLayersPlaying() > 0) {
        // The ambience gets up to a third of the room when a track shows too, never squeezing the track's buttons;
        // with too little room the track wins (the Music tab still shows the ambience).
        ImGui::SameLine(0, 24); // measured from here (a new line's cursor starts at its left)
        const float em = ImGui::GetFontSize(), room = rightX - ImGui::GetCursorPosX();
        const float width = NowPlayingActive() ? std::min(room / 3, room - 24.0f - em * kNowPlayingEm) : room;
        if (width > em * 4) {
            DrawAmbienceStatus(width);
            ImGui::GetCurrentWindow()->DC.PrevLineTextBaseOffset = 0; // keep the track's text on the bar's line
        }
    }
    if (NowPlayingActive()) {
        ImGui::SameLine(0, 24);
        if (const float room = rightX - ImGui::GetCursorPosX(); room > ImGui::GetFontSize() * kNowPlayingEm)
            DrawNowPlaying(room);
    }
    // Drawn at the line's top: text after framed buttons on a line is moved down to their label.
    const ImVec2 win = ImGui::GetWindowPos();
    if (rightX >= leftEnd)
        ImGui::GetWindowDrawList()->AddText(ImVec2(win.x + rightX, win.y + lineY), col(p.textMuted), right.c_str());

    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

void DrawPoppedOutWindows(AppState& app, ToolContext& ctx) {
    for (Page& page : app.pages) {
        if (!page.poppedOut || (MapMakerFills() && !std::strcmp(page.id, "maps"))) continue;
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, ImGui::GetFontSize() * 30), ImGuiCond_FirstUseEver);
        const std::string name = std::string(page.icon) + "  " + page.label + "###pop_" + page.id;
        if (ImGui::Begin(name.c_str(), &page.poppedOut)) page.draw(ctx);
        ImGui::End();
    }
}

// Sample results for every tool, used by --demo.
void RunDemo(ToolContext& ctx) {
    QuickRollDC(ctx, 1);
    QuickRollDC(ctx, 4);
    QuickRollDC(ctx, 2);
    QuickRollAbilities(ctx);
    QuickGenerateNames(ctx);
    DemoEncounter(ctx);
    DemoLoot(ctx);
    DemoDice(ctx);
    DemoNpc(ctx);
    DemoShop(ctx);
    DemoReference();
    DemoTables(ctx);
    DemoWorld(ctx);
}

std::string& pendingPage() {
    static std::string id;
    return id;
}

// Shows a page: in workspace mode as a (focused) tab, otherwise as the current page.
// Settings isn't a workspace tab, so it always leaves the workspace.
void goTo(AppState& app, const char* id) {
    LeaveSetup();
    if (std::strcmp(id, "maps") != 0) MapMakerLeave();
    // Quick Tools in workspace mode: the tool from its last tab.
    if (app.workspace && !std::strcmp(id, "quicktools")) id = settings().quickToolsTab.c_str();
    const Page* target = findPage(id);
    if (!app.workspace && target && target->quickTool) { // a tab on the Quick Tools page
        if (settings().quickToolsTab != id) {
            settings().quickToolsTab = id;
            saveSettings();
        }
        app.selectQuickTab = true;
        app.current = "quicktools";
        return;
    }
    if (app.workspace)
        for (Page& page : app.pages)
            if (!page.hidden && !std::strcmp(page.id, id)) {
                page.inWorkspace = true;
                page.poppedOut = false;
                page.focusTab = 3;
                return;
            }
    app.workspace = false;
    app.current = id;
}

void setZoom(AppState& app, float zoom) {
    zoom = std::clamp(zoom, 0.8f, 1.5f);
    if (std::fabs(zoom - settings().fontScale) < 0.001f) return;
    settings().fontScale = zoom;
    ImGui::GetStyle().FontScaleMain = zoom;
    ApplyTheme(settings().theme, app.dpiScale);
    saveSettings();
    Toast("Zoom " + std::to_string(static_cast<int>(std::lround(zoom * 100))) + "%", ToastKind::Info);
}

void setTheme(AppState& app, const std::string& theme) {
    settings().theme = theme;
    ApplyTheme(theme, app.dpiScale);
    saveSettings();
}

// The app page whose help the ? button and F1 open.
std::string helpTopic(const AppState& app) {
    if (SetupOpen()) return SetupHelpTopic();
    if (MapMakerFills()) return "worldmaps";
    if (app.workspace) return "workspace";
    if (app.current == "maps" && WorldMapsShown()) return "worldmaps";
    return app.current == "quicktools" ? settings().quickToolsTab : app.current;
}

// Global keyboard shortcuts (work from any page).
void HandleShortcuts(AppState& app) {
    if (ShortcutPressed("palette")) OpenCommandPalette();
    if (ShortcutPressed("history")) HistoryDrawerOpen() = !HistoryDrawerOpen();
    if (ShortcutPressed("sidebar")) ToggleSidebar();
    if (ShortcutPressed("settings")) goTo(app, "settings");
    if (ShortcutPressed("workspace")) app.workspace = !app.workspace;
    if (ShortcutPressed("help")) ToggleHelpFor(helpTopic(app));
    if (ShortcutPressed("shortcuts")) OpenHelp("shortcuts");
    // Undo the last delete (#455); text fields keep Ctrl+Z for their own undo.
    if (!ImGui::GetIO().WantTextInput && ShortcutPressed("undo") && !MapMakerUndo() && !UndoLastDelete())
        Toast("Nothing to undo", ToastKind::Info);
    // Zoom (#406); the keypad's + and - work too.
    const ImGuiIO& zio = ImGui::GetIO();
    const bool ctrlOnly = zio.KeyCtrl && !zio.KeyAlt;
    if (ShortcutPressed("zoomIn") || (ctrlOnly && ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false)))
        setZoom(app, dnd::zoomStep(settings().fontScale, 1));
    if (ShortcutPressed("zoomOut") || (ctrlOnly && ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false)))
        setZoom(app, dnd::zoomStep(settings().fontScale, -1));
    if (ShortcutPressed("zoomReset") || (ctrlOnly && ImGui::IsKeyPressed(ImGuiKey_Keypad0, false))) setZoom(app, 1.0f);
    if (ShortcutPressed("back")) goBack(app);
    if (ShortcutPressed("forward")) goForward(app);
    // The mouse's side buttons (GLFW buttons 4 and 5).
    if (ImGui::IsMouseClicked(3)) goBack(app);
    if (ImGui::IsMouseClicked(4)) goForward(app);
    if (ShortcutPressed("fullscreen")) RequestFullscreenToggle();
    // Esc leaves fullscreen unless a popup or text field wants it.
    if (IsFullscreen() && !MapMakerTookEsc() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) &&
        !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        RequestFullscreenToggle();
    int visible = 0;
    for (const Page& page : app.pages) {
        if (!hasPageShortcut(page)) continue;
        // "Sidebar page N" (Ctrl+1 ... Ctrl+9, then Ctrl+0 for the tenth page by default).
        if (visible < 10 && ShortcutPressed(("page" + std::to_string(visible + 1)).c_str())) goTo(app, page.id);
        ++visible;
    }
}

// What the command palette finds besides commands (#456): notes ("n:"), characters ("c:") and reference entries
// ("s:", "i:", "m:", "spell:"...). Without a prefix, 2+ letters look in all of them.
std::vector<Command> PaletteLookups(ToolContext& ctx, const std::string& rawQuery) {
    std::vector<Command> out;
    std::string query = dnd::trim(rawQuery), prefix;
    if (const auto colon = query.find(':'); colon <= 10) { // npos is never <= 10
        prefix = dnd::toLower(dnd::trim(query.substr(0, colon)));
        if (prefix == "n" || prefix == "note" || prefix == "c" || prefix == "character")
            query = dnd::trim(query.substr(colon + 1));
    }
    const bool notesOnly = prefix == "n" || prefix == "note", charsOnly = prefix == "c" || prefix == "character";
    const bool any = prefix.empty();
    if (query.size() < (any ? 2u : 1u)) return out;
    // Best matches first: exact, starts with, contains, then fuzzy.
    const auto rank = [&query](const std::string& name) {
        const std::string n = dnd::toLower(name), q = dnd::toLower(query);
        if (n == q) return 1000;
        if (n.rfind(q, 0) == 0) return 900 - static_cast<int>(n.size());
        if (n.find(q) != std::string::npos) return 800 - static_cast<int>(n.size());
        const int fuzzy = dnd::fuzzyScore(name, query);
        return fuzzy >= 0 ? std::min(fuzzy, 700) : -1;
    };
    if ((any || charsOnly) && campaigns().active()) {
        std::vector<std::pair<int, std::string>> hits;
        for (const auto& name : CampaignCharacterNames())
            if (const int r = rank(name); r >= (any ? 800 : 0)) hits.emplace_back(r, name);
        std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < hits.size() && i < (any ? 3u : 12u); ++i)
            out.push_back({ICON_FA_USER "  " + hits[i].second, "Character", [&ctx, name = hits[i].second] {
                               OpenCharacterSheet(name);
                               ctx.navigate("characters");
                           }});
    }
    if ((any || notesOnly) && vaultStore().ready()) {
        std::vector<std::pair<int, const dnd::VaultNote*>> hits;
        for (const auto& n : vaultStore().index().notes()) {
            if (n.folder == "Templates" || n.folder.rfind("Templates/", 0) == 0 || !InShownWorld(n.path)) continue;
            if (const int r = rank(n.title); r >= (any ? 800 : 0)) hits.emplace_back(r, &n);
        }
        std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < hits.size() && i < (any ? 5u : 12u); ++i)
            out.push_back({ICON_FA_FILE_LINES "  " + hits[i].second->title, "Note",
                           [&ctx, path = hits[i].second->path] { OpenNoteInBrowser(ctx, path); }});
    }
    if (!notesOnly && !charsOnly)
        for (const auto& [label, link] : ReferenceLookups(rawQuery, any ? 5 : 12)) {
            // "Look up Fireball  (spell, XPHB)" -> "Fireball  (XPHB)" with the kind on the right.
            std::string name = label, kind = "Reference";
            if (name.rfind("Look up ", 0) == 0) name = name.substr(8);
            if (const auto open = name.rfind("  ("); open != std::string::npos) {
                const std::string inside = name.substr(open + 3, name.size() - open - 4);
                const auto comma = inside.find(", ");
                kind = comma == std::string::npos ? inside : inside.substr(0, comma);
                if (!kind.empty()) kind[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(kind[0])));
                name =
                    name.substr(0, open) + (comma == std::string::npos ? "" : "  (" + inside.substr(comma + 2) + ")");
            }
            out.push_back({ICON_FA_BOOK "  " + name, kind, [link = link] { OpenReferenceLink(link); }});
        }
    if (any)
        for (const auto& hit : dnd::searchHelp(rawQuery, 3))
            out.push_back({ICON_FA_CIRCLE_QUESTION "  " + hit.title, "Help", [link = hit.link] { OpenHelp(link); }});
    return out;
}

std::vector<Command> BuildCommands(AppState& app, ToolContext& ctx) {
    std::vector<Command> commands;
    int visible = 0;
    for (const Page& page : app.pages) {
        if (page.hidden) continue;
        const bool shortcut = hasPageShortcut(page);
        if (shortcut) ++visible;
        const char* id = page.id;
        commands.push_back(
            {std::string("Go to ") + page.label,
             shortcut && visible <= 10 ? ShortcutLabel(("page" + std::to_string(visible)).c_str()) : std::string(),
             [&app, id] { goTo(app, id); }});
    }
    if (vaultStore().ready()) commands.push_back({"New world", "", [] { OpenNewWorldDialog(); }});
    commands.push_back({"New vault", "", [] { OpenNewVaultDialog(); }});
    if (vaultStore().ready())
        commands.push_back({"Save vault as a template", "", [] { OpenSaveVaultTemplateDialog(); }});
    commands.push_back({"Open settings", ShortcutLabel("settings"), [&app] { goTo(app, "settings"); }});
    commands.push_back({"Report a problem", "", [&app] { OpenProblemReport(app.current); }});
    const char* difficulties[] = {"Easy", "Average", "Moderate", "Hard", "Very Hard", "Impossible"};
    for (int i = 0; i < 6; ++i)
        commands.push_back({std::string("Roll ") + difficulties[i] + " DC", "", [&ctx, &app, i] {
                                QuickRollDC(ctx, i);
                                goTo(app, "dc");
                            }});
    commands.push_back({"Roll ability scores", "", [&ctx, &app] {
                            QuickRollAbilities(ctx);
                            goTo(app, "abilities");
                        }});
    commands.push_back({"Generate names", "", [&ctx, &app] {
                            QuickGenerateNames(ctx);
                            goTo(app, "names");
                        }});
    commands.push_back({"Generate individual loot", "", [&ctx, &app] {
                            QuickGenerateLoot(ctx, false);
                            goTo(app, "loot");
                        }});
    commands.push_back({"Generate treasure hoard", "", [&ctx, &app] {
                            QuickGenerateLoot(ctx, true);
                            goTo(app, "loot");
                        }});
    commands.push_back({"Encounter: add monster", "", [&app] {
                            goTo(app, "encounter");
                            OpenMonsterPicker();
                        }});
    commands.push_back({"Encounter: next turn", ShortcutLabel("encounter.next"), [] {
                            if (!EncounterNextTurn()) Toast("Combat hasn't started", ToastKind::Warning);
                        }});
    commands.push_back({"Encounter: previous turn", ShortcutLabel("encounter.previous"), [] {
                            if (!EncounterPreviousTurn()) Toast("Combat hasn't started", ToastKind::Warning);
                        }});
    commands.push_back(
        {"Toggle roll history", ShortcutLabel("history"), [] { HistoryDrawerOpen() = !HistoryDrawerOpen(); }});
    commands.push_back(
        {"Toggle workspace mode", ShortcutLabel("workspace"), [&app] { app.workspace = !app.workspace; }});
    commands.push_back({"Reset workspace layout", "", [&app] {
                            app.workspace = true;
                            app.resetWorkspaceLayout = true;
                        }});
    commands.push_back({"Collapse / expand sidebar", ShortcutLabel("sidebar"), [] { ToggleSidebar(); }});
    for (const auto& t : dnd::themes()) { // every theme in the library (#424)
        const std::string id = t.id;
        commands.push_back({std::string("Theme: ") + t.name, "", [&app, id] { setTheme(app, id); }});
    }
    commands.push_back({"Reload 5etools data", "", [&ctx] { ctx.data.load(true); }});
    commands.push_back({"Set up DnD Toolbox", "Setup", [] { OpenSetup(); }});
    commands.push_back({"Take the tour", "Help", [] { StartTour(); }});
    commands.push_back({"Toggle fullscreen", "F11", [] { RequestFullscreenToggle(); }});
    commands.push_back({"Keyboard shortcuts", ShortcutLabel("shortcuts"), [] { OpenHelp("shortcuts"); }});
    commands.push_back({"Help", ShortcutLabel("help"), [] { OpenHelp(""); }});
    return commands;
}

} // namespace app

void RequestWorkspaceReset() { state().resetWorkspaceLayout = true; }

namespace {
// Frames left before --show toasts shows sample toasts (after the data has loaded; 0 = none).
int& demoToastsFrame() {
    static int frames = 0;
    return frames;
}

bool& screenshotFlag() {
    static bool flag = false;
    return flag;
}
} // namespace

bool IsScreenshotMode() { return screenshotFlag(); }

void Configure(const LaunchOptions& options, float dpiScale) {
    screenshotFlag() = options.screenshotMode;
    AppState& app = state();
    app.dpiScale = dpiScale;
    if (!options.page.empty() && findPage(options.page)) goTo(app, options.page.c_str());
    if (options.page == "workspace") app.workspace = true;
    if (!options.demo) LoadSession(); // demo screenshots start from a clean slate
    campaigns().ensureOpened();
    if (!options.note.empty()) SelectNoteForBrowser(options.note);
    app.runDemo = options.demo;
    if (options.show == "history") HistoryDrawerOpen() = true;
    if (options.show == "whispers") WhispersOpen() = true;
    if (options.show == "calendar-editor") OpenCalendarEditor();
    if (options.show == "calendar-holidays") OpenCalendarEditor(2);
    if (options.show.rfind("relations:", 0) == 0) SelectRelationsNote(options.show.substr(10));
    if (options.show == "palette") OpenCommandPalette();
    if (options.show == "shortcuts") OpenHelp("shortcuts");
    if (options.show.rfind("help", 0) == 0) OpenHelp(options.show.size() > 5 ? options.show.substr(5) : "");
    if (options.show == "whatsnew") ShowWhatsNew();
    if (options.show == "playerview") PlayerViewOpen() = true;
    if (options.show == "playerview-controls" || options.show == "sharing") openPlayerViewControls() = 4;
    if (options.show == "sharing" || options.show == "invite") StartPlayerViewSharing();
    if (options.show == "invite") OpenInviteDialog();
    if (options.show == "party") OpenPartyOverview();
    if (options.show == "setups") OpenEncounterSetups();
    if (options.show == "toasts") demoToastsFrame() = 30; // the style guide's toasts, for screenshots
    if (options.show.rfind("tab:", 0) == 0) OpenSheetTab(options.show.substr(4));
    if (options.show == "sheet-look") SheetLookToOpen() = true;
    if (options.show == "timeline") RequestWorldTimeline();
    if (options.show.rfind("battlemap:", 0) == 0) {
        std::string rest = options.show.substr(10);
        // "...+playerview": the map shown to players too, with the Player View open (#504).
        if (const auto plus = rest.rfind("+playerview"); plus != std::string::npos && plus + 11 == rest.size()) {
            rest.resize(plus);
            BattleMapShown() = true;
            PlayerViewOpen() = true;
        }
        const auto colon = rest.find(':');
        ShowBattleMap(rest.substr(0, colon), colon == std::string::npos ? "" : rest.substr(colon + 1));
    }
    if (options.show.rfind("maps:", 0) == 0) { // the Maps page (#513)
        const std::string rest = options.show.substr(5);
        const auto colon = rest.find(':');
        RequestMapsOpen(rest.substr(0, colon), colon == std::string::npos ? "" : rest.substr(colon + 1));
    }
    if (options.show.rfind("worldmap:", 0) == 0) { // the map maker (#260)
        const std::string rest = options.show.substr(9);
        const auto colon = rest.find(':');
        RequestWorldMapOpen(rest.substr(0, colon), colon == std::string::npos ? "" : rest.substr(colon + 1));
    }
    if (options.show.rfind("export", 0) == 0 || options.show.rfind("import", 0) == 0) ShowMoveOrShare(options.show);
    if (options.show.rfind("backups", 0) == 0) ShowBackups(options.show.size() > 8 ? options.show.substr(8) : "");
    if (options.show == "new-campaign") OpenNewCampaignDialog();
    if (options.show == "new-world") OpenNewWorldDialog();
    if (options.show == "note-ids") OpenNoteIdsWindow();
    if (options.show.rfind("setup", 0) == 0)
        OpenSetup(options.show.size() > 6 ? std::atoi(options.show.c_str() + 6) - 1 : 0);
    if (options.show.rfind("setup-cloud", 0) == 0) // "setup-cloud:3" = its third page
        OpenSetupCloudGuide(options.show.size() > 12 ? std::atoi(options.show.c_str() + 12) - 1 : 0);
    if (options.show == "tour") OfferTour();
    if (options.show.rfind("tour:", 0) == 0) StartTour(std::atoi(options.show.c_str() + 5));
    if (options.show == "new-vault") OpenNewVaultDialog();
    if (options.show == "save-vault-template") OpenSaveVaultTemplateDialog();
    if (options.show == "timeline-today") RequestWorldTimeline("", true);
    if (options.show.rfind("timeline:", 0) == 0) RequestWorldTimeline(options.show.substr(9));
    if (options.show.rfind("note:", 0) == 0) { // note:<path>#<heading>
        const std::string target = options.show.substr(5);
        const auto hash = target.find('#');
        SelectNoteForBrowser(target.substr(0, hash), hash == std::string::npos ? "" : target.substr(hash + 1));
    }
    if (options.show.rfind("handout:", 0) == 0) ShowHandout(options.show.substr(8));
    if (options.show.rfind("ref:", 0) == 0) OpenReferenceLink(options.show.substr(4));
    if (options.show.rfind("homebrew", 0) == 0)
        ShowHomebrewBrowser(options.show.size() > 9 ? options.show.substr(9) : "");
    if (options.show.rfind("reorganize", 0) == 0) {
        std::vector<std::string> tick;
        if (options.show.size() > 11)
            for (std::size_t start = 11; start <= options.show.size();) {
                const auto comma = options.show.find(',', start);
                tick.push_back(
                    options.show.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        OpenReorganizeWindow(tick);
    }
    if (options.show.rfind("maproute", 0) == 0) OpenMapRoute(options.show.size() > 9 ? options.show.substr(9) : "");
    if (options.show.rfind("ref:", 0) == 0) QueueReferenceLink(options.show.substr(4));
    if (options.show.rfind("monsters", 0) == 0)
        OpenMonsterPicker(options.show.size() > 9 ? options.show.substr(9) : "");
    if (options.openAllTools || options.demo) // also load 5etools data up front so screenshots show it
        fiveTools().ensureLoaded();
}

void RenderUI() {
    AppState& app = state();
    ToolContext ctx{app.rng, fiveTools(), settings(), app.dpiScale * ImGui::GetStyle().FontScaleMain,
                    [&app](const char* id) { goTo(app, id); }};
    if (!pendingPage().empty()) {
        const std::string id = pendingPage();
        pendingPage().clear();
        goTo(app, id.c_str());
    }

    vaultStore().tick();
    campaigns().tickVault();
    BackupsTick();
    TickMusicCues();
    TickAmbience();

    if (app.runDemo) {
        app.runDemo = false;
        RunDemo(ctx);
    }

    if (TakeTourHome()) {
        LeaveSetup();
        MapMakerLeave();
        app.workspace = false;
        app.current = "home";
    }

    if (static bool was = app.workspace; std::exchange(was, app.workspace) != app.workspace) MapMakerLeave();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (static bool first = true; std::exchange(first, false)) OpenSetupOnFirstStart();
    const bool setup = SetupOpen();
    const bool fills = setup || MapMakerFills(); // an open map hides the sidebar and the page title (#260, #543)
    const float statusHeight = setup ? 0.0f : ImGui::GetFontSize() + 8.0f;
    const float sidebarWidth = fills ? 0.0f : ImGui::GetFontSize() * (SidebarCollapsed() ? 3.6f : 13.0f);
    const bool customFrame = CustomFrameActive() && !IsFullscreen();
    const float titleHeight = customFrame ? std::round(ImGui::GetFontSize() * 2.0f) : 0.0f;
    if (customFrame) {
        ImGui::SetNextWindowViewport(vp->ID);
        DrawTitleBar(vp->WorkPos, ImVec2(vp->WorkSize.x, titleHeight));
    }
    const ImVec2 origin(vp->WorkPos.x, vp->WorkPos.y + titleHeight), full(vp->WorkSize.x, vp->WorkSize.y - titleHeight);

    if (!fills) {
        ImGui::SetNextWindowViewport(vp->ID);
        DrawSidebar(app, origin, ImVec2(sidebarWidth, full.y - statusHeight));
    }
    ImGui::SetNextWindowViewport(vp->ID);
    const float beside = full.x - sidebarWidth;
    const ImVec2 mainPos(origin.x + sidebarWidth, origin.y),
        mainSize(beside - HelpPanelWidth(beside), full.y - statusHeight);
    if (setup)
        DrawSetupWindow(mainPos, mainSize);
    else
        DrawMainArea(app, ctx, mainPos, mainSize);
    if (!setup) {
        ImGui::SetNextWindowViewport(vp->ID);
        DrawStatusBar(ImVec2(origin.x, origin.y + full.y - statusHeight), ImVec2(full.x, statusHeight));
    }

    DrawPoppedOutWindows(app, ctx);
    DrawPlayerViewWindow();
    if (HistoryDrawerOpen() && HelpPanelWidth(beside) > 0) CloseHelp(); // one panel at the right
    DrawHelpPanel(origin.x + sidebarWidth, origin.y, origin.x + full.x, origin.y + full.y - statusHeight);
    DrawHistoryDrawer(ctx, origin.y, origin.y + full.y - statusHeight);
    if (customFrame) {
        HandleEdgeResize(vp);
        DrawWindowBorder(vp);
    }

    if (!TourOpen()) HandleShortcuts(app);
    static std::vector<Command> commands;
    commands = BuildCommands(app, ctx);
    DrawCommandPalette(commands, [&ctx](const std::string& query) { return PaletteLookups(ctx, query); });
    DrawNewWorldDialog(ctx);
    DrawNoteIdsWindow();
    DrawVaultDialogs();
    DrawSessionAppendDialog();
    DrawWhispersWindow();
    DrawReorganizeWindow(ctx);
    DrawWhatsNewDialog(ctx);
    DataUpdateTick();
    HomebrewTick();
    static const bool symbioteReady = (RegisterTaleSpireFollow(), true);
    (void)symbioteReady;
    SymbioteTick();
    InternetSharingTick();
    CloudSyncTick();
    if (static bool shareAtStart = std::getenv("DND_SHARE_AT_START") != nullptr; shareAtStart) { // tests: share at once
        shareAtStart = false;
        StartPlayerViewSharing();
    }
    CharactersTick();
    DrawBackupsWindow();
    PrintCardsTick();
    DrawPartyWindow(ctx);
    DrawEncounterSetupsWindow(ctx);
    AppUpdateTick(ctx);
    ui::DrawConfirmDialog();
    const bool demoDue = demoToastsFrame() == 1; // the frame the countdown reaches 0
    if (demoToastsFrame() > 0) --demoToastsFrame();
    if (demoDue) {
        Toast("Saved 11 spells", ToastKind::Success);
        Toast("Removed Goblin 2", ToastKind::Info, [] {});
        Toast("Couldn't open data/list.txt", ToastKind::Error);
    }
    DrawProblemReportWindow();
    KeepTagIndexCounts();
    KeepRoutesNote();
    NoteIdsTick();
    DrawTour();
    DrawToasts();
    MapMakerTick();
    AutosaveTick();
    recordPlace(app);
}

void RequestPage(const std::string& id) { pendingPage() = id; }

std::string SidebarPageLabel(int n) {
    int visible = 0;
    for (const Page& page : state().pages)
        if (hasPageShortcut(page) && ++visible == n) return page.label;
    return "";
}

void RequestZoom(float zoom) { app::setZoom(app::state(), zoom); }

void ReapplyTheme() { ApplyTheme(settings().theme, app::state().dpiScale); }

} // namespace MyApp
