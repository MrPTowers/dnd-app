// Application shell: sidebar navigation, top bar, status bar and the main content area,
// which shows either one tool page or a docking workspace with several tools.

#include "ui/application.h"
#include "ui/cloud_sync.h"
#include "ui/internet_share.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"

#include "core/nav_history.h"
#include "core/rng.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/app_update.h"
#include "ui/autosave.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <imgui_internal.h> // DockBuilder API

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#ifndef DND_APP_VERSION
#define DND_APP_VERSION "dev"
#endif

namespace MyApp {

// Fullscreen is owned by main.cpp (it needs the GLFW window); the UI only asks for it.
static void RequestFullscreenToggle();
static bool IsFullscreen();
// True while the app draws its own title bar and border instead of the system frame.
static bool CustomFrameActive();

namespace {

struct Page {
    const char* id;
    const char* icon;
    const char* label;
    const char* subtitle;
    void (*draw)(ToolContext&);
    bool poppable = true;     // can be opened in its own window
    bool poppedOut = false;   // currently shown in its own window
    bool inWorkspace = false; // shown as a docked window in workspace mode
    bool hidden = false;      // not listed in the sidebar (developer pages)
    int focusTab = 0;         // frames left to bring its workspace tab to the front (a new tab needs a couple)
    bool quickTool = false;   // a tab on the Quick Tools page (its own workspace tab in workspace mode)
                              // Keep these last: pages use positional initializers.
};

struct AppState {
    dnd::Rng rng;
    std::vector<Page> pages;
    Page settingsPage;
    std::string current = "home";
    bool workspace = false;
    bool resetWorkspaceLayout = false;
    float dpiScale = 1.0f;
    bool runDemo = false;
    bool selectQuickTab = true; // bring settings().quickToolsTab to the front on the Quick Tools page
};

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
            {"world", ICON_FA_EARTH_AMERICAS, "World", "Random encounters, weather, names, hooks, travel and calendar",
             DrawWorldPage},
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

constexpr ImGuiWindowFlags kHostFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

// One full-width navigation row. Returns true when clicked.
bool NavItem(const char* id, const char* icon, const char* label, bool active, bool collapsed) {
    const Palette& p = palette();
    const float height = ImGui::GetFontSize() * 2.3f;
    ImGui::PushID(id);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool clicked = ImGui::InvisibleButton("##nav", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + width, pos.y + height);
    if (active || hovered)
        dl->AddRectFilled(pos, max, col(active ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.16f) : p.surfaceHover),
                          ImGui::GetStyle().FrameRounding);
    if (active) dl->AddRectFilled(pos, ImVec2(pos.x + 3.0f, max.y), col(p.accent), 2.0f);

