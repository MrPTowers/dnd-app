#include "ui/world_view.h"

#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <imgui.h>

#include <tuple>

namespace MyApp {

namespace {
struct View {
    dnd::WorldScope scope;
    int generation = -2;
    std::tuple<int, std::string, std::string, std::vector<std::string>, bool> key;
};

const View& view() {
    static View v;
    static int count = 0;
    if (!vaultStore().ready()) {
        v = {};
        return v;
    }
    const CampaignStore& store = campaigns();
    auto key =
        std::make_tuple(vaultStore().index().generation(), vaultStore().root(),
                        store.active() ? store.campaign->folder() : std::string(), store.worlds, settings().allWorlds);
    if (v.generation < 0 || key != v.key) {
        v.key = std::move(key);
        v.scope = {CurrentWorldFolder(), store.worlds};
        v.generation = ++count;
    }
    return v;
}
} // namespace

const dnd::WorldScope& CurrentWorldScope() { return view().scope; }

int WorldViewGeneration() { return view().generation; }

bool InShownWorld(const std::string& path) { return settings().allWorlds || view().scope.has(path); }

void DrawAllWorldsSwitch(bool sameRow) {
    if (!view().scope.several()) return;
    if (sameRow) ui::FlowSameLine(ui::CheckboxWidth("All worlds"));
    if (ImGui::Checkbox("All worlds", &settings().allWorlds)) saveSettings();
    ui::Tooltip("Show the vault's other worlds too, not only the open campaign's");
}

} // namespace MyApp
