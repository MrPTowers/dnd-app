// Homebrew: the installed list and the browser on the Settings page, loading enabled homebrew
// into the 5etools data, vault statblocks as monsters, and the weekly update.

#include "core/bestiary.h"
#include "core/data_update.h"
#include "core/homebrew.h"
#include "core/log.h"
#include "core/process.h"
#include "core/reference.h"
#include "core/statblock.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/application.h"
#include "ui/fivetools_store.h"
#include "ui/fonts.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"
#include "ui/world_view.h"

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

// ---- Preview (#444): what a file holds, read like the Reference page, before downloading it ----

struct PreviewItem {
    std::string group; // "Monsters", "Spells", ...
    std::string name;
    int monster = -1; // index into monsters, else an entry
    int entry = -1;   // index into data.entries
};

struct HomebrewPreview {
    bool open = false;
    dnd::HomebrewListing listing;
    dnd::BackgroundJob job;
    std::mutex mutex;
    // Filled by the job, then moved to the fields below.
    std::string fetchedPath;
    dnd::ReferenceData fetchedData;
    std::vector<dnd::Monster> fetchedMonsters;
    std::string loadedPath; // the listing the shown contents belong to
    dnd::ReferenceData data;
    std::vector<dnd::Monster> monsters;
    std::vector<PreviewItem> items;
    std::string error;
    std::string query;
    int pick = -1;
};

HomebrewPreview& preview() {
    static HomebrewPreview p;
    return p;
}

void startFetch(const std::string& path) {
    HomebrewPreview& v = preview();
    v.job.start([&v, path] {
        const fs::path file = homebrewDir() / "preview.json";
        std::error_code ec;
        fs::create_directories(file.parent_path(), ec);
        std::string error = dnd::downloadFile(dnd::homebrewUrl(path), file.u8string());
        const auto text = error.empty() ? dnd::readFile(file.u8string()) : std::nullopt;
        fs::remove(file, ec);
        if (error.empty() && !text) error = "the file couldn't be read";
        dnd::ReferenceData data;
        std::vector<dnd::Monster> monsters;
        if (text) {
            dnd::addReferenceDocument(data, *text);
            monsters = dnd::parseBestiary({*text});
        }
        std::lock_guard<std::mutex> lock(v.mutex);
        v.fetchedPath = path;
        v.fetchedData = std::move(data);
        v.fetchedMonsters = std::move(monsters);
        return error;
    });
}

void startPreview(const dnd::HomebrewListing& l) {
    HomebrewPreview& v = preview();
    v.open = true;
    v.query.clear();
    if (v.loadedPath == l.path && v.listing.path == l.path) return; // already loaded
    v.listing = l;
    v.pick = -1;
    v.items.clear();
    v.error.clear();
    v.loadedPath.clear();
    if (!v.job.running()) startFetch(l.path); // else takePreview fetches it when the running one ends
}

// Takes the fetched file once the job is done, and lists it by kind.
void takePreview() {
    HomebrewPreview& v = preview();
    std::string error;
    if (!v.job.finished(error)) return;
    std::lock_guard<std::mutex> lock(v.mutex);
    if (v.fetchedPath != v.listing.path) { // the file of an earlier click: fetch the one wanted now
        if (!v.listing.path.empty()) startFetch(v.listing.path);
        return;
    }
    if (!error.empty()) {
        v.error = error;
        return;
    }
    v.data = std::move(v.fetchedData);
    v.monsters = std::move(v.fetchedMonsters);
    v.loadedPath = v.fetchedPath;
    v.items.clear();
    for (std::size_t i = 0; i < v.monsters.size(); ++i)
        v.items.push_back({"Monsters", v.monsters[i].name, static_cast<int>(i), -1});
    for (std::size_t i = 0; i < v.data.entries.size(); ++i) {
        const dnd::RefEntry& e = v.data.entries[i];
        if (e.kind == dnd::RefKind::Monster) continue;
        v.items.push_back({dnd::refKindName(e.kind), e.name, -1, static_cast<int>(i)});
    }
    std::stable_sort(v.items.begin(), v.items.end(), [](const PreviewItem& a, const PreviewItem& b) {
        return a.group != b.group ? a.group < b.group : dnd::toLower(a.name) < dnd::toLower(b.name);
    });
    if (!v.items.empty()) v.pick = 0;
}

