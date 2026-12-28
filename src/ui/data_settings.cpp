// 5etools data store and its section on the Settings page.

#include "core/config.h"
#include "core/log.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/fivetools_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <thread>
#include <tuple>

namespace MyApp {

std::string DownloadedDataDir() {
    return (std::filesystem::u8path(dnd::userConfigDir()) / "5etools" / "data").u8string();
}

bool HasDownloadedData() {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::u8path(DownloadedDataDir()) / "manifest.json", ec);
}

std::string FiveToolsStore::path() const {
    if (automatic()) return HasDownloadedData() ? DownloadedDataDir() : dnd::resolveAssetPath("5etools/data");
    return dnd::resolveAssetPath(dataDir);
}

void FiveToolsStore::load(bool announceResult) {
    attempted = true;
    announce = announce || announceResult;
    if (job) { // a load is running with the old folder / homebrew: load again when it finishes
        reloadAfter = true;
        return;
    }
    ApplyHomebrewSources();
    auto running = std::make_shared<Job>();
    job = running;
    status = "Loading...";
    std::thread([running, dir = path(), brew = EnabledHomebrewTexts()] {
        running->data = dnd::loadFiveToolsData(dir, brew, [&running](int percent, const char* step) {
            running->percent = percent;
            const std::lock_guard<std::mutex> lock(running->mutex);
            running->step = step;
        });
        running->data.counts = dnd::countFiveToolsData(dir);
        running->done = true;
    }).detach();
    // Screenshots render too fast for a background load: wait for it.
    if (IsScreenshotMode()) ensureReady();
}

void FiveToolsStore::ensureReady() {
    ensureLoaded();
    while (job) {
        while (!job->done) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        tick(); // may start the queued reload
    }
}

int FiveToolsStore::progress() const { return job ? job->percent.load() : 100; }

std::string FiveToolsStore::step() const {
    if (!job) return "";
    const std::lock_guard<std::mutex> lock(job->mutex);
    return job->step;
}

void FiveToolsStore::tick() {
    if (job && job->done) apply();
}

void FiveToolsStore::apply() {
    if (reloadAfter) { // stale (old folder / homebrew): drop it and load again
        job.reset();
        reloadAfter = false;
        load();
        return;
    }
    data = std::move(job->data);
    job.reset();
    ++generation;
    AppendVaultMonsters(data.monsters);
    ReloadReference();
    status = "Loaded " + std::to_string(data.spells.size()) + " spells, " +
             std::to_string(hasItems() ? data.items->items.size() : 0) + " items, " +
             std::to_string(data.monsters.size()) + " monsters" +
             (hasLoot() ? " and the loot tables." : ", no loot tables.");

    dnd::log::info("5etools data from " + path() + ": " + status);
    for (const auto& w : data.warnings) dnd::log::warning("5etools: " + w);
    settings().fivetoolsDir = dataDir;
    saveSettings();
    if (announce) Toast(status, hasSpells() || hasLoot() ? ToastKind::Success : ToastKind::Warning);
    announce = false;
}

FiveToolsStore& fiveTools() {
    static FiveToolsStore store = [] {
        FiveToolsStore s;
        s.dataDir = settings().fivetoolsDir;
        return s;
    }();
    return store;
}

dnd::DataUpdater& dataUpdater() {
    static dnd::DataUpdater updater;
    return updater;
}

namespace {
bool& manualUpdate() {
    static bool manual = false;
    return manual;
}

std::string& lastProblem() { // why the last download stopped, until the next one
    static std::string why;
    return why;
}

bool& firstDownload() {
    static bool first = false;
    return first;
}

long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

dnd::DataManifest downloadedManifest() {
    return dnd::parseDataManifest(
        dnd::readFile((std::filesystem::u8path(DownloadedDataDir()) / "manifest.json").u8string()).value_or(""));
}

std::string ago(long long seconds) {
    const long long minutes = seconds / 60, hours = minutes / 60, days = hours / 24;
    if (days > 0) return std::to_string(days) + (days == 1 ? " day ago" : " days ago");
    if (hours > 0) return std::to_string(hours) + (hours == 1 ? " hour ago" : " hours ago");
    if (minutes > 0) return std::to_string(minutes) + (minutes == 1 ? " minute ago" : " minutes ago");
    return "just now";
}
} // namespace

