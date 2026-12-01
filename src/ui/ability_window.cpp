#include "core/ability_scores.h"
#include "ui/tools.h"

#include <imgui.h>

#include <algorithm>
#include <optional>

namespace MyApp {

namespace {
enum class Method { BoundedUniform = 0, FourD6DropLowest = 1 };

struct AbilityWindowState {
    int method = static_cast<int>(Method::BoundedUniform);
    int minTotal = 72;
    int maxTotal = 90;
    std::optional<dnd::AbilityScores> result;
    bool gaveUp = false;
};
} // namespace

void RenderAbilityScoreWindow(bool* open, dnd::Rng& rng) {
    static AbilityWindowState s;

    if (!ImGui::Begin("Ability Score Generator", open)) {
        ImGui::End();
        return;
    }

    ImGui::RadioButton("Bounded total (3-18 each)", &s.method,
                       static_cast<int>(Method::BoundedUniform));
    ImGui::SameLine();
    ImGui::RadioButton("4d6 drop lowest", &s.method, static_cast<int>(Method::FourD6DropLowest));

    if (s.method == static_cast<int>(Method::BoundedUniform)) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        ImGui::InputInt("Min total", &s.minTotal);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        ImGui::InputInt("Max total", &s.maxTotal);
        s.minTotal = std::clamp(s.minTotal, dnd::kMinPossibleTotal, dnd::kMaxPossibleTotal);
        s.maxTotal = std::clamp(s.maxTotal, s.minTotal, dnd::kMaxPossibleTotal);
    }

    if (ImGui::Button("Roll Ability Scores", ImVec2(-FLT_MIN, 0))) {
        if (s.method == static_cast<int>(Method::BoundedUniform)) {
            auto rolled = dnd::rollBoundedUniform(s.minTotal, s.maxTotal, rng);
            s.gaveUp = !rolled;
            if (rolled) s.result = rolled;
        } else {
            s.result = dnd::roll4d6DropLowest(rng);
            s.gaveUp = false;
        }
    }

    ImGui::Separator();
    if (s.gaveUp)
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f),
                           "Couldn't roll a set in that total range; try wider bounds.");
    if (!s.result) {
        ImGui::TextDisabled("Press \"Roll Ability Scores\" to generate a set.");
        ImGui::End();
        return;
    }

    const auto& scores = *s.result;
    if (ImGui::BeginTable("scores", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
        for (const char* name : dnd::kAbilityNames) ImGui::TableSetupColumn(name);
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        for (int score : scores) {
            ImGui::TableNextColumn();
            ImGui::SetWindowFontScale(1.8f);
            ImGui::Text("%d", score);
            ImGui::SetWindowFontScale(1.0f);
            const int mod = dnd::abilityModifier(score);
            ImGui::TextDisabled("%s%d", mod >= 0 ? "+" : "", mod);
        }
        ImGui::EndTable();
    }

    int sorted[6];
    std::copy(scores.begin(), scores.end(), sorted);
    std::sort(sorted, sorted + 6, std::greater<int>());
    ImGui::Text("Total: %d", dnd::totalOf(scores));
    ImGui::Text("Sorted: %d, %d, %d, %d, %d, %d", sorted[0], sorted[1], sorted[2], sorted[3],
                sorted[4], sorted[5]);

    ImGui::End();
}

} // namespace MyApp