void DrawPreview(ToolContext& ctx) {
    HomebrewState& s = state();
    HomebrewPreview& v = preview();
    const Palette& p = palette();
    takePreview();
    const dnd::HomebrewListing& l = v.listing;
    if (ui::Button(ICON_FA_ARROW_LEFT "  Back")) v.open = false;
    ImGui::SameLine();
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::AlignTextToFramePadding();
        ui::FitText(l.title, ImGui::GetContentRegionAvail().x * 0.5f);
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ui::FitTextColored(p.textMuted, l.author,
                       std::max(0.0f, ImGui::GetContentRegionAvail().x - ui::RightAlignedWidth("##preview_actions") -
                                          ImGui::GetStyle().ItemSpacing.x * 2));
    ImGui::SameLine();
    ui::BeginRightAligned("##preview_actions", ImGui::GetCursorPosX());
    if (ui::Button(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  GitHub")) OpenExternal(dnd::homebrewPageUrl(l.path));
    ui::Tooltip("Open the file on GitHub in your web browser");
    ImGui::SameLine();
    const dnd::InstalledHomebrew* have = s.manifest.find(l.path);
    if (have != nullptr && have->modified >= l.modified) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.success, ICON_FA_CHECK "  Installed");
    } else {
        ImGui::BeginDisabled(s.downloadJob.running());
        if (ui::PrimaryButton(have != nullptr ? ICON_FA_ROTATE "  Update" : ICON_FA_DOWNLOAD "  Download"))
            startDownload({l});
        ImGui::EndDisabled();
    }
    ui::EndRightAligned();
    ImGui::Separator();
    if (!v.error.empty()) {
        ui::WrapText(p.warning, "The file couldn't be loaded: " + v.error);
        if (ui::Button(ICON_FA_ROTATE "  Try again")) startPreview(l);
        return;
    }
    if (v.loadedPath != l.path) {
        ImGui::TextColored(p.textMuted, ICON_FA_SPINNER "  Loading %s...", l.title.c_str());
        return;
    }
    if (v.items.empty()) {
        ui::WrapText(p.textMuted, "Nothing in this file shows in the app's lists (it may only change other books' "
                                  "entries). Open it on GitHub to read it.");
        return;
    }
    const float em = ImGui::GetFontSize();
    const float listWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.3f, em * 12, em * 20);
    ImGui::BeginChild("##preview_list", ImVec2(listWidth, 0), ImGuiChildFlags_Borders);
    ui::SearchBox("##preview_search", v.query, "Search this file", -FLT_MIN);
    std::string group;
    for (std::size_t i = 0; i < v.items.size(); ++i) {
        const PreviewItem& item = v.items[i];
        if (!v.query.empty() && !dnd::containsIgnoreCase(item.name, dnd::trim(v.query))) continue;
        if (item.group != group) {
            group = item.group;
            const auto count =
                std::count_if(v.items.begin(), v.items.end(), [&](const PreviewItem& x) { return x.group == group; });
            ImGui::Spacing();
            ui::SectionLabel((group + " (" + std::to_string(count) + ")").c_str());
        }
        ImGui::PushID(static_cast<int>(i));
        if (ui::FitSelectable(item.name, v.pick == static_cast<int>(i))) v.pick = static_cast<int>(i);
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##preview_entry", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (v.pick >= 0 && v.pick < static_cast<int>(v.items.size())) {
        const PreviewItem& item = v.items[static_cast<std::size_t>(v.pick)];
        if (item.monster >= 0)
            DrawMonsterCard(ctx, v.monsters[static_cast<std::size_t>(item.monster)], item.name);
        else
            DrawReferenceEntry(ctx, v.data.entries[static_cast<std::size_t>(item.entry)]);
    }
    ImGui::EndChild();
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
    if (preview().open) {
        DrawPreview(ctx);
        ImGui::EndPopup();
        return;
    }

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
    if (ui::Button("Close")) ImGui::CloseCurrentPopup();

    if (s.downloadJob.running())
        ImGui::ProgressBar(static_cast<float>(s.downloadDone) /
                               static_cast<float>(std::max<std::size_t>(1, s.downloading.size())),
                           ImVec2(-FLT_MIN, 0), ("Downloading " + s.downloading.front().title).c_str());

    if (s.catalog.empty()) {
        if (s.catalogJob.running())
            ImGui::TextColored(p.textMuted, ICON_FA_SPINNER "  Loading the homebrew index...");
        else
            ui::WrapText(p.warning, "The homebrew index couldn't be loaded. Check the connection and try again.");
        ImGui::EndPopup();
        return;
    }

    const auto results = dnd::searchHomebrew(s.catalog, query, kind == 0 ? "" : kinds[static_cast<std::size_t>(kind)]);
    static bool previewFirst = std::getenv("DND_HOMEBREW_PREVIEW") != nullptr; // screenshots: preview the first result
    if (previewFirst && !results.empty()) {
        previewFirst = false;
        startPreview(*results.front());
    }
    ImGui::TextColored(p.textMuted, "%zu results", results.size());
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp |
                                  ImGuiTableFlags_BordersInnerH;
    if (ImGui::BeginTable("##brew", 5, flags, ImVec2(0, -FLT_MIN))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Author", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("Contents", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("Updated", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 5.5f);
        // The last column holds Installed, Update or Download: as wide as the widest of them (#312).
        const float buttonPad = ImGui::GetStyle().FramePadding.x * 2;
        const float actionWidth = std::max({ImGui::CalcTextSize(ICON_FA_CHECK "  Installed").x,
                                            ImGui::CalcTextSize(ICON_FA_ROTATE "  Update").x + buttonPad,
                                            ImGui::CalcTextSize(ICON_FA_DOWNLOAD "  Download").x + buttonPad});
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, actionWidth);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(results.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const dnd::HomebrewListing& l = *results[static_cast<std::size_t>(row)];
                ImGui::PushID(l.path.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                // The whole row opens the preview (#444); the Download button on it still works.
                if (ui::Selectable("##row", false,
                                   ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap))
                    startPreview(l);
                ui::Tooltip("See what's inside");
                ImGui::SameLine(0, 0);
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
    s.vaultGeneration = WorldViewGeneration();
    if (!s.manifest.vaultStatblocks) return;
    for (const auto& b : dnd::findStatblocks(vault.index())) {
        if (!InShownWorld(b.notePath)) continue;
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
    if (s.manifest.vaultStatblocks && vault.ready() && WorldViewGeneration() != s.vaultGeneration &&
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
        DrawAllWorldsSwitch();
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
        if (ui::Button(ICON_FA_ROTATE "  Check for updates")) startCatalogFetch(true, true);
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