void StartDataUpdate(bool manual) {
    if (dataUpdater().running()) return;
    manualUpdate() = manual;
    lastProblem().clear();
    firstDownload() = !HasDownloadedData();
    dataUpdater().start(DownloadedDataDir());
}

void DataUpdateTick() {
    static int frames = 0;
    // Load the 5etools data in the background shortly after start, so tools have it when opened.
    FiveToolsStore& five = fiveTools();
    if (frames == 20 && !five.attempted && !IsScreenshotMode()) five.ensureLoaded();
    five.tick();
    // Weekly check, a few seconds after start so the first frames stay smooth.
    if (++frames == 180 && !IsScreenshotMode() && fiveTools().automatic() && HasDownloadedData() &&
        dnd::dataUpdateDue(downloadedManifest(), nowSeconds()))
        StartDataUpdate(false);

    const auto result = dataUpdater().takeResult();
    using State = dnd::DataUpdater::State;
    if (result.state == State::Done) {
        if (fiveTools().automatic()) fiveTools().load();
        Toast(firstDownload() ? "5etools data downloaded" : "5etools data updated: " + result.message,
              ToastKind::Success);
    } else if (result.state == State::UpToDate && manualUpdate()) {
        Toast(result.message, ToastKind::Info);
    } else if (result.state == State::Failed && manualUpdate() && result.message != "cancelled") {
        lastProblem() = result.message;
        Toast("5etools download failed: " + result.message, ToastKind::Error);
    }
}

namespace {
// Native folder dialogs run asynchronously so the UI keeps drawing while they are open.
FilePicker& folderDialog() {
    static FilePicker dialog;
    return dialog;
}

bool dialogsAvailable() {
    static const bool available = FilePicker::available();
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
    ui::FitTextColored(p.textMuted, detail); // ends in "..." when the card is narrow
}
} // namespace

void DrawDataDownload() {
    const Palette& p = palette();
    const ImGuiStyle& style = ImGui::GetStyle();
    dnd::DataUpdater& updater = dataUpdater();
    const auto st = updater.status();
    using State = dnd::DataUpdater::State;
    if (updater.running()) {
        const float fraction = st.total > 0 ? static_cast<float>(st.done) / static_cast<float>(st.total) : 0.0f;
        const std::string label = st.state == State::Checking
                                      ? std::string("Checking for changes...")
                                      : "Downloading " + std::to_string(st.done) + " / " + std::to_string(st.total);
        const float cancelWidth = ImGui::CalcTextSize(ICON_FA_XMARK "  Cancel").x + style.FramePadding.x * 2;
        ImGui::ProgressBar(st.state == State::Checking ? -1.0f * static_cast<float>(ImGui::GetTime()) : fraction,
                           ImVec2(-cancelWidth - style.ItemSpacing.x, 0), label.c_str());
        ImGui::SameLine();
        if (ui::Button(ICON_FA_XMARK "  Cancel")) updater.cancel();
    } else {
        const bool have = HasDownloadedData();
        if (ui::PrimaryButton(have ? ICON_FA_ROTATE "  Check for updates" : ICON_FA_DOWNLOAD "  Download 5etools data"))
            StartDataUpdate(true);
        ImGui::SameLine();
        if (have) {
            const auto manifest = downloadedManifest();
            ImGui::TextColored(p.textMuted, "%zu files downloaded, last checked %s", manifest.files.size(),
                               ago(nowSeconds() - manifest.checked).c_str());
        } else {
            ImGui::TextColored(p.textMuted, "Not downloaded yet");
        }
        if (!lastProblem().empty())
            ui::WrapText(p.danger,
                         "The download stopped: " + lastProblem() + ". Check the internet connection and try again.");
    }
}

