#include "core/ability_scores.h"
#include "core/fivetools.h"
#include "core/settings.h"
#include "core/storage.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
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
enum Method { kBounded = 0, kFourD6 = 1, kPointBuy = 2, kArray = 3 };
constexpr int kStandardArrayTotal = 15 + 14 + 13 + 12 + 10 + 8; // 72
constexpr const char* kPayload = "DND_ABILITY_SCORE";

struct AbilityPageState {
    int method = kBounded;
    int minTotal = 72;
    int maxTotal = 90;
    bool hasResult = false;
    std::array<int, 6> rolled{};                   // the six rolled values
    std::array<int, 6> assigned{0, 1, 2, 3, 4, 5}; // assigned[ability] = index into rolled (always a permutation)
    dnd::AbilityScores pointBuy{8, 8, 8, 8, 8, 8};
    // Bonuses
    bool bonuses = false;
    int ancestry = 0; // index into ancestries2014()
    int mode2024 = 0; // 0: +2 / +1, 1: +1 / +1 / +1
    int plusTwo = 0, plusOne = 1;
    std::array<bool, 6> picks{}; // free +1 choices
    std::string saveTo;          // PC note path (relative to the vault)
};

AbilityPageState& state() {
    static AbilityPageState s;
    return s;
}

int baseFor(const AbilityPageState& s, int ability) {
    if (s.method == kPointBuy) return s.pointBuy[static_cast<std::size_t>(ability)];
    return s.rolled[static_cast<std::size_t>(s.assigned[static_cast<std::size_t>(ability)])];
}

// Number of free +1 picks allowed by the current bonus rule.
int freePicks(const AbilityPageState& s) {
    if (settings().rulesEdition == 2024) return s.mode2024 == 1 ? 3 : 0;
    return std::max(0, dnd::ancestries2014()[static_cast<std::size_t>(s.ancestry)].freeChoices);
}

bool usesPlusTwoPlusOne(const AbilityPageState& s) {
    if (settings().rulesEdition == 2024) return s.mode2024 == 0;
    return dnd::ancestries2014()[static_cast<std::size_t>(s.ancestry)].freeChoices < 0;
}

dnd::AbilityScores bonusScores(const AbilityPageState& s) {
    dnd::AbilityScores bonus{};
    if (!s.bonuses) return bonus;
    if (settings().rulesEdition != 2024) bonus = dnd::ancestries2014()[static_cast<std::size_t>(s.ancestry)].fixed;
    if (usesPlusTwoPlusOne(s)) {
        bonus[static_cast<std::size_t>(s.plusTwo)] += 2;
        if (s.plusOne != s.plusTwo) bonus[static_cast<std::size_t>(s.plusOne)] += 1;
    }
    int left = freePicks(s);
    for (std::size_t i = 0; i < 6 && left > 0; ++i)
        if (s.picks[i]) {
            ++bonus[i];
            --left;
        }
    return bonus;
}

dnd::AbilityScores finalScores(const AbilityPageState& s) {
    dnd::AbilityScores base{};
    for (int i = 0; i < 6; ++i) base[static_cast<std::size_t>(i)] = baseFor(s, i);
    return dnd::applyBonuses(base, bonusScores(s));
}

int scoreFor(const AbilityPageState& s, int ability) { return finalScores(s)[static_cast<std::size_t>(ability)]; }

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
    if (s.method == kPointBuy || s.method == kArray) s.method = kBounded;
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
    const char* methods[] = {ICON_FA_SLIDERS "  Bounded total", ICON_FA_DICE "  4d6 drop lowest",
                             ICON_FA_COINS "  Point buy", ICON_FA_LIST_OL "  Standard array"};
    const int before = s.method;
    ui::SegmentedControl("method", methods, 4, &s.method);
    if (s.method != before) {
        if (s.method == kArray) {
            s.rolled = dnd::kStandardArray;
            std::iota(s.assigned.begin(), s.assigned.end(), 0);
            s.hasResult = true;
        } else if (s.method == kPointBuy) {
            s.hasResult = true;
        } else if (before == kArray || before == kPointBuy) {
            s.hasResult = false;
        }
    }
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_CIRCLE_QUESTION).x);
    static const char* help[] = {
        "Six scores from 3 to 18, re-rolled until their total lands in the chosen range.",
        "For each score roll four d6 and drop the lowest die (the standard method).",
        "Spend 27 points on scores from 8 to 15.\nCosts: 8:0  9:1  10:2  11:3  12:4  13:5  14:7  15:9",
        "15, 14, 13, 12, 10 and 8 - drag them onto the abilities you want."};
    ui::HelpMarker(help[s.method]);
    if (s.method == kPointBuy || s.method == kArray) return;
    if (s.method == kBounded) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        ImGui::DragIntRange2("Total range", &s.minTotal, &s.maxTotal, 0.4f, dnd::kMinPossibleTotal,
                             dnd::kMaxPossibleTotal, "Min %d", "Max %d", ImGuiSliderFlags_AlwaysClamp);
        ui::Tooltip("Drag or double-click to type. Standard array total is 72.");
    }
    ImGui::Spacing();
    if (ui::PrimaryButton(ICON_FA_DICE "  Roll ability scores", ImVec2(ImGui::GetFontSize() * 14, 0))) roll(ctx);
    if (s.hasResult) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_XMARK "  Clear")) s.hasResult = false;
    }
}

