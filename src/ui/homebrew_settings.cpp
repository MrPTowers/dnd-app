// Homebrew: the installed list and the browser on the Settings page, loading enabled homebrew
// into the 5etools data, vault statblocks as monsters, and the weekly update.

#include "core/data_update.h"
#include "core/homebrew.h"
#include "core/log.h"
#include "core/process.h"
#include "core/statblock.h"
#include "core/storage.h"
#include "core/user_paths.h"
#include "ui/application.h"
#include "ui/fivetools_store.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <thread>

namespace MyApp {

namespace fs = std::filesystem;

namespace {

fs::path homebrewDir() { return fs::u8path(dnd::userConfigDir()) / "homebrew"; }
fs::path fileFor(const std::string& repoPath) { return homebrewDir() / "files" / fs::u8path(repoPath); }

long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string dateText(long long seconds) {
    if (seconds <= 0) return "";
    const std::time_t t = static_cast<std::time_t>(seconds);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buffer[16];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &tm);
    return buffer;
}

struct HomebrewState {
    dnd::HomebrewManifest manifest;

    std::vector<dnd::HomebrewListing> catalog;
    long long catalogFetched = 0;
    dnd::BackgroundJob catalogJob;
    bool catalogForUpdate = false; // the fetch was the update check
    bool manualCheck = false;

    dnd::BackgroundJob downloadJob;
    std::vector<dnd::HomebrewListing> downloading;
    std::atomic<int> downloadDone{0};

    std::mutex mutex; // results handed over by the jobs
    std::vector<dnd::HomebrewListing> fetchedCatalog;
    std::vector<dnd::InstalledHomebrew> downloaded;

