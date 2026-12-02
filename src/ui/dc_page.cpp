#include "core/dc.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/shortcuts.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <deque>
#include <string>

namespace MyApp {

namespace {
struct DCRoll {
    dnd::Difficulty difficulty;
    int dc;
};

struct DCPageState {
    int selected = static_cast<int>(dnd::Difficulty::Moderate);
    std::deque<DCRoll> rolls; // most recent first
};

DCPageState& state() {
    static DCPageState s;
    return s;
}

constexpr std::size_t kHistorySize = 12;

// Green (easy) to red (impossible).
ImVec4 difficultyColor(dnd::Difficulty d) {
    const Palette& p = palette();
    const float t = static_cast<float>(d) / 5.0f;
    return t < 0.5f ? ui::Mix(p.success, p.warning, t * 2.0f) : ui::Mix(p.warning, p.danger, (t - 0.5f) * 2.0f);
}

void roll(ToolContext& ctx, dnd::Difficulty d) {
    DCPageState& s = state();
    s.selected = static_cast<int>(d);
    const int dc = dnd::rollDC(d, ctx.rng);
    s.rolls.push_front({d, dc});
    if (s.rolls.size() > kHistorySize) s.rolls.pop_back();
    PushHistory("dc", ICON_FA_DICE_D20, "DC", std::string(dnd::difficultyName(d)) + ": DC " + std::to_string(dc));
}

// Clickable card for one difficulty. Returns true when clicked.
bool DifficultyCard(dnd::Difficulty d, bool selected, const ImVec2& size, int hotkey) {
    const Palette& p = palette();
    const ImVec4 color = difficultyColor(d);
    ImGui::PushID(static_cast<int>(d));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##card", size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(pos, max, ImGui::GetColorU32(hovered ? p.surfaceHover : p.surfaceRaised), 8.0f);
    dl->AddRect(pos, max, ImGui::GetColorU32(selected ? color : ui::WithAlpha(p.border, 0.7f)), 8.0f, 0,
                selected ? 2.0f : 1.0f);
    dl->AddRectFilled(ImVec2(pos.x, pos.y + 8.0f), ImVec2(pos.x + 4.0f, max.y - 8.0f), ImGui::GetColorU32(color), 2.0f);

    const float pad = ImGui::GetFontSize() * 0.9f;
    const float base = ImGui::GetStyle().FontSizeBase;
    ImGui::PushFont(fonts().heading, base * 1.15f);
    dl->AddText(ImVec2(pos.x + pad, pos.y + pad * 0.8f), ImGui::GetColorU32(p.text), dnd::difficultyName(d));
    ImGui::PopFont();
    const std::string sub = d == dnd::Difficulty::Impossible
                                ? "Always DC 30"
                                : "DC " + std::to_string(dnd::baseDC(d) - dnd::kDCDeviation) + " - " +
                                      std::to_string(dnd::baseDC(d) + dnd::kDCDeviation);
    dl->AddText(ImVec2(pos.x + pad, pos.y + size.y - pad - ImGui::GetFontSize()), ImGui::GetColorU32(p.textMuted),
                sub.c_str());

    ImGui::PushFont(fonts().heading, base * 2.0f);
    const std::string baseText = std::to_string(dnd::baseDC(d));
    const ImVec2 bs = ImGui::CalcTextSize(baseText.c_str());
    dl->AddText(ImVec2(max.x - bs.x - pad, pos.y + (size.y - bs.y) * 0.5f),
                ImGui::GetColorU32(ui::WithAlpha(color, 0.9f)), baseText.c_str());
    ImGui::PopFont();
    const std::string key = std::to_string(hotkey);
    dl->AddText(ImVec2(max.x - pad - ImGui::CalcTextSize(key.c_str()).x, pos.y + pad * 0.5f),
                ImGui::GetColorU32(ui::WithAlpha(p.textMuted, 0.6f)), key.c_str());
    ImGui::PopID();
    if (hovered) ui::Tooltip("Click or press the number key to roll");
    return clicked;
}
} // namespace

void QuickRollDC(ToolContext& ctx, int difficulty) { roll(ctx, static_cast<dnd::Difficulty>(difficulty)); }

void DrawDCPage(ToolContext& ctx) {
    DCPageState& s = state();
    const Palette& p = palette();

    // Number keys 1-6 roll a difficulty while this page has focus and no text field is active.
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput)
        for (int i = 0; i < 6; ++i)
            if (ShortcutKeyPressed(("dc" + std::to_string(i + 1)).c_str()))
                roll(ctx, dnd::kAllDifficulties[static_cast<std::size_t>(i)]);

    ui::SectionLabel("Choose a difficulty to roll");
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const int columns = avail > ImGui::GetFontSize() * 40 ? 3 : 2;
    const ImVec2 cardSize((avail - spacing * (columns - 1)) / columns, ImGui::GetFontSize() * 5.0f);
    for (std::size_t i = 0; i < dnd::kAllDifficulties.size(); ++i) {
        if (i % static_cast<std::size_t>(columns) != 0) ImGui::SameLine();
        const dnd::Difficulty d = dnd::kAllDifficulties[i];
        if (DifficultyCard(d, s.selected == static_cast<int>(d) && !s.rolls.empty(), cardSize, static_cast<int>(i) + 1))
            roll(ctx, d);
    }

    ImGui::Spacing();
    ui::BeginCard("result");
    if (s.rolls.empty()) {
        ui::EmptyState(ICON_FA_DICE_D20, "Pick a difficulty above (or press 1-6) to roll a DC.");
    } else {
        const DCRoll& last = s.rolls.front();
        const ImVec4 color = difficultyColor(last.difficulty);
        ui::SectionLabel("Result");
        ui::BigResult("dc_result", last.dc, "DC ", 3.6f, &color);
        const int diff = last.dc - dnd::baseDC(last.difficulty);
        if (last.difficulty == dnd::Difficulty::Impossible)
            ImGui::TextColored(p.textMuted, "%s - fixed", dnd::difficultyName(last.difficulty));
        else if (diff == 0)
            ImGui::TextColored(p.textMuted, "%s - exactly the base DC", dnd::difficultyName(last.difficulty));
        else
            ImGui::TextColored(p.textMuted, "%s - %+d from base %d", dnd::difficultyName(last.difficulty), diff,
                               dnd::baseDC(last.difficulty));
        ImGui::SameLine();
        ui::CopyButton("copy_dc", "DC " + std::to_string(last.dc));

        if (s.rolls.size() > 1) {
            ImGui::Spacing();
            ui::SectionLabel("Previous rolls");
            for (std::size_t i = 1; i < s.rolls.size(); ++i) {
                if (i > 1) ImGui::SameLine();
                const std::string label = std::to_string(s.rolls[i].dc) + "##" + std::to_string(i);
                ImGui::PushID(static_cast<int>(i));
                ui::Chip(label.c_str(), difficultyColor(s.rolls[i].difficulty));
                ImGui::PopID();
                ui::Tooltip(dnd::difficultyName(s.rolls[i].difficulty));
            }
            ImGui::SameLine();
            if (ui::IconButton(ICON_FA_BROOM, "Clear previous rolls")) s.rolls.resize(1);
        }
    }
    ui::EndCard();
}

} // namespace MyApp
