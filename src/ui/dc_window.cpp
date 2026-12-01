#include "core/dc.h"
#include "ui/tools.h"

#include <imgui.h>

#include <deque>
#include <string>

namespace MyApp {

namespace {
struct DCRoll {
    dnd::Difficulty difficulty;
    int dc;
};

struct DCWindowState {
    int selected = static_cast<int>(dnd::Difficulty::Average);
    std::deque<DCRoll> history; // most recent first
};

constexpr std::size_t kHistorySize = 10;
} // namespace

void RenderDCWindow(bool* open, dnd::Rng& rng) {
    static DCWindowState s;

    if (!ImGui::Begin("DC Randomizer", open)) {
        ImGui::End();
        return;
    }

    ImGui::TextWrapped("Rolls a difficulty class within %d of the base for the chosen difficulty.",
                       dnd::kDCDeviation);
    ImGui::Spacing();

    for (auto d : dnd::kAllDifficulties) {
        const int i = static_cast<int>(d);
        std::string label = std::string(dnd::difficultyName(d)) + " (" +
                            std::to_string(dnd::baseDC(d)) + ")";
        ImGui::RadioButton(label.c_str(), &s.selected, i);
    }

    ImGui::Spacing();
    if (ImGui::Button("Roll DC", ImVec2(-FLT_MIN, 0))) {
        const auto d = static_cast<dnd::Difficulty>(s.selected);
        s.history.push_front({d, dnd::rollDC(d, rng)});
        if (s.history.size() > kHistorySize) s.history.pop_back();
    }

    ImGui::Separator();
    if (s.history.empty()) {
        ImGui::TextDisabled("Press \"Roll DC\" to generate a value.");
    } else {
        const DCRoll& last = s.history.front();
        ImGui::Text("%s", dnd::difficultyName(last.difficulty));
        ImGui::SetWindowFontScale(3.0f);
        ImGui::Text("DC %d", last.dc);
        ImGui::SetWindowFontScale(1.0f);

        if (s.history.size() > 1) {
            ImGui::SeparatorText("History");
            for (std::size_t i = 1; i < s.history.size(); ++i)
                ImGui::BulletText("DC %d  (%s)", s.history[i].dc,
                                  dnd::difficultyName(s.history[i].difficulty));
            if (ImGui::SmallButton("Clear history")) s.history.resize(1);
        }
    }

    ImGui::End();
}

} // namespace MyApp
