#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <functional>
#include <string>

namespace MyApp {

namespace {
struct ToolCard {
    const char* pageId;
    const char* icon;
    const char* title;
    const char* description;
    const char* actionLabel;
    std::function<void(ToolContext&)> action; // empty = just open the page
};

void DrawToolCard(ToolContext& ctx, const ToolCard& card, const ImVec2& size) {
    const Palette& p = palette();
    ImGui::PushID(card.pageId);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, p.surfaceRaised);
    ImGui::PushStyleColor(ImGuiCol_Border, ui::WithAlpha(p.border, 0.7f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    ImGui::BeginChild("##card", size, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    if (hovered)
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetWindowPos(),
                                            ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(),
                                                   ImGui::GetWindowPos().y + ImGui::GetWindowHeight()),
                                            ImGui::GetColorU32(ui::WithAlpha(p.accent, 0.8f)), 8.0f, 0, 1.5f);
    {
        ScopedFont font(fonts().ui, 1.6f);
        ImGui::TextColored(p.accent, "%s", card.icon);
    }
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::TextUnformatted(card.title);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("%s", card.description);
    ImGui::PopStyleColor();

    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeight() - 14.0f);
    const ImVec4 frame = ui::Mix(p.surfaceRaised, p.border, 0.45f);
    ImGui::PushStyleColor(ImGuiCol_Button, frame);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::Mix(p.surfaceRaised, p.border, 0.75f));
    const bool actionClicked = ImGui::Button(card.actionLabel);
    ImGui::PopStyleColor(2);
    if (actionClicked) {
        if (card.action)
            card.action(ctx);
        else
            ctx.navigate(card.pageId);
    } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered()) {
        ctx.navigate(card.pageId);
    }
    ImGui::EndChild();
    ImGui::PopID();
}

void DrawRecentRolls(ToolContext& ctx) {
    const Palette& p = palette();
    const auto& history = History();
    if (history.empty()) {
        ImGui::TextColored(p.textMuted, "Results from every tool show up here.");
        return;
    }
    const std::size_t shown = std::min<std::size_t>(history.size(), 8);
    for (std::size_t i = 0; i < shown; ++i) {
        const HistoryEntry& e = history[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(p.textMuted, "%s", e.time.c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.accent, "%s", e.icon.c_str());
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        if (ImGui::Selectable(e.text.c_str())) ctx.navigate(e.pageId.c_str());
        ImGui::PopTextWrapPos();
        ui::Tooltip(("Open " + e.tool).c_str());
        ImGui::PopID();
    }
}

void DrawDataStatus(ToolContext& ctx) {
    const Palette& p = palette();
    FiveToolsStore& data = ctx.data;
    if (data.hasSpells() || data.hasLoot()) {
        ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK);
        ImGui::SameLine();
        ImGui::Text("%zu spells and %zu items loaded", data.data.spells.size(),
                    data.hasItems() ? data.data.items->items.size() : 0);
        return;
    }
    if (data.loading()) {
        ImGui::TextColored(p.textMuted, "Loading %s...", data.step().c_str());
        ImGui::ProgressBar(static_cast<float>(data.progress()) / 100.0f, ImVec2(-FLT_MIN, 0));
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped(data.attempted ? "The 5etools data folder wasn't found. Loot tables and spell import need it."
                                      : "Loot tables and spell import use 5etools data.");
    ImGui::PopStyleColor();
    if (!data.attempted) {
        if (ImGui::Button(ICON_FA_DOWNLOAD "  Load data")) data.load();
        ImGui::SameLine();
    }
    if (ImGui::Button(ICON_FA_GEAR "  Data settings")) ctx.navigate("settings");
}
} // namespace

void DrawHomePage(ToolContext& ctx) {
    static const ToolCard cards[] = {
        {"dc", ICON_FA_DICE_D20, "DC Randomizer", "Roll a difficulty class from Easy to Impossible.",
         ICON_FA_DICE "  Roll Moderate DC", [](ToolContext& c) { QuickRollDC(c, 2); }},
        {"abilities", ICON_FA_DUMBBELL, "Ability Scores", "Roll six scores and arrange them by dragging.",
         ICON_FA_DICE "  Roll stats", [](ToolContext& c) { QuickRollAbilities(c); }},
        {"spells",
         ICON_FA_BOOK_OPEN,
         "Spells",
         "Keep spell lists and prepare a random selection.",
         ICON_FA_BOOK_OPEN "  Prepare spells",
         {}},
        {"names", ICON_FA_SIGNATURE, "Names", "Instant names for any ancestry, or invented ones.",
         ICON_FA_FEATHER_POINTED "  Generate names", [](ToolContext& c) { QuickGenerateNames(c); }},
        {"encounter",
         ICON_FA_KHANDA,
         "Encounter",
         "Track initiative, turns, hit points and conditions.",
         ICON_FA_KHANDA "  Open tracker",
         {}},
        {"loot",
         ICON_FA_COINS,
         "Loot",
         "Treasure for single monsters or a whole hoard.",
         ICON_FA_COINS "  Roll treasure",
         {}},
    };

    const std::string combat = EncounterStatusLine();
    if (!combat.empty()) {
        const Palette& p = palette();
        ui::BeginCard("combat_banner");
        ImGui::AlignTextToFramePadding(); // level with the Resume button
        ImGui::TextColored(p.danger, ICON_FA_KHANDA);
        ImGui::SameLine();
        ImGui::Text("Combat in progress: %s", combat.c_str());
        ImGui::SameLine();
        if (ui::PrimaryButton("Resume")) ctx.navigate("encounter");
        ui::EndCard();
        ImGui::Spacing();
    }

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = avail > ImGui::GetFontSize() * 48 ? 3 : 2;
    const ImVec2 cardSize((avail - spacing * (columns - 1)) / columns, ImGui::GetFontSize() * 10.5f);
    for (std::size_t i = 0; i < std::size(cards); ++i) {
        if (i % static_cast<std::size_t>(columns) != 0) ImGui::SameLine();
        DrawToolCard(ctx, cards[i], cardSize);
    }

    ImGui::Spacing();
    const bool side = avail > ImGui::GetFontSize() * 40;
    const float half = side ? (avail - spacing) * 0.6f : avail;
    ImGui::BeginChild("##recent_col", ImVec2(half, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("recent", "Recent rolls", ICON_FA_CLOCK_ROTATE_LEFT);
    DrawRecentRolls(ctx);
    ui::EndCard();
    ImGui::EndChild();
    if (side) ImGui::SameLine();
    ImGui::BeginChild("##data_col", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY);
    ui::BeginCard("data", "5etools data", ICON_FA_DATABASE);
    DrawDataStatus(ctx);
    ui::EndCard();
    ImGui::EndChild();
}

} // namespace MyApp
