#include "core/config.h"
#include "ui/fivetools_store.h"
#include "ui/tools.h"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

namespace MyApp {

void FiveToolsStore::load() {
    attempted = true;
    ++generation;
    data = dnd::loadFiveToolsData(dnd::resolveAssetPath(dataDir));
    status = "Loaded " + std::to_string(data.spells.size()) + " spells, " +
             std::to_string(hasItems() ? data.items->items.size() : 0) + " items" +
             (hasLoot() ? ", loot tables." : ", no loot tables.");

    dnd::Config cfg;
    cfg.load(dnd::configPath());
    cfg.set("fivetools_data_dir", dataDir);
    cfg.save(dnd::configPath());
}

FiveToolsStore& fiveTools() {
    static FiveToolsStore store = [] {
        FiveToolsStore s;
        dnd::Config cfg;
        cfg.load(dnd::configPath());
        s.dataDir = cfg.get("fivetools_data_dir", "5etools/data");
        return s;
    }();
    return store;
}

void RenderFiveToolsWindow(bool* open, dnd::Rng&) {
    FiveToolsStore& store = fiveTools();

    if (!ImGui::Begin("5etools Data", open)) {
        ImGui::End();
        return;
    }

    ImGui::TextWrapped("The loot generator and spell import use data from 5etools. The data is not "
                       "bundled with the app: run scripts/fetch_5etools.sh, or point this at the "
                       "\"data\" folder of a local 5etools copy.");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 5);
    ImGui::InputText("##dir", &store.dataDir);
    ImGui::SameLine();
    if (ImGui::Button(store.attempted ? "Reload" : "Load")) store.load();
    ImGui::TextDisabled("Relative paths are inside assets/ (default: 5etools/data).");

    if (store.attempted) {
        ImGui::Separator();
        ImGui::TextUnformatted(store.status.c_str());
        auto statusLine = [](const char* label, bool ok) {
            ImGui::TextColored(ok ? ImVec4(0.4f, 0.8f, 0.4f, 1.0f) : ImVec4(0.9f, 0.5f, 0.4f, 1.0f),
                               "%s %s", ok ? "[ok]" : "[--]", label);
        };
        statusLine("loot.json", store.hasLoot());
        statusLine("items.json", store.hasItems());
        statusLine("spells", store.hasSpells());
        if (!store.data.warnings.empty() && ImGui::TreeNode("Warnings")) {
            for (const auto& w : store.data.warnings) ImGui::BulletText("%s", w.c_str());
            ImGui::TreePop();
        }
    }

    ImGui::End();
}

} // namespace MyApp
