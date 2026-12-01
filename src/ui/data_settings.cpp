// 5etools data store and its section on the Settings page.

#include "core/config.h"
#include "core/log.h"
#include "ui/app_state.h"
#include "ui/fivetools_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <portable-file-dialogs.h>

#include <memory>

namespace MyApp {

void FiveToolsStore::load() {
    attempted = true;
    ++generation;
    data = dnd::loadFiveToolsData(dnd::resolveAssetPath(dataDir));
    ReloadReference();
    status = "Loaded " + std::to_string(data.spells.size()) + " spells, " +
             std::to_string(hasItems() ? data.items->items.size() : 0) + " items" +
             (hasLoot() ? " and the loot tables." : ", no loot tables.");

    dnd::log::info("5etools data from " + dnd::resolveAssetPath(dataDir) + ": " + status);
    for (const auto& w : data.warnings) dnd::log::warning("5etools: " + w);
    settings().fivetoolsDir = dataDir;
    saveSettings();
}

FiveToolsStore& fiveTools() {
    static FiveToolsStore store = [] {
        FiveToolsStore s;
        s.dataDir = settings().fivetoolsDir;
        return s;
    }();
    return store;
}

namespace {
// Native folder dialogs run asynchronously so the UI keeps drawing while they are open.
std::unique_ptr<pfd::select_folder>& folderDialog() {
    static std::unique_ptr<pfd::select_folder> dialog;
    return dialog;
}

bool dialogsAvailable() {
    static const bool available = pfd::settings::available();
    return available;
}

void statusRow(const char* label, bool ok, const std::string& detail) {
    const Palette& p = palette();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored(ok ? p.success : p.textMuted, "%s", ok ? ICON_FA_CIRCLE_CHECK : ICON_FA_CIRCLE_XMARK);
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::TextColored(p.textMuted, "%s", detail.c_str());
}
} // namespace

void DrawDataSettings(ToolContext&) {
    FiveToolsStore& store = fiveTools();
    const Palette& p = palette();

    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("The loot generator, spell import and the encounter tracker's monsters use data from 5etools. "
                       "It isn't bundled with the app: "
                       "run scripts/fetch_5etools.sh, or choose the \"data\" folder of a 5etools copy.");
    ImGui::PopStyleColor();
    ImGui::Spacing();

    const ImGuiStyle& style = ImGui::GetStyle();
    const float buttons = ImGui::CalcTextSize(ICON_FA_FOLDER_OPEN "  Browse").x +
                          ImGui::CalcTextSize(ICON_FA_ROTATE "  Reload").x + style.FramePadding.x * 4 +
                          style.ItemSpacing.x * 2;
    ImGui::SetNextItemWidth(-buttons);
    ImGui::InputTextWithHint("##dir", "5etools/data", &store.dataDir);
    ui::Tooltip("Relative paths are inside the app's assets/ folder");
    ImGui::SameLine();
    ImGui::BeginDisabled(!dialogsAvailable() || folderDialog() != nullptr);
    if (ImGui::Button(ICON_FA_FOLDER_OPEN "  Browse"))
        folderDialog() = std::make_unique<pfd::select_folder>("Choose the 5etools data folder");
    ImGui::EndDisabled();
    if (!dialogsAvailable()) ui::Tooltip("No native dialog tool found (install zenity or kdialog on Linux)");
    ImGui::SameLine();
    if (ui::PrimaryButton(store.attempted ? ICON_FA_ROTATE "  Reload" : ICON_FA_DOWNLOAD "  Load")) {
        store.load();
        Toast(store.status, store.hasSpells() || store.hasLoot() ? ToastKind::Success : ToastKind::Warning);
    }

    if (auto& dialog = folderDialog(); dialog && dialog->ready(0)) {
        const std::string chosen = dialog->result();
        dialog.reset();
        if (!chosen.empty()) {
            store.dataDir = chosen;
            store.load();
            Toast(store.status, store.hasSpells() || store.hasLoot() ? ToastKind::Success : ToastKind::Warning);
        }
    }

    if (!store.attempted) return;
    ImGui::Spacing();
    if (ImGui::BeginTable("##data_status", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
        statusRow("Loot tables", store.hasLoot(), store.hasLoot() ? "loot.json" : "loot.json missing");
        statusRow("Items", store.hasItems(),
                  store.hasItems() ? std::to_string(store.data.items->items.size()) + " items" : "items.json missing");
        statusRow("Spells", store.hasSpells(),
                  store.hasSpells() ? std::to_string(store.data.spells.size()) + " spells" : "spells/ missing");
        ImGui::EndTable();
    }
    if (!store.data.warnings.empty() &&
        ImGui::TreeNode((std::string(ICON_FA_TRIANGLE_EXCLAMATION "  ") + std::to_string(store.data.warnings.size()) +
                         " warnings###warnings")
                            .c_str())) {
        for (const auto& w : store.data.warnings) ImGui::BulletText("%s", w.c_str());
        ImGui::TreePop();
    }
}

} // namespace MyApp