    const ImVec4 textColor = active ? p.accent : (hovered ? p.text : p.textMuted);
    const float textY = pos.y + (height - ImGui::GetFontSize()) * 0.5f;
    const ImVec2 iconSize = ImGui::CalcTextSize(icon);
    const float iconX = collapsed ? pos.x + (width - iconSize.x) * 0.5f : pos.x + 14.0f;
    dl->AddText(ImVec2(iconX, textY), col(textColor), icon);
    if (!collapsed)
        dl->AddText(ImVec2(pos.x + 14.0f + ImGui::GetFontSize() * 1.9f, textY), col(active ? p.text : textColor),
                    label);
    else if (hovered)
        ui::ShowTooltip(label);
    ImGui::PopID();
    return clicked;
}

void DrawSidebar(AppState& app, const ImVec2& pos, const ImVec2& size) {
    dnd::Settings& settings = MyApp::settings();
    const bool collapsed = settings.sidebarCollapsed;
    const Palette& p = palette();

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 12));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2));
    ImGui::Begin("##sidebar", nullptr, kHostFlags);

    // Brand header.
    {
        ImGui::Dummy(ImVec2(0, 4));
        ScopedFont font(fonts().heading, collapsed ? 1.3f : 1.25f);
        if (collapsed) {
            const float w = ImGui::CalcTextSize(ICON_FA_DICE_D20).x;
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - w) * 0.5f);
            ImGui::TextColored(p.accent, ICON_FA_DICE_D20);
        } else {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.0f);
            ImGui::TextColored(p.accent, ICON_FA_DICE_D20);
            ImGui::SameLine(0, 8);
            ImGui::TextUnformatted("DnD Toolbox");
        }
        ImGui::Dummy(ImVec2(0, 10));
    }

    // The page list scrolls when the window is too short for it, so it never runs into the bottom section.
    const float rowHeight = ImGui::GetFontSize() * 2.3f + 2.0f;
    const float bottomHeight = rowHeight * 2 + 12.0f + ImGui::GetStyle().WindowPadding.y;
    ImGui::BeginChild("##pages", ImVec2(0, std::max(rowHeight, ImGui::GetContentRegionAvail().y - bottomHeight)),
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    for (Page& page : app.pages) {
        if (!listedInSidebar(app, page)) continue;
        const bool active = !app.workspace ? app.current == page.id : page.inWorkspace;
        if (NavItem(page.id, page.icon, page.label, active, collapsed)) {
            if (app.workspace) {
                page.inWorkspace = true;
                page.poppedOut = false;
                page.focusTab = 3;
            } else {
                app.current = page.id;
            }
        }
    }
    ImGui::EndChild();

    // Bottom section: settings + collapse toggle.
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - rowHeight * 2 - 12.0f);
    ImGui::PushStyleColor(ImGuiCol_Separator, p.border);
    ImGui::Separator();
    ImGui::PopStyleColor();
    if (NavItem("settings", ICON_FA_GEAR, "Settings", !app.workspace && app.current == "settings", collapsed)) {
        app.workspace = false;
        app.current = "settings";
    }
    if (NavItem("collapse", collapsed ? ICON_FA_ANGLES_RIGHT : ICON_FA_ANGLES_LEFT, "Collapse sidebar", false,
                collapsed)) {
        settings.sidebarCollapsed = !collapsed;
        saveSettings();
    }

    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor();
}

// Small icon button with a tooltip, drawn without a frame until hovered.
// Frames until the Player View popup opens by itself (screenshots); 0 = no.
int& openPlayerViewControls() {
    static int frames = 0;
    return frames;
}

bool TopBarButton(const char* icon, const char* tooltip, bool active = false) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Button,
                          active ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.2f) : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Text, active ? p.accent : p.textMuted);
    const bool clicked = ui::IconOnlyButton(icon, (std::string("##") + icon).c_str(),
                                            ImVec2(ImGui::GetFrameHeight() * 1.2f, ImGui::GetFrameHeight()));
    ImGui::PopStyleColor(2);
    ui::Tooltip(tooltip);
    return clicked;
}

// ---- Back / forward ------------------------------------------------------------------
// A place is "page<TAB>quick tool tab<TAB>note path<TAB>reference key" (fields that don't
// apply are empty). The current place is recorded at the end of each frame.

struct Navigation {
    dnd::NavHistory history;
    int settle = 0; // frames to wait after going back / forward before recording again
};

Navigation& nav() {
    static Navigation n;
    return n;
}

std::array<std::string, 4> splitPlace(const std::string& place) {
    std::array<std::string, 4> fields;
    std::size_t start = 0;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const std::size_t end = place.find('\t', start);
        fields[i] = place.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return fields;
}

std::string currentPlace(const AppState& app) {
    if (app.workspace) return "";
    const std::string tab = app.current == "quicktools" ? settings().quickToolsTab : "";
    const std::string note = app.current == "notes" ? CurrentNotePath() : "";
    const std::string ref = app.current == "reference" ? CurrentReferenceKey() : "";
    return app.current + '\t' + tab + '\t' + note + '\t' + ref;
}

// "Notes > Sagar", "Quick Tools > Loot", "Reference > Fireball".
std::string placeLabel(const std::string& place) {
    const auto f = splitPlace(place);
    const Page* page = findPage(f[0]);
    std::string label = page ? page->label : f[0] == "settings" ? "Settings" : f[0];
    std::string detail;
    if (const Page* tab = f[1].empty() ? nullptr : findPage(f[1])) detail = tab->label;
    if (!f[2].empty()) detail = std::filesystem::u8path(f[2]).stem().u8string();
    if (!f[3].empty()) detail = ReferenceKeyName(f[3]);
    return detail.empty() ? label : label + "  " ICON_FA_ANGLE_RIGHT "  " + detail;
}