void DrawTiles(ToolContext& ctx, AbilityPageState& s) {
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = avail > ImGui::GetFontSize() * 36 ? 6 : 3;
    const float tileW = (avail - spacing * (columns - 1)) / columns;
    const ImVec2 tileSize(tileW, ImGui::GetFontSize() * 6.2f);
    const auto finals = finalScores(s);
    const int highest = *std::max_element(finals.begin(), finals.end());

    for (int i = 0; i < 6; ++i) {
        if (i % columns != 0) ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushID(i);
        const int score = scoreFor(s, i);
        const int base = baseFor(s, i);
        const std::string sub =
            modText(score) +
            (score != base ? "   (" + std::to_string(base) + " + " + std::to_string(score - base) + ")" : "");
        ui::StatTile("##tile", dnd::kAbilityNames[static_cast<std::size_t>(i)], std::to_string(score).c_str(),
                     sub.c_str(), tileSize, score == highest);
        if (s.method == kPointBuy) {
            int& value = s.pointBuy[static_cast<std::size_t>(i)];
            const int left = dnd::kPointBuyBudget - dnd::pointBuyTotal(s.pointBuy);
            const float bw = ImGui::GetFrameHeight();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (tileW - bw * 2 - spacing) * 0.5f);
            ImGui::BeginDisabled(value <= dnd::kPointBuyMin);
            if (ui::IconOnlyButton(ICON_FA_MINUS, "##minus", ImVec2(bw, 0))) --value;
            ImGui::EndDisabled();
            ImGui::SameLine();
            const bool canRaise =
                value < dnd::kPointBuyMax && dnd::pointBuyCost(value + 1) - dnd::pointBuyCost(value) <= left;
            ImGui::BeginDisabled(!canRaise);
            if (ui::IconOnlyButton(ICON_FA_PLUS, "##plus", ImVec2(bw, 0))) ++value;
            ImGui::EndDisabled();
            ImGui::PopID();
            ImGui::EndGroup();
            continue;
        }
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
        if (s.method == kArray)
            ImGui::Dummy(ImVec2(bw, bw));
        else if (ui::IconButton(ICON_FA_ROTATE, "Re-roll just this score"))
            rerollOne(ctx, i);
        ImGui::PopID();
        ImGui::EndGroup();
    }
}

void DrawBonuses(AbilityPageState& s) {
    const Palette& p = palette();
    const bool is2024 = settings().rulesEdition == 2024;
    ImGui::Checkbox(is2024 ? "Background bonuses (2024 rules)" : "Ancestry bonuses (2014 rules)", &s.bonuses);
    ImGui::SameLine();
    ui::HelpMarker(is2024 ? "2024: your background gives +2 and +1, or +1 to three abilities."
                          : "2014: your ancestry (race) gives fixed bonuses. Change the rules in Settings.");
    if (!s.bonuses) return;
    if (is2024) {
        const char* modes[] = {"+2 / +1", "+1 / +1 / +1"};
        ui::SegmentedControl("mode2024", modes, 2, &s.mode2024);
    } else {
        const auto& list = dnd::ancestries2014();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        if (ImGui::BeginCombo("Ancestry", list[static_cast<std::size_t>(s.ancestry)].name.c_str())) {
            for (int i = 0; i < static_cast<int>(list.size()); ++i)
                if (ui::Selectable(list[static_cast<std::size_t>(i)].name.c_str(), i == s.ancestry)) {
                    s.ancestry = i;
                    s.picks = {};
                }
            ImGui::EndCombo();
        }
    }
    auto abilityCombo = [](const char* label, int* value) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        if (ImGui::BeginCombo(label, dnd::kAbilityNames[static_cast<std::size_t>(*value)])) {
            for (int i = 0; i < 6; ++i)
                if (ui::Selectable(dnd::kAbilityNames[static_cast<std::size_t>(i)], i == *value)) *value = i;
            ImGui::EndCombo();
        }
    };
    if (usesPlusTwoPlusOne(s)) {
        abilityCombo("+2", &s.plusTwo);
        ImGui::SameLine(0, 16);
        abilityCombo("+1", &s.plusOne);
        if (s.plusOne == s.plusTwo) ImGui::TextColored(p.warning, "Pick two different abilities.");
    }
    if (const int allowed = freePicks(s); allowed > 0) {
        int chosen = 0;
        for (bool b : s.picks) chosen += b ? 1 : 0;
        ImGui::TextColored(p.textMuted, "+1 to %d abilities of your choice (%d picked):", allowed, chosen);
        const auto fixed =
            is2024 ? dnd::AbilityScores{} : dnd::ancestries2014()[static_cast<std::size_t>(s.ancestry)].fixed;
        for (int i = 0; i < 6; ++i) {
            ImGui::SameLine();
            bool on = s.picks[static_cast<std::size_t>(i)];
            // Half-Elf: the free +1s go to abilities other than the fixed CHA +2.
            ImGui::BeginDisabled((!on && chosen >= allowed) || fixed[static_cast<std::size_t>(i)] > 0);
            if (ImGui::Checkbox(dnd::kAbilityNames[static_cast<std::size_t>(i)], &on))
                s.picks[static_cast<std::size_t>(i)] = on;
            ImGui::EndDisabled();
        }
    }
}

