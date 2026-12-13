#include "core/dice_roller.h"
#include "core/shortcuts.h"
#include "core/text.h"
#include "ui/app_state.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/markdown_view.h"
#include "ui/shell.h"
#include "ui/shortcuts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace MyApp {

namespace {
bool g_openPalette = false;
bool g_openShortcuts = false;
bool g_historyOpen = false;

struct Shortcut {
    const char* keys;
    const char* action;
};

// Fixed keys (not rebindable).
constexpr Shortcut kShortcuts[] = {
    {"Esc", "Leave fullscreen"},
    {"Mouse side buttons", "Back / forward"},
    {"Arrows / WASD", "Route window: pan the map"},
    {"Enter", "Add the spell / combatant you typed"},
};
} // namespace

void OpenCommandPalette() { g_openPalette = true; }
void OpenShortcutSheet() { g_openShortcuts = true; }
bool& HistoryDrawerOpen() { return g_historyOpen; }

void DrawShortcutTable() {
    const Palette& p = palette();
    if (!ImGui::BeginTable("##shortcuts", 2,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX))
        return;
    for (const auto& a : dnd::shortcutActions()) {
        const std::string keys = ShortcutLabel(a.id.c_str());
        if (keys.empty()) continue;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(p.accent, "%s", keys.c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%s%s", a.group == "App" || a.group == "Pages" ? "" : (a.group + ": ").c_str(),
                    ShortcutActionLabel(a.id, a.label).c_str());
    }
    for (const Shortcut& s : kShortcuts) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(p.accent, "%s", s.keys);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(s.action);
    }
    ImGui::EndTable();
    ImGui::TextColored(p.textMuted, "Change them in Settings, Keyboard shortcuts.");
}