void showPlace(AppState& app, const std::string& place) {
    if (place.empty()) return;
    const auto f = splitPlace(place);
    goTo(app, (f[1].empty() ? f[0] : f[1]).c_str()); // a quick tool id opens its Quick Tools tab
    if (!f[2].empty()) ShowNotePath(f[2]);
    if (!f[3].empty()) ShowReferenceKey(f[3]);
    nav().settle = 3;
}

void goBack(AppState& app) { showPlace(app, nav().history.back()); }
void goForward(AppState& app) { showPlace(app, nav().history.forward()); }

void recordPlace(const AppState& app) {
    if (nav().settle > 0) {
        --nav().settle;
        return;
    }
    nav().history.visit(currentPlace(app));
}

// Back and forward arrows before the page title; right-click either for recent places.
// Returns the x (window-local) where the arrows end.
float DrawNavButtons(AppState& app) {
    Navigation& n = nav();
    ImGui::BeginDisabled(!n.history.canGoBack());
    if (ui::IconButton(ICON_FA_ARROW_LEFT, "Back (Alt+Left). Right-click: recent places")) goBack(app);
    ImGui::EndDisabled();
    const bool backMenu =
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    ImGui::SameLine(0, 2);
    ImGui::BeginDisabled(!n.history.canGoForward());
    if (ui::IconButton(ICON_FA_ARROW_RIGHT, "Forward (Alt+Right). Right-click: recent places")) goForward(app);
    ImGui::EndDisabled();
    const bool forwardMenu =
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    const float end = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
    if (backMenu || forwardMenu) ImGui::OpenPopup("##recent_places");
    if (ImGui::BeginPopup("##recent_places")) {
        ImGui::TextColored(palette().textMuted, "Recent places");
        const auto& places = n.history.places();
        int target = -1;
        for (int i = static_cast<int>(places.size()) - 1; i >= 0; --i) {
            ImGui::PushID(i);
            const bool here = i == n.history.position();
            if (ImGui::Selectable(placeLabel(places[static_cast<std::size_t>(i)]).c_str(), here)) target = i;
            ImGui::PopID();
        }
        ImGui::EndPopup();
        if (target >= 0 && target != n.history.position()) showPlace(app, n.history.jump(target));
    }
    return end;
}

