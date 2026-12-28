// Settings > Move or share a campaign (#405): the export to another computer or a co-DM, and the import with its
// preview and undo. See core/campaign_bundle.h.

#include "core/campaign_bundle.h"
#include "core/clock.h"
#include "core/config.h"
#include "core/log.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/backups.h"
#include "ui/campaign_store.h"
#include "ui/cloud_sync.h"
#include "ui/file_picker.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>

namespace fs = std::filesystem;

namespace MyApp {

namespace {

using dnd::BundleKind;
using dnd::BundlePart;
using dnd::ImportChoice;
using dnd::ImportState;

template <class T>
bool ready(std::future<T>& f) {
    if (!f.valid()) return false;
    if (IsScreenshotMode()) f.wait();
    return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

std::string sizeText(std::uintmax_t bytes) {
    char buf[32];
    const double mb = static_cast<double>(bytes) / (1024 * 1024);
    if (mb >= 1024)
        std::snprintf(buf, sizeof buf, "%.1f GB", mb / 1024);
    else if (mb >= 1)
        std::snprintf(buf, sizeof buf, "%.0f MB", mb);
    else
        std::snprintf(buf, sizeof buf, "%.0f KB", std::max(1.0, mb * 1024));
    return buf;
}
std::string filesText(std::size_t n) { return std::to_string(n) + (n == 1 ? " file" : " files"); }
std::string nameOf(const std::string& path) { return path.substr(path.rfind('/') + 1); }
std::string joined(const std::vector<std::string>& folders) {
    std::string out;
    for (const auto& f : folders) out += (out.empty() ? "" : ", ") + nameOf(f);
    return out;
}

std::string recordPath() { return dnd::userFile("last-import.json"); }

// Downloads, else the home folder: never the vault, which may be synced to places the zip shouldn't go.
std::string saveFolder() {
    std::error_code ec;
    for (const char* home : {std::getenv("USERPROFILE"), std::getenv("HOME")}) {
        if (!home || !*home) continue;
        const fs::path p = fs::u8path(home);
        if (fs::is_directory(p / "Downloads", ec)) return (p / "Downloads").u8string();
        if (fs::is_directory(p, ec)) return p.u8string();
    }
    return "";
}

struct Export {
    bool open = false, shown = false;
    BundleKind kind = BundleKind::Move;
    std::vector<std::pair<std::string, bool>> campaigns; // folder, picked (a move)
    int coDm = 0;                                        // the one for a co-DM
    bool audio = false, appSettings = true;
    std::string path, pathFor; // where it goes, and the name it was suggested for
    FilePicker picker;

    std::string plannedFor; // what `plan` holds
    std::future<dnd::BundlePlan> planning;
    std::optional<dnd::BundlePlan> plan;

    std::shared_ptr<dnd::BundleProgress> progress;
    std::future<std::string> writing;
    std::string error, donePath; // donePath: finished
    std::vector<std::string> doneCampaigns;

    std::vector<std::string> picked() const {
        std::vector<std::string> out;
        for (std::size_t i = 0; i < campaigns.size(); ++i)
            if (kind == BundleKind::Move ? campaigns[i].second : static_cast<int>(i) == coDm)
                out.push_back(campaigns[i].first);
        return out;
    }
};
Export& ex() {
    static Export e;
    return e;
}

struct Import {
    bool open = false;
    std::string zipPath, vaultPath, readPath, readVault; // typed, and what `bundle` and `files` are for
    FilePicker zipPicker, vaultPicker;
    std::string error;
    std::shared_ptr<dnd::Bundle> bundle;
    std::shared_ptr<dnd::BundleProgress> progress;
    std::future<std::vector<dnd::ImportFile>> comparing;
    std::optional<std::vector<dnd::ImportFile>> files;
    std::string filesFor;
    float restHeight = 300, listHeight = 0; // the window without its list, and the list
    int tab = 0;                            // Changed, New, Same
    int useSettings = -1;                   // the app settings: not chosen, keep, take
    std::map<std::string, std::string> differences;
    std::future<dnd::ImportRecord> importing;
    std::optional<dnd::ImportRecord> done;
    bool tookSettings = false;
};
Import& im() {
    static Import i;
    return i;
}

// ---- export ---------------------------------------------------------------------------------------------------

void suggestPath(Export& e, const std::vector<std::string>& picked) {
    const std::string name = picked.empty() ? "" : picked.size() == 1 ? nameOf(picked[0]) : "Campaigns";
    const std::string wanted =
        name + (e.kind == BundleKind::Move ? " (move) " : " (co-DM) ") + dnd::todayDate() + ".zip";
    if (picked.empty() || e.pathFor == wanted) return;
    // A folder chosen earlier stays; a name typed by hand too.
    const fs::path now = fs::u8path(e.path);
    if (!e.path.empty() && now.filename().u8string() != e.pathFor) return;
    const fs::path folder = e.path.empty() ? fs::u8path(saveFolder()) : now.parent_path();
    e.pathFor = wanted;
    e.path = (folder / fs::u8path(wanted)).u8string();
}

void planExport(Export& e, const std::vector<std::string>& picked) {
    std::string key;
    for (const auto& p : picked) key += p + "\n";
    if (e.planning.valid()) {
        if (!ready(e.planning)) return;
        e.plan = e.planning.get();
    }
    if (key == e.plannedFor || !vaultStore().ready()) return;
    e.plannedFor = key;
    e.plan.reset();
    if (picked.empty()) return;
    dnd::BundleWish wish;
    wish.campaigns = picked;
    for (const auto& [folder, on] : e.campaigns)
        if (std::find(picked.begin(), picked.end(), folder) == picked.end()) wish.otherCampaigns.push_back(folder);
    e.planning =
        std::async(std::launch::async, [vault = vaultStore().index(), wish] { return dnd::planBundle(vault, wish); });
}

void startExport(Export& e, const std::vector<std::string>& picked) {
    const dnd::Settings& st = settings();
    dnd::BundleSpec spec;
    spec.kind = e.kind;
    spec.campaigns = picked;
    spec.vaultRoot = st.vaultPath;
    spec.appVersion = DND_APP_VERSION;
    spec.made = dnd::localTimeText("%Y-%m-%d %H:%M");
    spec.audio = e.audio;
    if (e.kind == BundleKind::Move) {
        if (!st.cloudUrl.empty() && !st.cloudSyncKey.empty())
            spec.cloud = {st.cloudUrl, st.cloudSyncKey, CloudKeysOf(picked)};
        if (e.appSettings) {
            dnd::Config cfg;
            st.writeTo(cfg);
            spec.settings = cfg.values();
            spec.appFiles = dnd::movableAppFiles(dnd::userConfigDir());
        }
    }
    e.error.clear();
    e.doneCampaigns = picked;
    e.progress = std::make_shared<dnd::BundleProgress>();
    e.writing = std::async(std::launch::async, [plan = *e.plan, spec, path = dnd::trim(e.path), p = e.progress] {
        return dnd::writeBundle(plan, spec, path, p.get());
    });
}

void drawProgress(const char* what, const std::shared_ptr<dnd::BundleProgress>& p) {
    ui::WrapText(palette().textMuted, what);
    const int total = p ? p->total.load() : 0, done = p ? p->done.load() : 0;
    ImGui::ProgressBar(total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 0.0f, ImVec2(-FLT_MIN, 0),
                       "");
}

void contentRow(const char* icon, const std::string& label, const std::string& amount) {
    const float right = ImGui::CalcTextSize(amount.c_str()).x, start = ImGui::GetCursorPosX(),
                room = ImGui::GetContentRegionAvail().x;
    ui::FitText(std::string(icon) + "  " + label, room - right - ImGui::GetFontSize());
    ImGui::SameLine(start + room - right);
    ImGui::TextColored(palette().textMuted, "%s", amount.c_str());
}

void drawExportDone(Export& e, bool& close) {
    const Palette& p = palette();
    ui::WrapText(p.success, ICON_FA_CIRCLE_CHECK "  Exported " + joined(e.doneCampaigns) + ".");
    ui::WrapText(p.textMuted, e.donePath);
    if (e.kind == BundleKind::Move) {
        ImGui::Spacing();
        ui::WrapText(p.text, "On the other computer, open Settings, then Move or share a campaign, then Import. Delete "
                             "the zip when it's done: it opens your players' pages to anyone who has it.");
        std::vector<std::string> syncing;
        if (!settings().cloudUrl.empty() && !settings().cloudPaused)
            for (const auto& c : e.doneCampaigns)
                if (!CloudCampaignPaused(c)) syncing.push_back(c);
        if (!settings().cloudUrl.empty()) {
            ImGui::Spacing();
            ui::SectionLabel("Player pages");
            if (syncing.empty())
                ui::WrapText(p.textMuted, "Syncing is paused on this computer. The players' links keep working.");
            else {
                ui::WrapText(p.text,
                             "Two computers syncing one campaign take players' changes from each other. Pause " +
                                 joined(syncing) +
                                 " here once the other computer takes over. The players' "
                                 "links keep working, and your other campaigns keep syncing.");
                if (ui::PrimaryButton(ICON_FA_PAUSE "  Pause syncing here"))
                    for (const auto& c : syncing) SetCloudCampaignPaused(c, true);
            }
        }
    }
    ImGui::Spacing();
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Open its folder"))
        OpenExternal(fs::u8path(e.donePath).parent_path().u8string());
    ui::FlowSameLine(ui::ButtonWidth("Close"));
    if (ui::Button("Close")) close = true;
}

void drawExportForm(Export& e, bool& close) {
    const Palette& p = palette();
    const bool move = e.kind == BundleKind::Move;
    int kind = move ? 0 : 1;
    const char* kinds[] = {ICON_FA_COMPUTER "  To my other computer", ICON_FA_USER_GROUP "  For a co-DM"};
    if (ui::SegmentedControl("##kind", kinds, 2, &kind)) e.kind = kind ? BundleKind::CoDm : BundleKind::Move;
    ui::WrapText(p.textMuted, move ? "Everything, so you can carry on there. Players keep their links."
                                   : "The campaign and its world, without players' links, the invite code or any keys. "
                                     "Your notes and whispers are in it, as you see them.");
    ImGui::Spacing();
    ui::SectionLabel(move ? "Campaigns" : "Campaign");
    if (move)
        for (auto& [folder, on] : e.campaigns) {
            ImGui::PushID(folder.c_str());
            ImGui::Checkbox("##on", &on);
            ImGui::SameLine();
            ui::FitText(nameOf(folder));
            ImGui::PopID();
        }
    else {
        std::vector<std::string> names;
        names.reserve(e.campaigns.size());
        for (const auto& c : e.campaigns) names.push_back(nameOf(c.first));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##campaign", names[static_cast<std::size_t>(e.coDm)].c_str())) {
            for (std::size_t i = 0; i < names.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                if (ui::Selectable(names[i].c_str(), static_cast<int>(i) == e.coDm)) e.coDm = static_cast<int>(i);
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
    }
    const auto picked = e.picked();
    planExport(e, picked);
    suggestPath(e, picked);

    ImGui::Spacing();
    ui::SectionLabel("What goes in");
    if (picked.empty())
        ui::WrapText(p.textMuted, "Tick a campaign.");
    else if (!e.plan)
        ui::WrapText(p.textMuted, vaultStore().ready() ? "Following the links..." : "Reading the vault...");
    else {
        const auto row = [&](BundlePart part, const char* icon, const char* label) {
            contentRow(icon, label, filesText(e.plan->count(part)) + ", " + sizeText(e.plan->size(part)));
        };
        row(BundlePart::Campaign, ICON_FA_BOOK_ATLAS, "The campaign's notes and app data");
        row(BundlePart::World, ICON_FA_EARTH_AMERICAS, "World notes it links to, and the world's app data");
        if (e.plan->count(BundlePart::Pictures)) row(BundlePart::Pictures, ICON_FA_IMAGE, "Pictures and maps they use");
        if (e.plan->otherCampaignLinks > 0)
            ui::WrapText(p.textMuted, "Left out: " + std::to_string(e.plan->otherCampaignLinks) +
                                          (e.plan->otherCampaignLinks == 1 ? " linked note" : " linked notes") +
                                          " from your other campaigns.");
        if (const auto sounds = e.plan->count(BundlePart::Audio))
            ui::CheckboxWrapped(("The Audio folder (" + filesText(sounds) + ", " +
                                 sizeText(e.plan->size(BundlePart::Audio)) + ")###audio")
                                    .c_str(),
                                &e.audio);
    }
    if (move) {
        ui::CheckboxWrapped("This app's settings, spell lists and homebrew files", &e.appSettings);
        ui::Tooltip("Theme, shortcuts, dice macros, spell lists, favorites and the like. Never your Cloudflare token.");
        ImGui::Spacing();
        ui::WrapText(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  Treat this zip like a password. It holds your players' "
                                                             "private links and the key to their pages. Don't share "
                                                             "it, and delete it after importing.");
    }
    ImGui::Spacing();
    ui::SectionLabel("Save it as");
    const float browseW = ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  Browse");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - browseW - ImGui::GetStyle().ItemSpacing.x);
    ImGui::InputText("##path", &e.path);
    ImGui::SameLine();
    ImGui::BeginDisabled(e.picker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Browse"))
        e.picker.saveFile("Export the campaign", e.path, std::vector<std::string>{"Zip", "*.zip"});
    ImGui::EndDisabled();
    if (std::string chosen; e.picker.done(chosen) && !chosen.empty())
        e.path = dnd::endsWith(dnd::toLower(chosen), ".zip") ? chosen : chosen + ".zip";
    const std::string path = dnd::trim(e.path);
    const bool inVault = !vaultStore().index().relativePath(path).empty();
    std::error_code ec;
    if (inVault)
        ui::WrapText(p.danger, "Choose a folder outside the vault, so the zip isn't synced along with your notes.");
    else if (RecentFileStamp(path).exists)
        ui::WrapText(p.warning, "There's already a file with that name. It will be replaced.");
    if (!e.error.empty()) ui::WrapText(p.danger, e.error);

    ImGui::Spacing();
    ImGui::BeginDisabled(picked.empty() || !e.plan || inVault || !dnd::endsWith(dnd::toLower(path), ".zip"));
    if (ui::PrimaryButton(ICON_FA_FILE_EXPORT "  Export")) startExport(e, picked);
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth("Cancel"));
    if (ui::Button("Cancel")) close = true;
}

void drawExportDialog() {
    Export& e = ex();
    static const char* kId = "Export a campaign";
    if (e.open) {
        ImGui::OpenPopup(kId);
        e.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float width = std::min(vp->WorkSize.x * 0.9f, ImGui::GetFontSize() * 36);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, vp->WorkSize.y * 0.94f));
    if (!ImGui::BeginPopupModal(kId, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    bool close = false;
    if (ready(e.writing)) {
        e.error = e.writing.get();
        if (e.error.empty()) {
            e.donePath = dnd::trim(e.path);
            dnd::log::info("Exported " + joined(e.doneCampaigns));
        }
    }
    if (e.writing.valid()) {
        drawProgress("Writing the zip...", e.progress);
        if (ui::Button("Stop")) e.progress->stop = true;
    } else if (!e.donePath.empty())
        drawExportDone(e, close);
    else
        drawExportForm(e, close);
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void openExport(BundleKind kind) {
    Export& e = ex();
    if (e.writing.valid()) { // still going from before
        e.open = true;
        return;
    }
    const std::string open = campaigns().active() ? campaigns().campaign->folder() : "";
    e.kind = kind;
    e.campaigns.clear();
    e.coDm = 0;
    for (const auto& f : campaigns().campaignFolders) {
        if (f == open) e.coDm = static_cast<int>(e.campaigns.size());
        e.campaigns.emplace_back(f, f == open);
    }
    e.audio = false;
    e.appSettings = true;
    e.plannedFor.clear(); // the notes may have changed
    e.error.clear();
    e.donePath.clear();
    e.open = true;
}

// ---- import ---------------------------------------------------------------------------------------------------

// Whether a folder can take the import: a vault, or an empty (or new) folder that becomes one.
enum class VaultPick { None, Vault, New, No };
VaultPick checkVault(const std::string& path) {
    if (path.empty()) return VaultPick::None;
    if (RecentIsObsidianVault(path)) return VaultPick::Vault;
    std::error_code ec;
    const fs::path p = fs::u8path(path);
    if (!p.is_absolute()) return VaultPick::No;
    if (!fs::exists(p, ec)) return fs::is_directory(p.parent_path(), ec) ? VaultPick::New : VaultPick::No;
    return fs::is_directory(p, ec) && fs::is_empty(p, ec) ? VaultPick::New : VaultPick::No;
}

void openZip(Import& i) {
    i.readPath = dnd::trim(i.zipPath);
    i.error.clear();
    i.files.reset();
    i.filesFor.clear();
    i.differences.clear();
    i.useSettings = -1;
    auto b = dnd::openBundle(i.readPath, &i.error);
    i.bundle = b ? std::make_shared<dnd::Bundle>(std::move(*b)) : nullptr;
}

void compareWith(Import& i, const std::string& vault) {
    if (i.comparing.valid()) {
        if (!ready(i.comparing)) return;
        i.files = i.comparing.get();
        const auto any = [&](ImportState s) {
            return std::any_of(i.files->begin(), i.files->end(), [&](const auto& f) { return f.state == s; });
        };
        i.tab = any(ImportState::Changed) ? 0 : any(ImportState::New) ? 1 : 2;
    }
    const std::string key = i.readPath + "\n" + vault;
    if (key == i.filesFor) return;
    i.filesFor = key;
    i.files.reset();
    i.progress = std::make_shared<dnd::BundleProgress>();
    i.comparing = std::async(std::launch::async,
                             [b = i.bundle, vault, p = i.progress] { return dnd::compareBundle(*b, vault, p.get()); });
}

// The first lines that differ, for the tooltip.
const std::string& difference(Import& i, const dnd::ImportFile& f) {
    auto [it, fresh] = i.differences.try_emplace(f.path);
    if (!fresh) return it->second;
    const std::string low = dnd::toLower(f.path);
    if (!dnd::endsWith(low, ".md") && !dnd::endsWith(low, ".json")) return it->second = "The files aren't the same.";
    const auto mine = dnd::readFile((fs::u8path(i.readVault) / fs::u8path(f.path)).u8string());
    const auto* entry = i.bundle->zip.find(f.entry);
    const auto theirs = entry ? i.bundle->zip.read(*entry) : std::nullopt;
    if (!mine || !theirs) return it->second = "One of them can't be read.";
    std::size_t line = 0;
    for (std::size_t c = 0; c < std::min(mine->size(), theirs->size()) && (*mine)[c] == (*theirs)[c]; ++c)
        if ((*mine)[c] == '\n') line = c + 1;
    const auto at = [&](const std::string& text) {
        std::string s = dnd::trim(text.substr(line, std::min<std::size_t>(text.find('\n', line), line + 160) - line));
        while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back(); // a cut letter
        if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xC0) s.pop_back();
        return s.empty() ? std::string("(nothing)") : s;
    };
    return it->second = "First difference:\nHere: " + at(*mine) + "\nIn the zip: " + at(*theirs);
}

void startImport(Import& i, const std::string& vault, VaultPick pick) {
    if (pick == VaultPick::New) {
        std::error_code ec;
        fs::create_directories(fs::u8path(vault) / ".obsidian", ec);
        if (ec) {
            i.error = "Couldn't make the vault: " + ec.message();
            return;
        }
    }
    i.error.clear();
    i.tookSettings = i.useSettings == 1;
    i.progress = std::make_shared<dnd::BundleProgress>();
    i.importing = std::async(std::launch::async, [b = i.bundle, files = *i.files, vault,
                                                  config = i.tookSettings ? dnd::userConfigDir() : std::string(),
                                                  p = i.progress] {
        const auto keep = [&](const std::string& path, const std::string& data, std::string* error) {
            return BackupNow(path, data, "import", error, vault);
        };
        return dnd::importBundle(*b, files, vault, keep, config, p.get());
    });
}

bool samePages(const dnd::Bundle& b) { return settings().cloudUrl.empty() || settings().cloudUrl == b.cloud.url; }

// The files are in: the vault, the settings and the player pages follow, all in one record for the undo.
void finishImport(Import& i) {
    dnd::ImportRecord r = i.importing.get();
    r.made = dnd::localTimeText("%Y-%m-%d %H:%M");
    dnd::Settings& st = settings();
    dnd::Config before;
    st.writeTo(before);
    const auto keep = [&](const std::string& key) { r.settingsBefore[key] = before.get(key); };
    if (i.tookSettings) {
        dnd::Config cfg = before;
        for (const auto& [key, value] : i.bundle->settings) {
            keep(key);
            cfg.set(key, value);
        }
        st.readFrom(cfg);
        ReapplyTheme();
    }
    if (!i.bundle->cloud.url.empty() && samePages(*i.bundle)) {
        for (const char* key : {"cloud_url", "cloud_sync_key", "cloud_campaigns"}) keep(key);
        st.cloudUrl = i.bundle->cloud.url;
        st.cloudSyncKey = i.bundle->cloud.syncKey;
        st.cloudCampaigns = dnd::mergeCloudCampaigns(st.cloudCampaigns, i.bundle->cloud.campaigns);
    }
    saveSettings();
    std::string error;
    if (!dnd::writeFileAtomic(recordPath(), dnd::importRecordToJson(r), &error))
        r.errors.push_back("The undo's list (" + error + ")");
    dnd::log::info("Imported " + joined(r.campaigns) + ": " + std::to_string(r.added) + " new, " +
                   std::to_string(r.replaced) + " replaced");
    for (const auto& e : r.errors) dnd::log::warning("Import: " + e);

    CampaignStore& store = campaigns();
    if (st.vaultPath != r.vaultRoot) store.setVault(r.vaultRoot);
    store.refreshVault();
    if (store.active())
        store.reload();
    else if (!r.campaigns.empty())
        store.open(r.campaigns.front(), true);
    vaultStore().refreshSoon();
    i.done = std::move(r);
}

void drawFiles(Import& i) {
    const Palette& p = palette();
    std::array<std::vector<std::size_t>, 3> lists;
    std::size_t open = 0;
    for (std::size_t n = 0; n < i.files->size(); ++n) {
        const auto& f = (*i.files)[n];
        lists[f.state == ImportState::Changed ? 0 : f.state == ImportState::New ? 1 : 2].push_back(n);
        if (f.state == ImportState::Changed && f.choice == ImportChoice::None) ++open;
    }
    const std::string labels[] = {"Changed (" + std::to_string(lists[0].size()) + ")",
                                  "New (" + std::to_string(lists[1].size()) + ")",
                                  "Already here (" + std::to_string(lists[2].size()) + ")"};
    const char* tabs[] = {labels[0].c_str(), labels[1].c_str(), labels[2].c_str()};
    ui::SegmentedControl("##files", tabs, 3, &i.tab);
    const auto& list = lists[static_cast<std::size_t>(i.tab)];
    if (i.tab == 0 && !list.empty()) {
        ui::WrapText(p.textMuted,
                     "These are different on this computer. Choose for each one, or for all at once. Hover "
                     "over a name to see what's different.");
        const auto all = [&](const char* label, ImportChoice c) {
            if (!ui::Button(label)) return;
            for (const auto n : list) {
                auto& f = (*i.files)[n];
                if (c != ImportChoice::Both || f.canKeepBoth) f.choice = c;
            }
        };
        all("Keep all mine", ImportChoice::Keep);
        ui::FlowSameLine(ui::ButtonWidth("Replace all"));
        all("Replace all", ImportChoice::Replace);
        ui::FlowSameLine(ui::ButtonWidth("Keep both of all"));
        all("Keep both of all", ImportChoice::Both);
        ui::Tooltip("The other one comes in as \"Name 2\". Only for notes and pictures: the app's own data needs "
                    "one or the other.");
    }
    const float rowH = ImGui::GetFrameHeightWithSpacing();
    // As tall as its rows, but the buttons under it stay on the screen.
    const float room = ImGui::GetMainViewport()->WorkSize.y * 0.92f - i.restHeight,
                wanted = rowH * static_cast<float>(std::clamp<std::size_t>(list.size(), 1, 12)) +
                         ImGui::GetStyle().WindowPadding.y * 2;
    i.listHeight = std::max(rowH * 3, std::min(wanted, room));
    ImGui::BeginChild("##list", ImVec2(0, i.listHeight), ImGuiChildFlags_Borders);
    if (list.empty()) ui::WrapText(p.textMuted, i.tab == 0 ? "Nothing here is different." : "None.");
    const char* choices[] = {"Keep mine", "Replace", "Keep both"};
    const float choiceW = ui::SegmentedControlWidth(choices, 3);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(list.size()), rowH);
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            auto& f = (*i.files)[list[static_cast<std::size_t>(row)]];
            ImGui::PushID(row);
            const float start = ImGui::GetCursorPosX(), room = ImGui::GetContentRegionAvail().x;
            ImGui::AlignTextToFramePadding();
            const float nameW = i.tab == 0 ? room - choiceW - ImGui::GetStyle().ItemSpacing.x : room;
            // Its name first, then where it is, which may be cut.
            const std::string name = nameOf(f.path);
            ImGui::BeginGroup();
            ui::FitText(name, nameW);
            const float left = nameW - ImGui::GetItemRectSize().x - ImGui::GetStyle().ItemSpacing.x;
            if (name.size() < f.path.size() && left > ImGui::GetFontSize() * 3) {
                ImGui::SameLine();
                ui::FitTextColored(p.textMuted, f.path.substr(0, f.path.size() - name.size() - 1), left);
            }
            ImGui::EndGroup();
            if (i.tab == 0) {
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                    ui::ShowTooltip((f.path + "\n\n" + difference(i, f)).c_str());
                ImGui::SameLine(start + room - choiceW);
                int c = static_cast<int>(f.choice) - 1;
                if (ui::SegmentedControl("##choice", choices, f.canKeepBoth ? 3 : 2, &c))
                    f.choice = static_cast<ImportChoice>(c + 1);
            }
            ImGui::PopID();
        }
    ImGui::EndChild();
    if (open > 0)
        ui::WrapText(p.warning,
                     open == 1 ? "1 file still needs a choice." : std::to_string(open) + " files still need a choice.");
}

void drawImportDone(Import& i, bool& close) {
    const Palette& p = palette();
    const dnd::ImportRecord& r = *i.done;
    ui::WrapText(p.success, ICON_FA_CIRCLE_CHECK "  Imported " + joined(r.campaigns) + ": " +
                                filesText(static_cast<std::size_t>(r.added)) + " added, " + std::to_string(r.replaced) +
                                " replaced.");
    if (r.replaced) ui::WrapText(p.textMuted, "The replaced ones are in Settings > Backups.");
    if (i.tookSettings)
        ui::WrapText(p.text, "Restart the app to use all the settings, spell lists and homebrew that came along.");
    if (!r.errors.empty()) {
        ui::WrapText(p.danger, "Not everything came in:");
        for (std::size_t n = 0; n < std::min<std::size_t>(r.errors.size(), 6); ++n)
            ui::WrapText(p.textMuted, r.errors[n]);
        if (r.errors.size() > 6)
            ui::WrapText(p.textMuted,
                         "and " + std::to_string(r.errors.size() - 6) + " more (they're in the app's log).");
    }
    if (i.bundle->kind == BundleKind::Move)
        ui::WrapText(p.text, "Delete the zip now: it opens your players' pages to anyone who has it.");
    ImGui::Spacing();
    const std::string open = campaigns().active() ? campaigns().campaign->folder() : "";
    for (const auto& c : r.campaigns) {
        if (c == open) continue;
        const std::string label = ICON_FA_FOLDER_OPEN "  Open " + nameOf(c);
        if (ui::FitButton(label.c_str(), std::min(ui::ButtonWidth(label.c_str()), ImGui::GetContentRegionAvail().x)) &&
            campaigns().open(c, true))
            close = true;
    }
    if (ui::Button("Close")) close = true;
}

void drawImportForm(Import& i, bool& close) {
    const Palette& p = palette();
    const auto pathRow = [&](const char* id, const char* hint, std::string& path, FilePicker& picker, bool folder) {
        const float browseW = ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  Browse");
        ImGui::PushID(id);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - browseW - ImGui::GetStyle().ItemSpacing.x);
        bool set = ImGui::InputTextWithHint("##path", hint, &path, ImGuiInputTextFlags_EnterReturnsTrue) ||
                   ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SameLine();
        ImGui::BeginDisabled(picker.busy() || !FilePicker::available());
        if (ui::Button(ICON_FA_FOLDER_OPEN "  Browse")) {
            if (folder)
                picker.selectFolder("Choose a vault, or an empty folder", path);
            else
                picker.openFile("Import a campaign", saveFolder(), {"Zip", "*.zip"});
        }
        ImGui::EndDisabled();
        if (std::string chosen; picker.done(chosen) && !chosen.empty()) {
            path = chosen;
            set = true;
        }
        ImGui::PopID();
        return set;
    };
    ui::SectionLabel("The export");
    if (pathRow("zip", "The zip from the other computer", i.zipPath, i.zipPicker, false) &&
        !dnd::trim(i.zipPath).empty())
        openZip(i);
    if (!i.error.empty()) ui::WrapText(p.danger, i.error);

    const bool connected = campaigns().vaultConnected();
    std::string vault = connected ? settings().vaultPath : dnd::trim(i.vaultPath);
    VaultPick pick = connected ? VaultPick::Vault : VaultPick::None;
    if (i.bundle) {
        const dnd::Bundle& b = *i.bundle;
        ui::WrapText(p.text, joined(b.campaigns) +
                                 (b.kind == BundleKind::Move ? ", to move here" : ", from another DM") +
                                 (b.made.empty() ? "" : ". Exported " + b.made) + ".");
        if (dnd::compareVersions(b.appVersion, DND_APP_VERSION) > 0)
            ui::WrapText(p.warning, "It was made by version " + b.appVersion +
                                        " of the app, newer than this one. Update "
                                        "first if you can.");
        if (!connected) {
            ImGui::Spacing();
            ui::SectionLabel("Where your notes go");
            pathRow("vault", "Folder of an Obsidian vault, or an empty folder", i.vaultPath, i.vaultPicker, true);
            vault = dnd::trim(i.vaultPath);
            static std::pair<std::string, double> checked;
            static VaultPick last = VaultPick::None;
            if (checked.first != vault || ImGui::GetTime() - checked.second > 1) {
                checked = {vault, ImGui::GetTime()};
                last = checkVault(vault);
            }
            pick = last;
            ui::WrapText(pick == VaultPick::No ? p.danger : p.textMuted,
                         pick == VaultPick::None    ? "Pick your Obsidian vault, or an empty folder to make a new one."
                         : pick == VaultPick::Vault ? "An Obsidian vault. The app connects to it."
                         : pick == VaultPick::New   ? "This becomes a new Obsidian vault. Open it in Obsidian with "
                                                      "\"Open folder as vault\"."
                                                    : "That folder has files in it but isn't an Obsidian vault.");
        }
    }
    bool okay = false;
    if (i.bundle && pick != VaultPick::None && pick != VaultPick::No) {
        const dnd::Bundle& b = *i.bundle;
        i.readVault = vault;
        compareWith(i, vault);
        ImGui::Spacing();
        if (!i.files)
            drawProgress("Comparing it with your vault...", i.progress);
        else {
            drawFiles(i);
            okay = dnd::importReady(*i.files);
        }
        if (!b.settings.empty()) {
            ImGui::Spacing();
            ui::SectionLabel("App settings, spell lists and homebrew files");
            const char* which[] = {"Keep this computer's", "Use the other computer's"};
            ui::SegmentedControl("##settings", which, 2, &i.useSettings);
            okay = okay && i.useSettings >= 0;
        }
        if (!b.cloud.url.empty()) {
            ImGui::Spacing();
            ui::SectionLabel("Player pages");
            ui::WrapText(p.text, samePages(b)
                                     ? "Players' links keep working, and this computer syncs them from now on. Pause "
                                       "syncing of the campaign on the other computer."
                                     : "This computer already has player pages of its own, so it leaves the other "
                                       "computer's alone. To use those, disconnect yours first, under Player pages "
                                       "anywhere.");
        }
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(!okay);
    if (ui::PrimaryButton(ICON_FA_FILE_IMPORT "  Import")) startImport(i, vault, pick);
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth("Cancel"));
    if (ui::Button("Cancel")) close = true;
    if (i.files) i.restHeight = ImGui::GetCursorPosY() + ImGui::GetStyle().WindowPadding.y - i.listHeight;
}

void drawImportDialog() {
    Import& i = im();
    static const char* kId = "Import a campaign";
    if (i.open) {
        ImGui::OpenPopup(kId);
        i.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float width = std::min(vp->WorkSize.x * 0.92f, ImGui::GetFontSize() * 48);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, vp->WorkSize.y * 0.94f));
    if (!ImGui::BeginPopupModal(kId, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    bool close = false;
    if (ready(i.importing)) finishImport(i);
    if (i.importing.valid())
        drawProgress("Bringing the files in...", i.progress);
    else if (i.done)
        drawImportDone(i, close);
    else
        drawImportForm(i, close);
    if (close) {
        if (i.progress) i.progress->stop = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void openImport(const std::string& zip = "") {
    Import& i = im();
    i.open = true;
    if (i.importing.valid()) return;
    i.zipPath = zip;
    i.bundle.reset();
    i.files.reset();
    i.filesFor.clear();
    i.error.clear();
    i.done.reset();
    if (!zip.empty()) openZip(i);
}

// ---- undo -----------------------------------------------------------------------------------------------------

std::optional<dnd::ImportRecord>& lastImport() {
    static std::optional<dnd::ImportRecord> record;
    static dnd::FileStamp seen;
    if (const auto now = RecentFileStamp(recordPath()); now != seen) {
        seen = now;
        const auto text = now.exists ? dnd::readFile(recordPath()) : std::nullopt;
        record = text ? dnd::importRecordFromJson(*text) : std::nullopt;
    }
    return record;
}

void undoLastImport() {
    const auto record = lastImport();
    if (!record) return;
    std::vector<std::string> skipped;
    const int back =
        dnd::undoImport(*record, [](const std::string& name) { return backupStore().read(name); }, &skipped);
    if (!record->settingsBefore.empty()) {
        dnd::Config cfg;
        settings().writeTo(cfg);
        for (const auto& [key, value] : record->settingsBefore) cfg.set(key, value);
        settings().readFrom(cfg);
        ReapplyTheme();
        saveSettings();
    }
    dnd::removeFile(recordPath());
    lastImport().reset();
    CampaignStore& store = campaigns();
    store.refreshVault();
    if (store.active()) {
        if (dnd::fileStamp(store.campaign->dataDir() + "/Campaign.md").exists)
            store.reload();
        else { // it came with the import
            store.close();
            settings().campaignFolder.clear();
            saveSettings();
        }
    }
    vaultStore().refreshSoon();
    for (const auto& s : skipped) dnd::log::info("Import undo left " + s + " (changed since)");
    Toast("Undid the import: " + std::to_string(back) + " files" +
              (skipped.empty() ? "" : "; " + std::to_string(skipped.size()) + " changed since and were left alone"),
          skipped.empty() ? ToastKind::Success : ToastKind::Warning);
}

} // namespace

void ShowMoveOrShare(const std::string& what) {
    if (what.rfind("import", 0) == 0)
        openImport(what.size() > 7 ? what.substr(7) : "");
    else
        openExport(what == "export:co-dm" ? BundleKind::CoDm : BundleKind::Move);
}

void DrawMoveOrShare() {
    const Palette& p = palette();
    campaigns().ensureOpened();
    ui::WrapText(p.textMuted, "Pack a campaign with its notes, world and app data into one zip: to carry on at another "
                              "computer, or to hand it to a co-DM. An import shows every file before it changes "
                              "anything.");
    const bool can = campaigns().vaultConnected() && !campaigns().campaignFolders.empty();
    ImGui::BeginDisabled(!can);
    if (ui::Button(ICON_FA_FILE_EXPORT "  Export...")) openExport(BundleKind::Move);
    ImGui::EndDisabled();
    if (!can) ui::Tooltip("Connect a vault with a campaign first");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_IMPORT "  Import..."));
    if (ui::Button(ICON_FA_FILE_IMPORT "  Import...")) openImport();
    if (const auto& last = lastImport()) {
        ImGui::Spacing();
        ui::WrapText(p.textMuted, "Last import: " + joined(last->campaigns) + ", " + last->made);
        if (ui::Button(ICON_FA_ROTATE_LEFT "  Undo import"))
            ui::RequestConfirm(
                "Undo the last import?",
                "Files it added are removed, and replaced ones and settings come back. Files you changed "
                "since stay as they are.",
                "Undo import", undoLastImport);
    }
    drawExportDialog();
    drawImportDialog();
}

} // namespace MyApp