// Writes the final scores into a PC note's frontmatter (asks before replacing different values).
void saveToNote(const std::string& relativePath, const dnd::AbilityScores& scores, bool confirmed) {
    const std::string path = settings().vaultPath + "/" + relativePath;
    const auto text = dnd::readTextFile(path);
    if (!text) {
        Toast("Couldn't read " + relativePath, ToastKind::Error);
        return;
    }
    const auto conflicts = dnd::conflictingScores(*text, scores);
    if (!conflicts.empty() && !confirmed) {
        std::string list;
        for (const auto& c : conflicts) list += (list.empty() ? "" : ", ") + c;
        ui::RequestConfirm("Replace ability scores?", "The note already has different values for " + list + ".",
                           "Replace", [relativePath, scores] { saveToNote(relativePath, scores, true); });
        return;
    }
    std::string error;
    if (!dnd::writeFileAtomic(path, dnd::scoresIntoNote(*text, scores), &error)) {
        Toast("Couldn't save: " + error, ToastKind::Error);
        return;
    }
    vaultStore().refreshSoon();
    Toast("Saved the scores to " + relativePath, ToastKind::Success);
}

void DrawSaveToNote(AbilityPageState& s) {
    const auto& notes = campaigns().pcNotes;
    if (!campaigns().vaultConnected()) return;
    if (ui::Button(ICON_FA_FILE_EXPORT "  Save to PC note")) ImGui::OpenPopup("save_scores");
    ui::Tooltip("Writes str, dex, con, int, wis and cha to a PC note's properties");
    if (!ImGui::BeginPopup("save_scores")) return;
    if (notes.empty()) {
        ImGui::TextColored(palette().textMuted, "No notes tagged \"pc\" in the vault.");
    } else {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        std::string current = "Choose a PC note";
        for (const auto& n : notes)
            if (n.relativePath == s.saveTo) current = n.title;
        if (ImGui::BeginCombo("##pcnote", current.c_str())) {
            for (const auto& n : notes)
                if (ui::Selectable(n.title.c_str(), n.relativePath == s.saveTo)) s.saveTo = n.relativePath;
            ImGui::EndCombo();
        }
        ImGui::BeginDisabled(s.saveTo.empty());
        if (ui::PrimaryButton("Save")) {
            saveToNote(s.saveTo, finalScores(s), false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
    }
    ImGui::EndPopup();
}

void DrawSummary(AbilityPageState& s) {
    const Palette& p = palette();
    if (s.method == kPointBuy) {
        const int spent = dnd::pointBuyTotal(s.pointBuy);
        const int left = dnd::kPointBuyBudget - spent;
        ImGui::TextColored(left == 0 ? p.success : p.accent, ICON_FA_COINS "  %d of %d points left", left,
                           dnd::kPointBuyBudget);
        ImGui::SameLine(0, 24);
        if (ui::Button(ICON_FA_ROTATE_LEFT "  Reset")) s.pointBuy.fill(8);
        ImGui::SameLine();
        ui::CopyButton("copy_scores", summary(s), "Copy the scores");
        ImGui::SameLine();
        DrawSaveToNote(s);
        ImGui::Spacing();
        DrawBonuses(s);
        return;
    }
    dnd::AbilityScores base{};
    for (int i = 0; i < 6; ++i) base[static_cast<std::size_t>(i)] = baseFor(s, i);
    const int total = dnd::totalOf(base);
    int modSum = 0;
    for (int v : base) modSum += dnd::abilityModifier(v);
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
    if (ui::Button(ICON_FA_ARROW_DOWN_WIDE_SHORT "  Sort high to low")) sortHighToLow(s);
    ui::Tooltip("Put the highest score in STR, next in DEX, and so on - then drag to taste");
    ImGui::SameLine();
    if (s.method != kArray) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_SHUFFLE "  Rolled order")) std::iota(s.assigned.begin(), s.assigned.end(), 0);
    }
    ImGui::SameLine();
    ui::CopyButton("copy_scores", summary(s), "Copy the scores");
    ImGui::SameLine();
    DrawSaveToNote(s);
    ImGui::Spacing();
    DrawBonuses(s);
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
        ui::SectionLabel(s.method == kPointBuy ? "Scores - spend points with - / +"
                                               : "Scores - drag tiles to rearrange");
        DrawTiles(ctx, s);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        DrawSummary(s);
    }
    ui::EndCard();
}

} // namespace MyApp