void DrawTopBar(AppState& app, Page* page) {
    const Palette& p = palette();
    const char* icon = app.workspace ? ICON_FA_TABLE_COLUMNS : page->icon;
    const char* title = app.workspace ? "Workspace" : page->label;
    const char* subtitle = app.workspace ? "Drag tabs to arrange tools side by side" : page->subtitle;

    // The arrows sit on the row of the right-hand buttons. The title is placed after them by
    // position (not SameLine), so it keeps its own baseline.
    const ImVec2 start = ImGui::GetCursorPos();
    ImGui::SetCursorPosY(ImGui::GetStyle().WindowPadding.y + 4.0f);
    const float navEnd = DrawNavButtons(app);
    ImGui::SetCursorPos(ImVec2(navEnd + ImGui::GetFontSize() * 0.8f, start.y));
    ImGui::BeginGroup();
    {
        ScopedFont font(fonts().heading, 1.6f);
        ImGui::TextColored(p.accent, "%s", icon);
        ImGui::SameLine(0, 12);
        ImGui::TextUnformatted(title);
    }
    ImGui::TextColored(p.textMuted, "%s", subtitle);
    ImGui::EndGroup();

    // Right-aligned controls.
    // Their width is measured each frame (the buttons vary by mode), with an estimate for the first.
    const std::string combat = EncounterStatusLine();
    static float measuredWidth = 0.0f;
    static std::string measuredFor;
    float rightWidth = measuredWidth;
    const std::string layoutKey = combat.empty() ? std::string(app.workspace ? "ws" : "page") : combat;
    if (rightWidth <= 0.0f || measuredFor != layoutKey) {
        const float buttonWidth = ImGui::GetFrameHeight() * 1.2f + ImGui::GetStyle().ItemSpacing.x;
        rightWidth = buttonWidth * 6;
        if (!combat.empty()) rightWidth += ImGui::CalcTextSize(combat.c_str()).x + ImGui::GetFontSize() * 2.5f;
    }
    ImGui::SameLine(std::max(0.0f, ImGui::GetWindowWidth() - rightWidth - ImGui::GetStyle().WindowPadding.x));
    ImGui::SetCursorPosY(ImGui::GetStyle().WindowPadding.y + 4.0f);
    const float rightStart = ImGui::GetCursorScreenPos().x;

    if (!combat.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(p.danger.x, p.danger.y, p.danger.z, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(p.danger.x, p.danger.y, p.danger.z, 0.30f));
        ImGui::PushStyleColor(ImGuiCol_Text, p.text);
        const std::string label = std::string(ICON_FA_KHANDA "  ") + combat;
        if (ImGui::Button(label.c_str())) {
            app.workspace = false;
            app.current = "encounter";
        }
        ImGui::PopStyleColor(3);
        ui::Tooltip("Go to the encounter");
        ImGui::SameLine();
    }

    if (app.workspace) {
        if (TopBarButton(ICON_FA_ROTATE_LEFT, "Reset workspace layout")) app.resetWorkspaceLayout = true;
    } else {
        ImGui::BeginDisabled(!page->poppable || page->poppedOut);
        if (TopBarButton(ICON_FA_UP_RIGHT_FROM_SQUARE, "Open in its own window")) page->poppedOut = true;
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (TopBarButton(ICON_FA_TABLE_COLUMNS, app.workspace ? "Back to single page" : "Workspace: dock several tools",
                     app.workspace))
        app.workspace = !app.workspace;
    ImGui::SameLine();
    bool openControls = false;
    if (openPlayerViewControls() > 0) {
        --openPlayerViewControls();
        openControls = openPlayerViewControls() == 0;
    }
    if (TopBarButton(ICON_FA_TV, "Player View: what the players see on a TV or second screen", PlayerViewOpen()))
        openControls = true;
    if (openControls) ImGui::OpenPopup("player_view_controls");
    if (ImGui::BeginPopup("player_view_controls")) {
        DrawPlayerViewControls();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (TopBarButton(ICON_FA_CLOCK_ROTATE_LEFT, "Roll history (Ctrl+H)", HistoryDrawerOpen()))
        HistoryDrawerOpen() = !HistoryDrawerOpen();
    ImGui::SameLine();
    if (TopBarButton(IsFullscreen() ? ICON_FA_COMPRESS : ICON_FA_EXPAND,
                     IsFullscreen() ? "Exit fullscreen (F11)" : "Fullscreen (F11)", IsFullscreen()))
        RequestFullscreenToggle();
    ImGui::SameLine();
    if (TopBarButton(ICON_FA_GEAR, "Settings", !app.workspace && app.current == "settings")) {
        app.workspace = false;
        app.current = "settings";
    }
    measuredWidth = ImGui::GetItemRectMax().x - rightStart + 2.0f;
    measuredFor = layoutKey;
}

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
} // namespace

std::vector<PageInfo> ListedPages() {
    std::vector<PageInfo> out;
    for (const auto& page : state().pages)
        if (!page.hidden) out.push_back({page.id, page.icon, page.label, page.subtitle});
    return out;
}

namespace {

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
        if (ImGui::Button(ICON_FA_DOWN_LEFT_AND_UP_RIGHT_TO_CENTER "  Bring it back here")) page.poppedOut = false;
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
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 18));
    ImGui::Begin("##main", nullptr, kHostFlags);
    ImGui::PopStyleVar(3);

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
        ImGui::TextColored(p.textMuted, ICON_FA_BOOK_ATLAS "  %s", campaigns().campaign->name().c_str());
    }
    if (SymbioteListening()) {
        ImGui::SameLine(0, 24);
        DrawSymbioteStatus();
    }
    DrawUpdateStatus();

    const std::string right = std::string("Settings: ") + dnd::userConfigDir() + "    v" DND_APP_VERSION;
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(right.c_str()).x - 12.0f);
    ImGui::TextColored(p.textMuted, "%s", right.c_str());

    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

