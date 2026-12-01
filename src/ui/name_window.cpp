#include "core/config.h"
#include "core/names.h"
#include "ui/tools.h"

#include <imgui.h>

#include <algorithm>
#include <string>
#include <vector>

namespace MyApp {

namespace {
struct NameWindowState {
    bool initialized = false;
    std::vector<dnd::NameTable> tables;
    int ancestry = 0; // index into tables; tables.size() means "Invented (syllables)"
    int gender = static_cast<int>(dnd::NameGender::Any);
    int count = 5;
    std::vector<std::string> results;
};
} // namespace

void RenderNameWindow(bool* open, dnd::Rng& rng) {
    static NameWindowState s;
    if (!s.initialized) {
        s.initialized = true;
        s.tables = dnd::loadNameTables(dnd::assetPath("data/names.txt"));
    }

    if (!ImGui::Begin("Name Generator", open)) {
        ImGui::End();
        return;
    }

    const int inventedIndex = static_cast<int>(s.tables.size());
    const char* preview =
        s.ancestry < inventedIndex ? s.tables[s.ancestry].ancestry.c_str() : "Invented (syllables)";
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::BeginCombo("Ancestry", preview)) {
        for (int i = 0; i <= inventedIndex; ++i) {
            const char* label = i < inventedIndex ? s.tables[i].ancestry.c_str() : "Invented (syllables)";
            if (ImGui::Selectable(label, s.ancestry == i)) s.ancestry = i;
        }
        ImGui::EndCombo();
    }
    if (s.tables.empty()) ImGui::TextDisabled("assets/data/names.txt not found; only invented names.");

    ImGui::BeginDisabled(s.ancestry == inventedIndex);
    ImGui::RadioButton("Any", &s.gender, static_cast<int>(dnd::NameGender::Any));
    ImGui::SameLine();
    ImGui::RadioButton("Masculine", &s.gender, static_cast<int>(dnd::NameGender::Masculine));
    ImGui::SameLine();
    ImGui::RadioButton("Feminine", &s.gender, static_cast<int>(dnd::NameGender::Feminine));
    ImGui::EndDisabled();

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::InputInt("How many", &s.count);
    s.count = std::clamp(s.count, 1, 50);

    if (ImGui::Button("Generate Names", ImVec2(-FLT_MIN, 0))) {
        s.results.clear();
        for (int i = 0; i < s.count; ++i) {
            std::string name =
                s.ancestry < inventedIndex
                    ? dnd::generateName(s.tables[s.ancestry], static_cast<dnd::NameGender>(s.gender), rng)
                    : dnd::generateSyllableName(rng) + " " + dnd::generateSyllableName(rng);
            if (!name.empty()) s.results.push_back(std::move(name));
        }
    }

    ImGui::Separator();
    for (std::size_t i = 0; i < s.results.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(s.results[i].c_str());
        ImGui::SameLine();
        ImGui::TextUnformatted(s.results[i].c_str());
        ImGui::PopID();
    }

    ImGui::End();
}

} // namespace MyApp
