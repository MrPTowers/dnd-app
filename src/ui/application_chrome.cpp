// The app's chrome: the sidebar, the top bar and back / forward between places.

#include "ui/application.h"
#include "ui/application_internal.h"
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
#include "ui/help_panel.h"
#include "ui/history.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/tour.h"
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

namespace MyApp::app {

// One full-width navigation row. Returns true when clicked.
// `badge` > 0: a count at the row's right end (a dot over the icon when collapsed): new problem reports (#491).
bool NavItem(const char* id, const char* icon, const char* label, bool active, bool collapsed, int badge = 0) {
    const Palette& p = palette();
    const float height = ImGui::GetFontSize() * 2.2f;
    ImGui::PushID(id);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool clicked = ImGui::InvisibleButton("##nav", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    // Hover eases in and out (#329); the active page keeps a gold-tinted fill and a bar on the left.
    const float h = ui::Ease(ImGui::GetItemID(), hovered && !active ? 1.0f : 0.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + width, pos.y + height);
    const float round = Px(ds::kRadiusMd);
    if (active)
        dl->AddRectFilled(pos, max, col(p.accentMuted), round);
    else if (h > 0.0f)
        dl->AddRectFilled(pos, max, col(ui::WithAlpha(p.surfaceHover, p.surfaceHover.w * h)), round);
    if (active)
        dl->AddRectFilled(ImVec2(pos.x, pos.y + Px(6)), ImVec2(pos.x + Px(3), max.y - Px(6)), col(p.accent), Px(2));

    const ImVec4 textColor = active ? p.accent : ui::Mix(p.textMuted, p.text, h);
    const float textY = pos.y + (height - ImGui::GetFontSize()) * 0.5f;
    const ImVec2 iconSize = ImGui::CalcTextSize(icon);
    const float iconX = collapsed ? pos.x + (width - iconSize.x) * 0.5f : pos.x + Px(ds::kSpace3) + Px(2);
    dl->AddText(ImVec2(iconX, textY), col(textColor), icon);
    if (!collapsed) {
        ScopedFont font(active ? fonts().bold : fonts().ui);
        dl->AddText(ImVec2(pos.x + Px(ds::kSpace3) + Px(2) + ImGui::GetFontSize() * 1.9f, textY),
                    col(active ? p.text : textColor), label);
    } else if (hovered) {
        ui::ShowTooltip(
            (badge > 0 ? std::string(label) + " (" + std::to_string(badge) + " new)" : std::string(label)).c_str());
    }
    if (badge > 0) {
        if (collapsed) {
            const float r = ImGui::GetFontSize() * 0.28f;
            dl->AddCircleFilled(ImVec2(iconX + iconSize.x + r * 0.3f, textY + r * 0.3f), r, col(p.danger));
        } else {
            ScopedFont font(fonts().bold, ds::kTextCaption);
            const std::string n = badge > 99 ? "99+" : std::to_string(badge);
            const ImVec2 ts = ImGui::CalcTextSize(n.c_str());
            const float padX = Px(6), h2 = ts.y + Px(4);
            const ImVec2 bmax(max.x - Px(ds::kSpace2), pos.y + (height + h2) * 0.5f);
            const ImVec2 bmin(bmax.x - ts.x - padX * 2, bmax.y - h2);
            dl->AddRectFilled(bmin, bmax, col(p.danger), h2 * 0.5f);
            dl->AddText(ImVec2(bmin.x + padX, bmin.y + Px(2)), col(ImVec4(1, 1, 1, 1)), n.c_str());
        }
    }
    ImGui::PopID();
    return clicked;
}

namespace {
// The sidebar's groups: a small label before the first page of each (the page order, and so Ctrl+1-0, stays).
const char* sectionBefore(const char* pageId) {
    if (!std::strcmp(pageId, "home")) return "Play";
    if (!std::strcmp(pageId, "notes")) return "World";
    if (!std::strcmp(pageId, "reference")) return "Tools";
    return nullptr;
}
} // namespace

namespace {
bool& openThoughNarrow() { // someone opened it in a window where it's icons by itself
    static bool open = false;
    return open;
}
bool narrowForSidebar() { return ImGui::GetMainViewport()->WorkSize.x < ImGui::GetFontSize() * 50; }
} // namespace

bool SidebarCollapsed() { return settings().sidebarCollapsed || (narrowForSidebar() && !openThoughNarrow()); }

void ToggleSidebar() {
    const bool collapse = !SidebarCollapsed();
    openThoughNarrow() = !collapse;
    if (collapse && narrowForSidebar()) return; // the window's doing, not a choice to keep
    settings().sidebarCollapsed = collapse;
    saveSettings();
}

void DrawSidebar(AppState& app, const ImVec2& pos, const ImVec2& size) {
    const bool collapsed = SidebarCollapsed();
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
        if (const char* section = sectionBefore(page.id); section && !collapsed) {
            ImGui::Dummy(ImVec2(0, Px(section[0] == 'P' ? 2 : ds::kSpace2)));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + Px(ds::kSpace3) + Px(2));
            ScopedFont font(fonts().bold, ds::kTextCaption);
            ImGui::PushStyleColor(ImGuiCol_Text, ui::WithAlpha(p.textMuted, 0.8f));
            ImGui::TextUnformatted(section);
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0, Px(2)));
        } else if (section && collapsed && section[0] != 'P') {
            ImGui::Dummy(ImVec2(0, Px(ds::kSpace2)));
        }
        const bool active = !app.workspace ? app.current == page.id : page.inWorkspace;
        const int badge = !std::strcmp(page.id, "reports") ? NewProblemReportCount() : 0;
        const ImVec2 row = ImGui::GetCursorScreenPos();
        const bool clicked = NavItem(page.id, page.icon, page.label, active, collapsed, badge);
        const bool world = !std::strcmp(page.id, "notes") || !std::strcmp(page.id, "tables");
        TourTarget(world ? "nav:world" : ("nav:" + std::string(page.id)).c_str(), row,
                   ImVec2(row.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y), true);
        if (clicked) {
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
                collapsed))
        ToggleSidebar();

    TourTarget("sidebar", pos, ImVec2(pos.x + size.x, pos.y + size.y));

    // A hairline between the sidebar and the page.
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x + size.x - 1, pos.y), ImVec2(pos.x + size.x - 1, pos.y + size.y),
                                        col(p.border));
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
    TourTarget("topbar", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (!std::strcmp(icon, ICON_FA_CIRCLE_QUESTION))
        TourTarget("help", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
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
            if (ui::Selectable(placeLabel(places[static_cast<std::size_t>(i)]).c_str(), here)) target = i;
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
    // Right-aligned controls. In a very narrow window (or a large zoom) two of them step aside: the page's own window
    // and fullscreen, which has F11.
    const bool few = ImGui::GetWindowWidth() - navEnd < ImGui::GetFontSize() * 30;
    // Their width is measured each frame (the buttons vary by mode), with an estimate for the first.
    std::string combat = EncounterStatusLine();
    const std::string combatFull = combat;
    if (!combat.empty()) { // narrow windows: "Round 2", then the icon alone (the whole line is in the tooltip, #479)
        const float buttons = (ImGui::GetFrameHeight() * 1.2f + ImGui::GetStyle().ItemSpacing.x) * 8;
        const float room = ImGui::GetWindowWidth() - navEnd - buttons - ImGui::GetFontSize() * 12;
        const auto chip = [](const std::string& text) {
            return ImGui::CalcTextSize((std::string(ICON_FA_KHANDA "  ") + text).c_str()).x +
                   ImGui::GetStyle().FramePadding.x * 2;
        };
        if (chip(combat) > room) {
            const std::string round = combat.substr(0, combat.find(" - "));
            combat = chip(round) <= room ? round : " ";
        }
    }
    static float measuredWidth = 0.0f;
    static std::string measuredFor;
    float rightWidth = measuredWidth;
    const std::string layoutKey = (combat.empty() ? std::string(app.workspace ? "ws" : "page") : combat) +
                                  (campaigns().active() ? "|w" : "") + // the whispers button shows with a campaign
                                  (few ? "|few" : "") + "|" +
                                  std::to_string(static_cast<int>(ImGui::GetFontSize())); // and the zoom (#406)
    if (rightWidth <= 0.0f || measuredFor != layoutKey) {
        const float buttonWidth = ImGui::GetFrameHeight() * 1.2f + ImGui::GetStyle().ItemSpacing.x;
        rightWidth = buttonWidth * 7;
        if (!combat.empty()) rightWidth += ImGui::CalcTextSize(combat.c_str()).x + ImGui::GetFontSize() * 2.5f;
    }
    // The title stops before the right-hand buttons and the description at the window's edge; both end in "..."
    // when they don't fit (a narrow window or a large zoom, #406).
    const float padRight = ImGui::GetStyle().WindowPadding.x;
    ImGui::BeginGroup();
    {
        ScopedFont font(fonts().heading, 1.6f);
        ImGui::TextColored(p.accent, "%s", icon);
        ImGui::SameLine(0, Px(12));
        const float titleRoom =
            ImGui::GetWindowWidth() - padRight - rightWidth - ImGui::GetFontSize() * 0.5f - ImGui::GetCursorPosX();
        ui::FitText(title, std::max(ImGui::GetFontSize(), titleRoom));
    }
    ui::FitTextColored(p.textMuted, subtitle,
                       std::max(ImGui::GetFontSize(), ImGui::GetWindowWidth() - padRight - ImGui::GetCursorPosX()));
    ImGui::EndGroup();

    // By position, not SameLine: the first button would stand lower than the rest, which go to the title's line.
    const float below = ImGui::GetCursorPosY();
    ImGui::SetCursorPos(ImVec2(std::max(0.0f, ImGui::GetWindowWidth() - rightWidth - ImGui::GetStyle().WindowPadding.x),
                               ImGui::GetStyle().WindowPadding.y + 4.0f));
    const float rightStart = ImGui::GetCursorScreenPos().x;

    if (!combat.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(p.danger.x, p.danger.y, p.danger.z, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(p.danger.x, p.danger.y, p.danger.z, 0.30f));
        ImGui::PushStyleColor(ImGuiCol_Text, p.text);
        const std::string label =
            combat == " " ? std::string(ICON_FA_KHANDA "##combat") : std::string(ICON_FA_KHANDA "  ") + combat;
        if (ui::Button(label.c_str())) {
            app.workspace = false;
            app.current = "encounter";
        }
        ImGui::PopStyleColor(3);
        ui::Tooltip(combat == combatFull ? "Go to the encounter" : (combatFull + "\nGo to the encounter").c_str());
        ImGui::SameLine();
    }

    if (app.workspace) {
        if (TopBarButton(ICON_FA_ROTATE_LEFT, "Reset workspace layout")) app.resetWorkspaceLayout = true;
        ImGui::SameLine();
    } else if (!few) {
        ImGui::BeginDisabled(!page->poppable || page->poppedOut);
        if (TopBarButton(ICON_FA_UP_RIGHT_FROM_SQUARE, "Open in its own window")) page->poppedOut = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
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
    if (campaigns().active()) { // whispers with the players (#391), with an unread badge
        const int unread = dnd::unreadWhispers(campaigns().whispers, "", true);
        const std::string tip =
            unread ? "Whispers: " + std::to_string(unread) + " unread" : "Whispers with the players";
        if (TopBarButton(ICON_FA_ENVELOPE, tip.c_str(), WhispersOpen())) WhispersOpen() = !WhispersOpen();
        if (unread) {
            const ImVec2 max = ImGui::GetItemRectMax(), min = ImGui::GetItemRectMin();
            const float r = ImGui::GetFontSize() * 0.32f;
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(max.x - r * 0.9f, min.y + r * 0.9f), r,
                                                        ImGui::GetColorU32(p.danger));
        }
        ImGui::SameLine();
    }
    if (TopBarButton(ICON_FA_CLOCK_ROTATE_LEFT, "Roll history (Ctrl+H)", HistoryDrawerOpen()))
        HistoryDrawerOpen() = !HistoryDrawerOpen();
    ImGui::SameLine();
    if (!few || IsFullscreen()) {
        if (TopBarButton(IsFullscreen() ? ICON_FA_COMPRESS : ICON_FA_EXPAND,
                         IsFullscreen() ? "Exit fullscreen (F11)" : "Fullscreen (F11)", IsFullscreen()))
            RequestFullscreenToggle();
        ImGui::SameLine();
    }
    if (TopBarButton(ICON_FA_CIRCLE_QUESTION, ("Help for this page (" + ShortcutLabel("help") + ")").c_str(),
                     HelpOpen()))
        ToggleHelpFor(helpTopic(app));
    ImGui::SameLine();
    if (TopBarButton(ICON_FA_GEAR, "Settings", !app.workspace && app.current == "settings")) {
        app.workspace = false;
        app.current = "settings";
    }
    measuredWidth = ImGui::GetItemRectMax().x - rightStart + 2.0f;
    measuredFor = layoutKey;
    ImGui::SetCursorPosY(std::max(below, ImGui::GetCursorPosY()));
}

} // namespace MyApp::app