void DrawPoppedOutWindows(AppState& app, ToolContext& ctx) {
    for (Page& page : app.pages) {
        if (!page.poppedOut) continue;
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

void toggleSidebar() {
    settings().sidebarCollapsed = !settings().sidebarCollapsed;
    saveSettings();
}

void setTheme(AppState& app, dnd::ThemeId theme) {
    settings().theme = theme;
    ApplyTheme(theme, app.dpiScale);
    saveSettings();
}

// Global keyboard shortcuts (work from any page).
void HandleShortcuts(AppState& app) {
    if (ShortcutPressed("palette")) OpenCommandPalette();
    if (ShortcutPressed("history")) HistoryDrawerOpen() = !HistoryDrawerOpen();
    if (ShortcutPressed("sidebar")) toggleSidebar();
    if (ShortcutPressed("settings")) goTo(app, "settings");
    if (ShortcutPressed("workspace")) app.workspace = !app.workspace;
    if (ShortcutPressed("shortcuts")) OpenShortcutSheet();
    if (ShortcutPressed("back")) goBack(app);
    if (ShortcutPressed("forward")) goForward(app);
    // The mouse's side buttons (GLFW buttons 4 and 5).
    if (ImGui::IsMouseClicked(3)) goBack(app);
    if (ImGui::IsMouseClicked(4)) goForward(app);
    if (ShortcutPressed("fullscreen")) RequestFullscreenToggle();
    // Esc leaves fullscreen unless a popup or text field wants it.
    if (IsFullscreen() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && !ImGui::GetIO().WantTextInput &&
        ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        RequestFullscreenToggle();
    int visible = 0;
    for (const Page& page : app.pages) {
        if (!hasPageShortcut(page)) continue;
        // "Sidebar page N" (Ctrl+1 ... Ctrl+9, then Ctrl+0 for the tenth page by default).
        if (visible < 10 && ShortcutPressed(("page" + std::to_string(visible + 1)).c_str())) goTo(app, page.id);
        ++visible;
    }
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
    commands.push_back({"Open settings", ShortcutLabel("settings"), [&app] { goTo(app, "settings"); }});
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
    commands.push_back({"Collapse / expand sidebar", ShortcutLabel("sidebar"), [] { toggleSidebar(); }});
    commands.push_back({"Theme: dark fantasy", "", [&app] { setTheme(app, dnd::ThemeId::DarkFantasy); }});
    commands.push_back({"Theme: parchment", "", [&app] { setTheme(app, dnd::ThemeId::Parchment); }});
    commands.push_back({"Theme: high contrast", "", [&app] { setTheme(app, dnd::ThemeId::HighContrast); }});
    commands.push_back({"Reload 5etools data", "", [&ctx] { ctx.data.load(true); }});
    commands.push_back({"Toggle fullscreen", "F11", [] { RequestFullscreenToggle(); }});
    commands.push_back({"Keyboard shortcuts", ShortcutLabel("shortcuts"), [] { OpenShortcutSheet(); }});
    return commands;
}

} // namespace

void RequestWorkspaceReset() { state().resetWorkspaceLayout = true; }

namespace {
bool g_fullscreenRequested = false;
bool g_fullscreen = false;
} // namespace

void RequestFullscreenToggle() { g_fullscreenRequested = true; }
bool ConsumeFullscreenRequest() { return std::exchange(g_fullscreenRequested, false); }
void SetFullscreenActive(bool active) { g_fullscreen = active; }
bool IsFullscreen() { return g_fullscreen; }

namespace {
WindowControls g_window;
bool g_customFrame = false;

constexpr float kResizeBorder = 6.0f;

// Title bar drawn by the app when the system frame is replaced (e.g. under WSLg).
void DrawTitleBar(const ImVec2& pos, const ImVec2& size) {
    const Palette& p = palette();
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::Begin("##titlebar", nullptr, kHostFlags);

    const float h = size.y;
    const float buttonW = h * 1.45f;
    const bool maximized = g_window.isMaximized && g_window.isMaximized();

    // Drag area: everything left of the buttons.
    ImGui::SetCursorPos(ImVec2(0, 0));
    ImGui::InvisibleButton("##drag", ImVec2(size.x - buttonW * 3, h));
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (g_window.toggleMaximize) g_window.toggleMaximize();
    } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
        if (g_window.beginMove) g_window.beginMove();
        // The window manager now owns the drag and we won't see the button release.
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float textY = pos.y + (h - ImGui::GetFontSize()) * 0.5f;
    dl->AddText(ImVec2(pos.x + 12.0f, textY), ImGui::GetColorU32(p.accent), ICON_FA_DICE_D20);
    ImGui::PushFont(fonts().heading, ImGui::GetStyle().FontSizeBase * 0.95f);
    dl->AddText(ImVec2(pos.x + 12.0f + ImGui::GetFontSize() * 1.9f, pos.y + (h - ImGui::GetFontSize()) * 0.5f),
                ImGui::GetColorU32(p.textMuted), "DnD Toolbox");
    ImGui::PopFont();

    // Minimize / maximize / close.
    auto button = [&](const char* id, const char* icon, const ImVec4& hoverColor, const ImVec4& hoverText) {
        ImGui::SameLine();
        const ImVec2 bpos = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(buttonW, h));
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) dl->AddRectFilled(bpos, ImVec2(bpos.x + buttonW, bpos.y + h), ImGui::GetColorU32(hoverColor));
        const ImVec2 ts = ImGui::CalcTextSize(icon);
        dl->AddText(ImVec2(bpos.x + (buttonW - ts.x) * 0.5f, bpos.y + (h - ts.y) * 0.5f),
                    ImGui::GetColorU32(hovered ? hoverText : p.textMuted), icon);
        return clicked;
    };
    if (button("##min", ICON_FA_MINUS, p.surfaceHover, p.text) && g_window.minimize) g_window.minimize();
    if (button("##max", maximized ? ICON_FA_WINDOW_RESTORE : ICON_FA_WINDOW_MAXIMIZE, p.surfaceHover, p.text) &&
        g_window.toggleMaximize)
        g_window.toggleMaximize();
    if (button("##close", ICON_FA_XMARK, ImVec4(0.77f, 0.17f, 0.11f, 1.0f), ImVec4(1, 1, 1, 1)) && g_window.close)
        g_window.close();

    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor();
}