void DrawShortcutSheet() {
    if (g_openShortcuts) {
        ImGui::OpenPopup("Keyboard shortcuts");
        g_openShortcuts = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Keyboard shortcuts", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        DrawShortcutTable();
        ImGui::Spacing();
        if (ui::PrimaryButton("Close", ImVec2(-FLT_MIN, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void DrawCommandPalette(const std::vector<Command>& commands,
                        const std::function<std::vector<Command>(const std::string& query)>& lookup) {
    static std::string query;
    static int selected = 0;
    if (g_openPalette) {
        ImGui::OpenPopup("##command_palette");
        const char* demo = std::getenv("DND_PALETTE_QUERY"); // screenshots
        query = demo ? demo : "";
        selected = 0;
        g_openPalette = false;
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float width = std::min(ImGui::GetFontSize() * 34, vp->WorkSize.x * 0.8f);
    ImGui::SetNextWindowPos(
        ImVec2(vp->WorkPos.x + (vp->WorkSize.x - width) * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.15f));
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));
    if (!ImGui::BeginPopupModal("##command_palette", nullptr,
                                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                    ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PopStyleVar();
        return;
    }
    ImGui::PopStyleVar();

    // Rank commands by fuzzy score.
    std::vector<std::pair<int, const Command*>> matches;
    for (const Command& c : commands) {
        const int score = dnd::fuzzyScore(c.label, query);
        if (score >= 0) matches.emplace_back(score, &c);
    }
    std::stable_sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    // Reference lookups ("ref: grappled", "spell: fire", or any 3+ letters) after the commands.
    static std::vector<Command> lookups;
    static std::string lookedUp = "\x01";
    static double lookedAt = -1.0;
    // The vault and reference searches run when the query changes (and twice a second, for data still loading),
    // not every frame.
    if (lookedUp != query || ImGui::GetTime() - lookedAt > 0.5) {
        lookedUp = query;
        lookedAt = ImGui::GetTime();
        lookups = lookup ? lookup(query) : std::vector<Command>{};
    }
    const bool lookupMode = query.find(':') != std::string::npos && !lookups.empty();
    if (lookupMode) matches.clear();
    // "roll 2d20kh1+5" (or just a formula) rolls right away, on top of everything else.
    static Command rollCommand;
    {
        std::string formula = dnd::trim(query);
        const std::string lowered = dnd::toLower(formula);
        const bool prefixed = lowered.rfind("roll ", 0) == 0;
        if (prefixed) formula = dnd::trim(formula.substr(5));
        const bool rollable = (prefixed || LooksLikeDice(formula)) && dnd::DiceExpression::parse(formula).has_value();
        if (rollable) {
            rollCommand = {ICON_FA_DICE "  Roll " + formula, "Enter", [formula] { RollToHistory(formula, "dice"); }};
            matches.insert(matches.begin(), {0, &rollCommand});
        }
    }
    if (matches.size() > (lookups.empty() ? 10u : 4u)) matches.resize(lookups.empty() ? 10 : 4);
    for (const Command& c : lookups) {
        if (matches.size() >= 14) break;
        matches.emplace_back(0, &c);
    }
    selected = std::clamp(selected, 0, std::max(0, static_cast<int>(matches.size()) - 1));

    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint(
            "##query", ICON_FA_MAGNIFYING_GLASS "  Commands, notes, characters, spells... (n: c: s: i: m:)", &query))
        selected = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        selected = std::min(selected + 1, static_cast<int>(matches.size()) - 1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) selected = std::max(selected - 1, 0);

    const Command* run = nullptr;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter) && !matches.empty())
        run = matches[static_cast<std::size_t>(selected)].second;
    ImGui::Spacing();
    for (int i = 0; i < static_cast<int>(matches.size()); ++i) {
        const Command& c = *matches[static_cast<std::size_t>(i)].second;
        ImGui::PushID(i);
        const float rowRight = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        const float right = c.shortcut.empty() ? 0.0f : ImGui::CalcTextSize(c.shortcut.c_str()).x;
        // The label fits beside the shortcut or kind ("Note", "Spell") on the right.
        if (ui::FitSelectable(
                c.label, i == selected, 0,
                ImVec2(ImGui::GetContentRegionAvail().x - right - (right > 0 ? ImGui::GetStyle().ItemSpacing.x : 0.0f),
                       0)))
            run = &c;
        if (!c.shortcut.empty()) {
            ImGui::SameLine(rowRight - right);
            ImGui::TextColored(palette().textMuted, "%s", c.shortcut.c_str());
        }
        ImGui::PopID();
    }
    if (matches.empty()) ImGui::TextColored(palette().textMuted, "Nothing matches");

    if (run || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (run) run->run();
}

void DrawHistoryDrawer(ToolContext& ctx, float top, float bottom) {
    // Slide in/out animation.
    static float t = 0.0f;
    const float target = g_historyOpen ? 1.0f : 0.0f;
    const float speed = settings().animations ? ImGui::GetIO().DeltaTime * 8.0f : 1.0f;
    t = t < target ? std::min(target, t + speed) : std::max(target, t - speed);
    if (t <= 0.0f) return;

    const Palette& p = palette();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float width = ImGui::GetFontSize() * 22;
    const float eased = 1.0f - std::pow(1.0f - t, 3.0f);
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - width * eased, top));
    ImGui::SetNextWindowSize(ImVec2(width, bottom - top));
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, p.surfaceRaised);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 16));
    ImGui::Begin("##history_drawer", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    {
        ScopedFont font(fonts().heading, 1.25f);
        ImGui::TextColored(p.accent, ICON_FA_CLOCK_ROTATE_LEFT);
        ImGui::SameLine();
        ImGui::TextUnformatted("Roll history");
    }
    ImGui::SameLine();
    ui::BeginRightAligned("history_tools");
    ImGui::BeginDisabled(History().empty());
    if (ui::IconButton(ICON_FA_BROOM, "Clear history")) {
        // A real copy: the history is cleared next and the undo restores from it.
        const auto snapshot = History(); // NOLINT(performance-unnecessary-copy-initialization)
        ClearHistory();
        Toast("History cleared", ToastKind::Info, [snapshot] {
            for (auto it = snapshot.rbegin(); it != snapshot.rend(); ++it)
                PushHistory(it->pageId, it->icon, it->tool, it->text);
        });
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_XMARK, "Close (Ctrl+H)")) g_historyOpen = false;
    ui::EndRightAligned();
    ImGui::Separator();

    const auto& history = History();
    if (history.empty()) ui::EmptyState(ICON_FA_CLOCK_ROTATE_LEFT, "Every roll and result from every tool lands here.");
    for (std::size_t i = 0; i < history.size(); ++i) {
        const HistoryEntry& e = history[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(p.accent, "%s", e.icon.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s  %s%s", e.time.c_str(), e.tool.c_str(),
                           e.hidden ? "  " ICON_FA_EYE_SLASH " GM" : "");
        ImGui::SameLine();
        ui::BeginRightAligned("entry_tools");
        if (ui::IconButton(ICON_FA_ARROW_RIGHT, ("Open " + e.tool).c_str())) ctx.navigate(e.pageId.c_str());
        ImGui::SameLine();
        ui::CopyButton("copy", e.text);
        ui::EndRightAligned();
        ImGui::TextWrapped("%s", e.text.c_str());
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::End();
}

} // namespace MyApp