void DrawDataSettings(ToolContext&) {
    FiveToolsStore& store = fiveTools();
    const Palette& p = palette();
    const ImGuiStyle& style = ImGui::GetStyle();

    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("Monsters, spells, items, character options (classes, species, backgrounds, feats), "
                       "conditions and rules, loot and random tables, and the books and adventures in the Reference "
                       "use data from 5etools. "
                       "It isn't bundled with the app: download it here (about 26 MB from the 5etools mirror on "
                       "GitHub; checked for updates once a week), or choose the \"data\" folder of a 5etools copy.");
    ImGui::PopStyleColor();
    ImGui::Spacing();

    DrawDataDownload();
    if (HasDownloadedData() && !store.automatic()) {
        ui::WrapText(p.warning, ICON_FA_CIRCLE_INFO "  The folder below is used instead of the download.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Use the download")) {
            store.dataDir.clear();
            store.load();
        }
    }
    ImGui::Spacing();

    const float buttons = ImGui::CalcTextSize(ICON_FA_FOLDER_OPEN "  Browse").x +
                          ImGui::CalcTextSize(ICON_FA_ROTATE "  Reload").x + style.FramePadding.x * 4 +
                          style.ItemSpacing.x * 2;
    ImGui::SetNextItemWidth(-buttons);
    ImGui::InputTextWithHint("##dir", "Automatic (the download, else assets/5etools/data)", &store.dataDir);
    ui::Tooltip(("Reading from " + store.path() + "\nRelative paths are inside the app's assets/ folder").c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(!dialogsAvailable() || folderDialog().busy());
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Browse")) folderDialog().selectFolder("Choose the 5etools data folder");
    ImGui::EndDisabled();
    if (!dialogsAvailable()) ui::Tooltip("No native dialog tool found (install zenity or kdialog on Linux)");
    ImGui::SameLine();
    if (ui::PrimaryButton(store.attempted ? ICON_FA_ROTATE "  Reload" : ICON_FA_DOWNLOAD "  Load")) {
        store.load(true);
    }

    if (std::string chosen; folderDialog().done(chosen)) {
        if (!chosen.empty()) {
            store.dataDir = chosen;
            store.load(true);
        }
    }

    if (!store.attempted) return;
    ImGui::Spacing();
    if (ImGui::BeginTable("##data_status", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("kind", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("detail", ImGuiTableColumnFlags_WidthStretch);
        // A count for each kind (#432); "not found" when its file is missing.
        const auto n = [](std::size_t count, const char* one, const char* many) {
            return std::to_string(count) + " " + (count == 1 ? one : many);
        };
        const auto& c = store.data.counts;
        const auto row = [&n](const char* label,
                              std::initializer_list<std::tuple<std::optional<int>, const char*, const char*>> parts) {
            std::string text;
            bool all = true;
            for (const auto& [count, one, many] : parts) {
                all = all && count.has_value();
                if (count) text += (text.empty() ? "" : ", ") + n(static_cast<std::size_t>(*count), one, many);
            }
            if (!all) text += text.empty() ? "not found" : ", the rest not found";
            statusRow(label, all, text);
        };
        const dnd::LootData* loot = store.hasLoot() ? &*store.data.loot : nullptr;
        statusRow("Loot tables", loot != nullptr,
                  loot ? n(loot->individual.size() + loot->hoard.size() + loot->gems.size() + loot->artObjects.size() +
                               loot->magicItems.size(),
                           "table", "tables")
                       : "not found");
        statusRow("Items", store.hasItems(),
                  store.hasItems() ? n(store.data.items->items.size(), "item", "items") : "not found");
        statusRow("Spells", store.hasSpells(),
                  store.hasSpells() ? n(store.data.spells.size(), "spell", "spells") : "not found");
        statusRow("Monsters", !store.data.monsters.empty(),
                  store.data.monsters.empty() ? "not found" : n(store.data.monsters.size(), "monster", "monsters"));
        row("Classes and species", {{c.classes, "class", "classes"}, {c.species, "species", "species"}});
        row("Backgrounds and feats", {{c.backgrounds, "background", "backgrounds"}, {c.feats, "feat", "feats"}});
        row("Conditions and rules", {{c.conditions, "condition", "conditions"}, {c.rules, "rule", "rules"}});
        row("Random tables", {{c.randomTables, "table", "tables"}});
        row("Books and adventures", {{c.books, "book", "books"}, {c.adventures, "adventure", "adventures"}});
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