// Resize from the window edges when the app draws its own frame.
void HandleEdgeResize(const ImGuiViewport* vp) {
    if (!g_window.beginResize || (g_window.isMaximized && g_window.isMaximized()) || IsFullscreen()) return;
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) || ImGui::IsAnyItemActive()) return;
    const ImVec2 m = ImGui::GetIO().MousePos;
    const ImVec2 a = vp->Pos, b(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
    if (m.x < a.x || m.y < a.y || m.x > b.x || m.y > b.y) return;
    const float border = kResizeBorder, corner = kResizeBorder * 3;
    const bool left = m.x<a.x + border, right = m.x> b.x - border;
    const bool top = m.y<a.y + border, bottom = m.y> b.y - border;
    const bool nearLeft = m.x<a.x + corner, nearRight = m.x> b.x - corner;
    const bool nearTop = m.y<a.y + corner, nearBottom = m.y> b.y - corner;
    ResizeEdge edge = ResizeEdge::None;
    if ((top && nearLeft) || (left && nearTop))
        edge = ResizeEdge::TopLeft;
    else if ((top && nearRight) || (right && nearTop))
        edge = ResizeEdge::TopRight;
    else if ((bottom && nearLeft) || (left && nearBottom))
        edge = ResizeEdge::BottomLeft;
    else if ((bottom && nearRight) || (right && nearBottom))
        edge = ResizeEdge::BottomRight;
    else if (top)
        edge = ResizeEdge::Top;
    else if (bottom)
        edge = ResizeEdge::Bottom;
    else if (left)
        edge = ResizeEdge::Left;
    else if (right)
        edge = ResizeEdge::Right;
    if (edge == ResizeEdge::None) return;

    switch (edge) {
    case ResizeEdge::Left:
    case ResizeEdge::Right: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); break;
    case ResizeEdge::Top:
    case ResizeEdge::Bottom: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS); break;
    case ResizeEdge::TopLeft:
    case ResizeEdge::BottomRight: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE); break;
    default: ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW); break;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        g_window.beginResize(static_cast<int>(edge));
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    }
}

// Thin themed border around the window (the system frame is gone).
void DrawWindowBorder(const ImGuiViewport* vp) {
    if ((g_window.isMaximized && g_window.isMaximized()) || IsFullscreen()) return;
    ImGui::GetForegroundDrawList(const_cast<ImGuiViewport*>(vp))
        ->AddRect(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                  ImGui::GetColorU32(ui::WithAlpha(palette().accent, 0.45f)), 0.0f, 0, 1.0f);
}
} // namespace