    int vaultGeneration = -1;
    std::size_t vaultMonsters = 0;
};

HomebrewState& state() {
    static HomebrewState* s = [] {
        auto* st = new HomebrewState; // lives for the whole run (jobs may still be finishing at exit)
        st->manifest =
            dnd::parseHomebrewManifest(dnd::readFile((homebrewDir() / "homebrew.json").u8string()).value_or(""));
        return st;
    }();
    return *s;
}

void saveManifest() {
    std::error_code ec;
    fs::create_directories(homebrewDir(), ec);
    dnd::writeFileAtomic((homebrewDir() / "homebrew.json").u8string(), dnd::homebrewManifestJson(state().manifest));
}

// Reloads the 5etools data (and with it the Reference) with the current homebrew.
void homebrewChanged() {
    saveManifest();
    fiveTools().load();
}

void startCatalogFetch(bool forUpdate, bool manual) {
    HomebrewState& s = state();
    s.catalogForUpdate = forUpdate;
    s.manualCheck = manual;
    s.catalogJob.start([&s] {
        const fs::path dir = homebrewDir() / "index";
        const std::string base = std::string("https://raw.githubusercontent.com/") + dnd::kHomebrewRepo + "/" +
                                 dnd::kHomebrewBranch + "/_generated/";
        std::string texts[3];
        const char* names[] = {"index-meta.json", "index-props.json", "index-timestamps.json"};
        for (int i = 0; i < 3; ++i) {
            const std::string path = (dir / names[i]).u8string();
            if (std::string error = dnd::downloadFile(base + names[i], path); !error.empty()) return error;
            texts[i] = dnd::readFile(path).value_or("");
        }
        auto catalog = dnd::parseHomebrewCatalog(texts[0], texts[1], texts[2]);
        if (catalog.empty()) return std::string("the homebrew index couldn't be read");
        const std::lock_guard<std::mutex> lock(s.mutex);
        s.fetchedCatalog = std::move(catalog);
        return std::string();
    });
}

void startDownload(std::vector<dnd::HomebrewListing> listings) {
    HomebrewState& s = state();
    if (listings.empty() || s.downloadJob.running()) return;
    s.downloading = std::move(listings);
    s.downloadDone = 0;
    s.downloadJob.start([&s, todo = s.downloading] {
        std::vector<dnd::InstalledHomebrew> done;
        std::string firstError;
        for (const auto& l : todo) {
            const fs::path target = fileFor(l.path);
            const fs::path temp = target.u8string() + ".download";
            if (std::string error = dnd::downloadFile(dnd::homebrewUrl(l.path), temp.u8string()); !error.empty()) {
                if (firstError.empty()) firstError = error;
                ++s.downloadDone;
                continue;
            }
            dnd::InstalledHomebrew h;
            h.path = l.path;
            h.title = l.title;
            h.author = l.author;
            h.kinds = l.kinds;
            h.modified = l.modified;
            h.sources = dnd::homebrewSources(dnd::readFile(temp.u8string()).value_or(""));
            std::error_code ec;
            fs::remove(target, ec);
            fs::rename(temp, target, ec);
            if (ec) {
                if (firstError.empty()) firstError = "couldn't save " + l.title + ": " + ec.message();
            } else {
                done.push_back(std::move(h));
            }
            ++s.downloadDone;
        }
        const std::lock_guard<std::mutex> lock(s.mutex);
        s.downloaded = std::move(done);
        return firstError;
    });
}

void removeHomebrew(const std::string& path) {
    auto& files = state().manifest.files;
    std::error_code ec;
    fs::remove(fileFor(path), ec);
    files.erase(
        std::remove_if(files.begin(), files.end(), [&path](const dnd::InstalledHomebrew& f) { return f.path == path; }),
        files.end());
    homebrewChanged();
}

// ---- Browser -------------------------------------------------------------------------------

bool& browserOpen() {
    static bool open = false;
    return open;
}

std::string& browserQuery() {
    static std::string query;
    return query;
}

void DrawBrowser(ToolContext& ctx) {
    HomebrewState& s = state();
    const Palette& p = palette();
    if (browserOpen()) {
        ImGui::OpenPopup("Browse homebrew");
        browserOpen() = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x * 0.75f, vp->Size.y * 0.8f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Browse homebrew", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;

    std::string& query = browserQuery();
    static int kind = 0;
    std::vector<const char*> kinds = {"Anything"};
    for (const auto& k : dnd::homebrewKinds()) kinds.push_back(k.label);
    ImGui::TextColored(p.textMuted,
                       "From the 5etools homebrew repository on GitHub (%zu files with content the app "
                       "uses). Downloads go to your settings folder.",
                       s.catalog.size());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    ImGui::Combo("##kind", &kind, kinds.data(), static_cast<int>(kinds.size()));
    ImGui::SameLine();
    const float closeWidth = ImGui::CalcTextSize("Close").x + ImGui::GetStyle().FramePadding.x * 2;
    ui::SearchBox("##brew_search", query, "Search by title, author or source",
                  -closeWidth - ImGui::GetStyle().ItemSpacing.x);
    ImGui::SameLine();
    if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();

    if (s.downloadJob.running())
        ImGui::ProgressBar(static_cast<float>(s.downloadDone) /
                               static_cast<float>(std::max<std::size_t>(1, s.downloading.size())),
                           ImVec2(-FLT_MIN, 0), ("Downloading " + s.downloading.front().title).c_str());

    if (s.catalog.empty()) {
        if (s.catalogJob.running())
            ImGui::TextColored(p.textMuted, ICON_FA_SPINNER "  Loading the homebrew index...");
        else
            ImGui::TextColored(p.warning, "The homebrew index couldn't be loaded. Check the connection and try again.");
        ImGui::EndPopup();
        return;
    }

    const auto results = dnd::searchHomebrew(s.catalog, query, kind == 0 ? "" : kinds[static_cast<std::size_t>(kind)]);
    ImGui::TextColored(p.textMuted, "%zu results", results.size());
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp |
                                  ImGuiTableFlags_BordersInnerH;
    if (ImGui::BeginTable("##brew", 5, flags, ImVec2(0, -FLT_MIN))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Author", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("Contents", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("Updated", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.5f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7.5f);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(results.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const dnd::HomebrewListing& l = *results[static_cast<std::size_t>(row)];
                ImGui::PushID(l.path.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(l.title.c_str());
                if (l.edition2024) {
                    ImGui::SameLine();
                    ImGui::TextColored(p.info, "2024");
                }
                ui::Tooltip(l.path.c_str());
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s", l.author.c_str());
                ImGui::TableNextColumn();
                std::string contents;
                for (const auto& k : l.kinds) contents += (contents.empty() ? "" : ", ") + k;
                ImGui::TextColored(p.textMuted, "%s", contents.c_str());
                ImGui::TableNextColumn();
                ImGui::TextColored(p.textMuted, "%s", dateText(l.modified).c_str());
                ImGui::TableNextColumn();
                const dnd::InstalledHomebrew* have = s.manifest.find(l.path);
                const bool busy = s.downloadJob.running();
                if (have != nullptr && have->modified >= l.modified) {
                    ImGui::TextColored(p.success, ICON_FA_CHECK "  Installed");
                } else {
                    ImGui::BeginDisabled(busy);
                    if (ImGui::SmallButton(have != nullptr ? ICON_FA_ROTATE "  Update" : ICON_FA_DOWNLOAD "  Download"))
                        startDownload({l});
                    ImGui::EndDisabled();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    (void)ctx;
    ImGui::EndPopup();
}

} // namespace

// ---- Data store hooks ----------------------------------------------------------------------

std::vector<std::string> EnabledHomebrewTexts() {
    std::vector<std::string> out;
    for (const auto& f : state().manifest.files) {
        if (!f.enabled) continue;
        if (auto text = dnd::readFile(fileFor(f.path).u8string()))
            out.push_back(std::move(*text));
        else
            dnd::log::warning("Homebrew file missing: " + f.path);
    }
    if (std::string world = WorldHomebrewText(); !world.empty()) out.push_back(std::move(world));
    return out;
}

void AppendVaultMonsters(std::vector<dnd::Monster>& monsters) {
    HomebrewState& s = state();
    monsters.erase(std::remove_if(monsters.begin(), monsters.end(),
                                  [](const dnd::Monster& m) { return m.source == dnd::kVaultSource; }),
                   monsters.end());
    s.vaultMonsters = 0;
    VaultStore& vault = vaultStore();
    if (!vault.ready()) return;
    s.vaultGeneration = vault.index().generation();
    if (!s.manifest.vaultStatblocks) return;
    for (const auto& b : dnd::findStatblocks(vault.index())) {
        if (WorldHomebrewHas("monster", b.statblock.name)) continue; // the workshop's note: the JSON has it
        monsters.push_back(dnd::monsterFromStatblock(b.statblock));
        ++s.vaultMonsters;
    }
}

void ApplyHomebrewSources() {
    std::map<std::string, std::string> sources;
    for (const auto& f : state().manifest.files) {
        if (!f.enabled) continue;
        for (const auto& src : f.sources) {
            const std::string title = src.full.empty() ? f.title : src.full;
            sources[src.id] = title;
            if (!src.abbreviation.empty()) sources[src.abbreviation] = title;
        }
    }
    if (state().manifest.vaultStatblocks) sources[dnd::kVaultSource] = "your vault's statblocks";
    AddWorldHomebrewSource(sources);
    dnd::setHomebrewSources(std::move(sources));
}

void ShowHomebrewBrowser(const std::string& query) {
    browserOpen() = true;
    browserQuery() = query;
    if (!state().catalogJob.running()) startCatalogFetch(false, true);
}

void HomebrewTick() {
    WorldHomebrewTick();
    HomebrewState& s = state();
    // Screenshots render too fast for downloads: wait for them.
    if (IsScreenshotMode())
        while (s.catalogJob.running() || s.downloadJob.running())
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    static int frames = 0;
    // Weekly update check, after the 5etools one.
    if (++frames == 240 && !IsScreenshotMode() && !s.manifest.files.empty() &&
        dnd::dataUpdateDue({s.manifest.checked, {}}, nowSeconds()))
        startCatalogFetch(true, false);

    std::string error;
    if (s.catalogJob.finished(error)) {
        if (error.empty()) {
            const std::lock_guard<std::mutex> lock(s.mutex);
            s.catalog = std::move(s.fetchedCatalog);
            s.catalogFetched = nowSeconds();
        } else if (s.manualCheck || !s.catalogForUpdate) {
            Toast("Couldn't load the homebrew index: " + error, ToastKind::Error);
        }
        if (error.empty() && s.catalogForUpdate) {
            s.manifest.checked = nowSeconds();
            saveManifest();
            std::vector<dnd::HomebrewListing> updates;
            for (const auto& path : dnd::homebrewUpdates(s.manifest, s.catalog))
                for (const auto& l : s.catalog)
                    if (l.path == path) updates.push_back(l);
            if (!updates.empty())
                startDownload(std::move(updates));
            else if (s.manualCheck)
                Toast("Your homebrew is up to date", ToastKind::Info);
        }
    }
    if (s.downloadJob.finished(error)) {
        std::vector<dnd::InstalledHomebrew> done;
        {
            const std::lock_guard<std::mutex> lock(s.mutex);
            done = std::move(s.downloaded);
        }
        std::string names;
        for (auto& h : done) {
            names += (names.empty() ? "" : ", ") + h.title;
            if (auto* existing = s.manifest.find(h.path)) {
                h.enabled = existing->enabled;
                *existing = std::move(h);
            } else {
                s.manifest.files.push_back(std::move(h));
            }
        }
        if (!done.empty()) {
            homebrewChanged();
            Toast("Homebrew ready: " + names, ToastKind::Success);
        }
        if (!error.empty()) Toast("Homebrew download failed: " + error, ToastKind::Error);
    }

    // Vault statblocks follow the vault.
    VaultStore& vault = vaultStore();
    if (s.manifest.vaultStatblocks && vault.ready() && vault.index().generation() != s.vaultGeneration &&
        fiveTools().attempted) {
        AppendVaultMonsters(fiveTools().data.monsters);
        ++fiveTools().generation;
        ApplyHomebrewSources();
    }
}

// ---- Settings card -------------------------------------------------------------------------

void DrawHomebrewSettings(ToolContext& ctx) {
    HomebrewState& s = state();
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
    ImGui::TextWrapped("Homebrew monsters, spells and items show up in the encounter tracker, the Reference, Loot, "
                       "Shops and Spells; races, classes, feats and backgrounds in the Reference. Everything from "
                       "homebrew is marked with " ICON_FA_FLASK ".");
    ImGui::PopStyleColor();
    ImGui::Spacing();

    if (ImGui::Checkbox("Monsters from your vault's statblocks (Fantasy Statblocks)", &s.manifest.vaultStatblocks)) {
        saveManifest();
        if (fiveTools().attempted) {
            AppendVaultMonsters(fiveTools().data.monsters);
            ++fiveTools().generation;
            ReloadReference();
        }
        ApplyHomebrewSources();
    }
    if (s.manifest.vaultStatblocks && vaultStore().ready()) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "(%zu)", s.vaultMonsters);
    }
    ImGui::Spacing();

    const bool busy = s.catalogJob.running() || s.downloadJob.running();
    if (ui::PrimaryButton(ICON_FA_MAGNIFYING_GLASS "  Browse homebrew")) {
        browserOpen() = true;
        if (!s.catalogJob.running() && (s.catalog.empty() || nowSeconds() - s.catalogFetched > 3600))
            startCatalogFetch(false, true);
    }
    if (!s.manifest.files.empty()) {
        ImGui::SameLine();
        ImGui::BeginDisabled(busy);
        if (ImGui::Button(ICON_FA_ROTATE "  Check for updates")) startCatalogFetch(true, true);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "checked weekly%s%s", s.manifest.checked > 0 ? ", last " : "",
                           s.manifest.checked > 0 ? dateText(s.manifest.checked).c_str() : "");
    }
    if (s.downloadJob.running() && !s.downloading.empty())
        ImGui::ProgressBar(
            static_cast<float>(s.downloadDone) / static_cast<float>(s.downloading.size()), ImVec2(-FLT_MIN, 0),
            ("Downloading " + std::to_string(s.downloadDone + 1) + " / " + std::to_string(s.downloading.size()))
                .c_str());
    else if (s.catalogJob.running())
        ImGui::TextColored(p.textMuted, ICON_FA_SPINNER "  Loading the homebrew index...");

    if (s.manifest.files.empty()) {
        ImGui::TextColored(p.textMuted, "No homebrew downloaded yet.");
    } else if (ImGui::BeginTable("##installed", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("On", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Contents", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
        std::string toRemove;
        for (auto& f : s.manifest.files) {
            ImGui::PushID(f.path.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Checkbox("##on", &f.enabled)) homebrewChanged();
            ui::Tooltip(f.enabled ? "Used by the tools (click to turn off)" : "Turned off");
            ImGui::TableNextColumn();
            ImGui::TextColored(f.enabled ? p.text : p.textMuted, ICON_FA_FLASK "  %s", f.title.c_str());
            ImGui::SameLine();
            std::string sources;
            for (const auto& src : f.sources) sources += (sources.empty() ? "" : ", ") + src.abbreviation;
            ImGui::TextColored(p.textMuted, "%s%s%s", f.author.c_str(), sources.empty() ? "" : " - ", sources.c_str());
            for (const auto& l : s.catalog)
                if (l.path == f.path && l.modified > f.modified) {
                    ImGui::SameLine();
                    ImGui::TextColored(p.info, "update available");
                }
            ImGui::TableNextColumn();
            std::string contents;
            for (const auto& k : f.kinds) contents += (contents.empty() ? "" : ", ") + k;
            ImGui::TextColored(p.textMuted, "%s", contents.c_str());
            ImGui::TableNextColumn();
            if (ui::IconButton(ICON_FA_TRASH, "Remove this homebrew")) toRemove = f.path;
            ImGui::PopID();
        }
        ImGui::EndTable();
        if (!toRemove.empty()) {
            const auto* f = s.manifest.find(toRemove);
            ui::RequestConfirm("Remove homebrew", "Remove \"" + (f ? f->title : toRemove) + "\"?", "Remove",
                               [toRemove] { removeHomebrew(toRemove); });
        }
    }
    DrawBrowser(ctx);
}

} // namespace MyApp
