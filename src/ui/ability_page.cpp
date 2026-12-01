#include "core/ability_scores.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <numeric>
#include <string>

namespace MyApp {

namespace {
enum Method { kBounded = 0, kFourD6 = 1 };
constexpr int kStandardArrayTotal = 15 + 14 + 13 + 12 + 10 + 8; // 72
constexpr const char* kPayload = "DND_ABILITY_SCORE";

struct AbilityPageState {
    int method = kBounded;
    int minTotal = 72;
    int maxTotal = 90;
    bool hasResult = false;
    std::array<int, 6> rolled{};   // the six rolled values
    std::array<int, 6> assigned{}; // assigned[ability] = index into rolled (always a permutation)
};

AbilityPageState& state() {
    static AbilityPageState s;
    return s;
}

int scoreFor(const AbilityPageState& s, int ability) {
    return s.rolled[static_cast<std::size_t>(s.assigned[static_cast<std::size_t>(ability)])];
}

std::string modText(int score) {
    const int mod = dnd::abilityModifier(score);
    return (mod >= 0 ? "+" : "") + std::to_string(mod);
}

std::string summary(const AbilityPageState& s) {
    std::string text;
    for (int i = 0; i < 6; ++i) {
        if (i) text += ", ";
        text += std::string(dnd::kAbilityNames[static_cast<std::size_t>(i)]) + " " + std::to_string(scoreFor(s, i)) +
                " (" + modText(scoreFor(s, i)) + ")";
    }
    return text;
}

void roll(ToolContext& ctx) {
    AbilityPageState& s = state();
    std::optional<dnd::AbilityScores> result = s.method == kBounded
                                                   ? dnd::rollBoundedUniform(s.minTotal, s.maxTotal, ctx.rng)
                                                   : std::optional<dnd::AbilityScores>(dnd::roll4d6DropLowest(ctx.rng));
    if (!result) {
        Toast("Couldn't roll a set in that total range - try wider bounds.", ToastKind::Warning);
        return;
    }
    s.rolled = *result;
    std::iota(s.assigned.begin(), s.assigned.end(), 0);
    s.hasResult = true;
    PushHistory("abilities", ICON_FA_DUMBBELL, "Abilities",
                summary(s) + "  [total " + std::to_string(dnd::totalOf(s.rolled)) + "]");
}

void rerollOne(ToolContext& ctx, int ability) {
    AbilityPageState& s = state();
    int& value = s.rolled[static_cast<std::size_t>(s.assigned[static_cast<std::size_t>(ability)])];
    value = s.method == kBounded ? ctx.rng.uniform(3, 18) : dnd::roll4d6DropLowest(ctx.rng)[0];
}

void swapAbilities(AbilityPageState& s, int a, int b) {
    std::swap(s.assigned[static_cast<std::size_t>(a)], s.assigned[static_cast<std::size_t>(b)]);
}

void sortHighToLow(AbilityPageState& s) {
    std::iota(s.assigned.begin(), s.assigned.end(), 0);
    std::sort(s.assigned.begin(), s.assigned.end(), [&](int x, int y) {
        return s.rolled[static_cast<std::size_t>(x)] > s.rolled[static_cast<std::size_t>(y)];
    });
}

void DrawControls(ToolContext& ctx, AbilityPageState& s) {
    ui::SectionLabel("Method");
    const char* methods[] = {ICON_FA_SLIDERS "  Bounded total", ICON_FA_DICE "  4d6 drop lowest"};
    ui::SegmentedControl("method", methods, 2, &s.method);
    ImGui::SameLine();
    ui::HelpMarker(s.method == kBounded
                       ? "Six scores from 3 to 18, re-rolled until their total lands in the chosen range."
                       : "For each score roll four d6 and drop the lowest die (the standard method).");
    if (s.method == kBounded) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        ImGui::DragIntRange2("Total range", &s.minTotal, &s.maxTotal, 0.4f, dnd::kMinPossibleTotal,
                             dnd::kMaxPossibleTotal, "Min %d", "Max %d", ImGuiSliderFlags_AlwaysClamp);
        ui::Tooltip("Drag or double-click to type. Standard array total is 72.");
    }
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_DICE "  Roll ability scores", ImVec2(ImGui::GetFontSize() * 14, 0))) roll(ctx);
}

void DrawTiles(ToolContext& ctx, AbilityPageState& s) {
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = avail > ImGui::GetFontSize() * 36 ? 6 : 3;
    const float tileW = (avail - spacing * (columns - 1)) / columns;
    const ImVec2 tileSize(tileW, ImGui::GetFontSize() * 6.2f);
    const int highest = *std::max_element(s.rolled.begin(), s.rolled.end());

    for (int i = 0; i < 6; ++i) {
        if (i % columns != 0) ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushID(i);
        const int score = scoreFor(s, i);
        ui::StatTile("##tile", dnd::kAbilityNames[static_cast<std::size_t>(i)], std::to_string(score).c_str(),
                     modText(score).c_str(), tileSize, score == highest);
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload(kPayload, &i, sizeof(int));
            ImGui::Text(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT "  %s %d", dnd::kAbilityNames[static_cast<std::size_t>(i)],
                        score);
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPayload))
                swapAbilities(s, *static_cast<const int*>(payload->Data), i);
            ImGui::EndDragDropTarget();
        }
        ui::Tooltip("Drag onto another ability to swap");
        const float bw = ImGui::GetFrameHeight();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (tileW - bw) * 0.5f);
        if (ui::IconButton(ICON_FA_ROTATE, "Re-roll just this score")) rerollOne(ctx, i);
        ImGui::PopID();
        ImGui::EndGroup();
    }
}

void DrawSummary(AbilityPageState& s) {
    const Palette& p = palette();
    const int total = dnd::totalOf(s.rolled);
    int modSum = 0;
    for (int v : s.rolled) modSum += dnd::abilityModifier(v);
    const int vsStandard = total - kStandardArrayTotal;

    ImGui::Text("Total %d", total);
    ImGui::SameLine(0, 24);
    ImGui::Text("Average %.1f", total / 6.0);
    ImGui::SameLine(0, 24);
    ImGui::Text("Modifiers %+d", modSum);
    ImGui::SameLine(0, 24);
    const ImVec4 color = vsStandard > 0 ? p.success : vsStandard < 0 ? p.danger : p.textMuted;
    ImGui::TextColored(color,
                       vsStandard == 0  ? "Same as the standard array"
                       : vsStandard > 0 ? "%+d above the standard array"
                                        : "%+d below the standard array",
                       vsStandard);

    ImGui::Spacing();
    if (ImGui::Button(ICON_FA_ARROW_DOWN_WIDE_SHORT "  Sort high to low")) sortHighToLow(s);
    ui::Tooltip("Put the highest score in STR, next in DEX, and so on - then drag to taste");
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_SHUFFLE "  Rolled order")) std::iota(s.assigned.begin(), s.assigned.end(), 0);
    ImGui::SameLine();
    ui::CopyButton("copy_scores", summary(s), "Copy the scores");
}
} // namespace

void QuickRollAbilities(ToolContext& ctx) { roll(ctx); }

void DrawAbilityPage(ToolContext& ctx) {
    AbilityPageState& s = state();

    ui::BeginCard("controls");
    DrawControls(ctx, s);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("scores");
    if (!s.hasResult) {
        ui::EmptyState(ICON_FA_DUMBBELL, "Roll a set to see your six ability scores here.");
    } else {
        ui::SectionLabel("Scores - drag tiles to rearrange");
        DrawTiles(ctx, s);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        DrawSummary(s);
    }
    ui::EndCard();
}

} // namespace MyApp