void SetWindowControls(WindowControls controls) { g_window = std::move(controls); }
void RequestQuit() {
    if (g_window.close) g_window.close();
}
bool CustomFrameActive() { return g_customFrame; }
void SetCustomFrameActive(bool active) { g_customFrame = active; }
void RequestCustomFrame(bool custom) {
    if (g_window.setCustomFrame) g_window.setCustomFrame(custom);
}

bool WantsCustomFrame(int frameStyle) {
    // Automatic = the system frame everywhere: on Windows it's themed through DWM; under WSLg
    // a frameless window gets mouse input shifted by WSLg's hidden window margin, so the
    // app-drawn title bar is only used when chosen explicitly.
    return frameStyle == 1;
}

namespace {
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
    if (options.show == "palette") OpenCommandPalette();
    if (options.show == "shortcuts") OpenShortcutSheet();
    if (options.show == "whatsnew") ShowWhatsNew();
    if (options.show == "playerview") PlayerViewOpen() = true;
    if (options.show == "playerview-controls" || options.show == "sharing") openPlayerViewControls() = 4;
    if (options.show == "sharing" || options.show == "invite") StartPlayerViewSharing();
    if (options.show == "invite") OpenInviteDialog();
    if (options.show == "setups") OpenEncounterSetups();
    if (options.show.rfind("tab:", 0) == 0) OpenSheetTab(options.show.substr(4));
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
    ToolContext ctx{app.rng, fiveTools(), settings(), app.dpiScale, [&app](const char* id) { goTo(app, id); }};
    if (!pendingPage().empty()) {
        const std::string id = pendingPage();
        pendingPage().clear();
        goTo(app, id.c_str());
    }

    vaultStore().tick();

    if (app.runDemo) {
        app.runDemo = false;
        RunDemo(ctx);
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float statusHeight = ImGui::GetFontSize() + 8.0f;
    const float sidebarWidth = ImGui::GetFontSize() * (settings().sidebarCollapsed ? 3.6f : 13.0f);
    const bool customFrame = CustomFrameActive() && !IsFullscreen();
    const float titleHeight = customFrame ? std::round(ImGui::GetFontSize() * 2.0f) : 0.0f;
    if (customFrame) {
        ImGui::SetNextWindowViewport(vp->ID);
        DrawTitleBar(vp->WorkPos, ImVec2(vp->WorkSize.x, titleHeight));
    }
    const ImVec2 origin(vp->WorkPos.x, vp->WorkPos.y + titleHeight), full(vp->WorkSize.x, vp->WorkSize.y - titleHeight);

    ImGui::SetNextWindowViewport(vp->ID);
    DrawSidebar(app, origin, ImVec2(sidebarWidth, full.y - statusHeight));
    ImGui::SetNextWindowViewport(vp->ID);
    DrawMainArea(app, ctx, ImVec2(origin.x + sidebarWidth, origin.y),
                 ImVec2(full.x - sidebarWidth, full.y - statusHeight));
    ImGui::SetNextWindowViewport(vp->ID);
    DrawStatusBar(ImVec2(origin.x, origin.y + full.y - statusHeight), ImVec2(full.x, statusHeight));

    DrawPoppedOutWindows(app, ctx);
    DrawPlayerViewWindow();
    DrawHistoryDrawer(ctx, origin.y, origin.y + full.y - statusHeight);
    if (customFrame) {
        HandleEdgeResize(vp);
        DrawWindowBorder(vp);
    }

    HandleShortcuts(app);
    static std::vector<Command> commands;
    commands = BuildCommands(app, ctx);
    DrawCommandPalette(commands);
    DrawShortcutSheet();
    DrawSessionAppendDialog();
    DrawReorganizeWindow(ctx);
    DrawWhatsNewDialog(ctx);
    DataUpdateTick();
    HomebrewTick();
    static const bool symbioteReady = (RegisterTaleSpireFollow(), true);
    (void)symbioteReady;
    SymbioteTick();
    InternetSharingTick();
    CloudSyncTick();
    CharactersTick();
    PrintCardsTick();
    DrawPartyWindow(ctx);
    DrawEncounterSetupsWindow(ctx);
    AppUpdateTick(ctx);
    ui::DrawConfirmDialog();
    DrawToasts();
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

} // namespace MyApp
