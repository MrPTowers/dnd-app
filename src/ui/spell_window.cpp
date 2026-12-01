#include "core/config.h"
#include "core/spells.h"
#include "ui/fivetools_store.h"
#include "ui/tools.h"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <string>

namespace MyApp {

namespace {
struct SpellWindowState {
    bool initialized = false;
    std::string listPath;   // editable path of the spell list file
    dnd::SpellList spells;  // the editable spell list
    std::string newSpell;   // text in the "add spell" field
    std::string status;     // feedback from load/save/add
    int preparedCount = 4;
    dnd::SpellList prepared;
    bool dirty = false;     // unsaved changes to the list
    // 5etools import filters
    int importClass = 0;    // index into class names; 0 = any class
    int importMinLevel = 0;
    int importMaxLevel = 1;
};

void RenderFiveToolsImport(SpellWindowState& s) {
    FiveToolsStore& store = fiveTools();
    store.ensureLoaded();
    if (!store.hasSpells()) {
        ImGui::TextWrapped("No 5etools spell data loaded. Set it up in Tools > 5etools Data.");
        return;
    }

    static std::vector<std::string> classes;
    static int classesFor = -1;
    if (classesFor != store.generation) { // recompute after a reload
        classes = dnd::spellClassNames(store.data.spells);
        classes.insert(classes.begin(), "Any class");
        classesFor = store.generation;
        s.importClass = 0;
    }

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::BeginCombo("Class", classes[s.importClass].c_str())) {
        for (int i = 0; i < static_cast<int>(classes.size()); ++i)
            if (ImGui::Selectable(classes[i].c_str(), s.importClass == i)) s.importClass = i;
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    ImGui::SliderInt("Min level", &s.importMinLevel, 0, 9, s.importMinLevel == 0 ? "Cantrip" : "%d");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    ImGui::SliderInt("Max level", &s.importMaxLevel, 0, 9, s.importMaxLevel == 0 ? "Cantrip" : "%d");
    s.importMaxLevel = std::max(s.importMaxLevel, s.importMinLevel);

    const std::string className = s.importClass == 0 ? "" : classes[s.importClass];
    const auto matches = dnd::filterSpells(store.data.spells, className, s.importMinLevel, s.importMaxLevel);
    ImGui::Text("%zu matching spells", matches.size());

    auto addMatches = [&](bool replace) {
        if (replace) s.spells.clear();
        int added = 0;
        for (const dnd::Spell* spell : matches) added += dnd::addSpell(s.spells, spell->name) ? 1 : 0;
        s.dirty = true;
        s.status = "Imported " + std::to_string(added) + " spells from 5etools.";
    };
    ImGui::BeginDisabled(matches.empty());
    if (ImGui::Button("Add to list")) addMatches(false);
    ImGui::SameLine();
    if (ImGui::Button("Replace list")) addMatches(true);
    ImGui::EndDisabled();
}

void LoadList(SpellWindowState& s) {
    if (auto loaded = dnd::loadSpellList(dnd::resolveAssetPath(s.listPath))) {
        s.spells = std::move(*loaded);
        s.status = "Loaded " + std::to_string(s.spells.size()) + " spells.";
        s.dirty = false;
    } else {
        s.status = "Couldn't open " + s.listPath;
    }
}

void SaveList(SpellWindowState& s) {
    if (dnd::saveSpellList(dnd::resolveAssetPath(s.listPath), s.spells)) {
        s.status = "Saved " + std::to_string(s.spells.size()) + " spells.";
        s.dirty = false;
        dnd::Config cfg;
        cfg.load(dnd::configPath());
        cfg.set("spell_list", s.listPath);
        cfg.save(dnd::configPath());
    } else {
        s.status = "Couldn't write " + s.listPath;
    }
}

void RenderListEditor(SpellWindowState& s) {
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 9);
    ImGui::InputText("##path", &s.listPath);
    ImGui::SameLine();
    if (ImGui::Button("Load")) LoadList(s);
    ImGui::SameLine();
    if (ImGui::Button(s.dirty ? "Save*" : "Save")) SaveList(s);
    ImGui::TextDisabled("Relative paths are inside assets/.");

    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 4);
    const bool submitted = ImGui::InputTextWithHint("##new", "New spell name", &s.newSpell,
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Add") || submitted) {
        if (dnd::addSpell(s.spells, s.newSpell)) {
            s.dirty = true;
            s.status.clear();
            s.newSpell.clear();
        } else if (!s.newSpell.empty()) {
            s.status = "\"" + s.newSpell + "\" is already in the list.";
        }
        ImGui::SetKeyboardFocusHere(-1);
    }

    if (!s.status.empty()) ImGui::TextDisabled("%s", s.status.c_str());

    ImGui::Text("Known spells (%zu)", s.spells.size());
    if (ImGui::BeginChild("spell_list", ImVec2(0, ImGui::GetFontSize() * 12),
                          ImGuiChildFlags_Borders)) {
        int toRemove = -1;
        for (int i = 0; i < static_cast<int>(s.spells.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::SmallButton("x")) toRemove = i;
            ImGui::SameLine();
            ImGui::TextUnformatted(s.spells[i].c_str());
            ImGui::PopID();
        }
        if (toRemove >= 0) {
            s.spells.erase(s.spells.begin() + toRemove);
            s.dirty = true;
        }
    }
    ImGui::EndChild();
}
} // namespace

void RenderSpellWindow(bool* open, dnd::Rng& rng) {
    static SpellWindowState s;
    if (!s.initialized) {
        s.initialized = true;
        dnd::Config cfg;
        cfg.load(dnd::configPath());
        s.listPath = cfg.get("spell_list", "data/list.txt");
        LoadList(s);
    }

    if (!ImGui::Begin("Spell Randomizer", open)) {
        ImGui::End();
        return;
    }

    if (ImGui::CollapsingHeader("Spell list", ImGuiTreeNodeFlags_DefaultOpen)) RenderListEditor(s);
    if (ImGui::CollapsingHeader("Import from 5etools")) RenderFiveToolsImport(s);

    ImGui::SeparatorText("Prepare spells");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::InputInt("Spells to prepare", &s.preparedCount);
    s.preparedCount = std::max(0, s.preparedCount);

    ImGui::BeginDisabled(s.spells.empty());
    if (ImGui::Button("Randomize", ImVec2(-FLT_MIN, 0)))
        s.prepared = dnd::pickSpells(s.spells, s.preparedCount, rng);
    ImGui::EndDisabled();

    if (s.preparedCount > static_cast<int>(s.spells.size()))
        ImGui::TextDisabled("Only %zu spells known; all of them will be prepared.", s.spells.size());

    if (!s.prepared.empty()) {
        ImGui::Text("Prepared spells:");
        for (std::size_t i = 0; i < s.prepared.size(); ++i)
            ImGui::Text("%2zu. %s", i + 1, s.prepared[i].c_str());
        if (ImGui::SmallButton("Copy to clipboard")) {
            std::string text;
            for (const auto& spell : s.prepared) text += spell + "\n";
            ImGui::SetClipboardText(text.c_str());
        }
    }

    ImGui::End();
}

} // namespace MyApp
