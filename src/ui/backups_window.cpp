// Settings > Backups (#227): the card, and the window that shows earlier days and versions, what's different, and puts
// them back.

#include "core/clock.h"
#include "core/config.h"
#include "core/log.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/text_diff.h"
#include "core/user_paths.h"
#include "core/world_homebrew.h"
#include "ui/app_state.h"
#include "ui/application.h"
#include "ui/backups.h"
#include "ui/campaign_store.h"
#include "ui/file_picker.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <future>

namespace fs = std::filesystem;

namespace MyApp {

namespace {

using State = dnd::RestoreItem::State;

std::string sizeText(std::uint64_t bytes) {
    char buf[32];
    const double mb = static_cast<double>(bytes) / (1024 * 1024);
    if (mb >= 1024)
        std::snprintf(buf, sizeof buf, "%.1f GB", mb / 1024);
    else if (mb >= 10)
        std::snprintf(buf, sizeof buf, "%.0f MB", mb);
    else if (mb >= 1)
        std::snprintf(buf, sizeof buf, "%.1f MB", mb);
    else
        std::snprintf(buf, sizeof buf, "%.0f KB", bytes ? std::max(1.0, mb * 1024) : 0.0);
    return buf;
}
std::string filesText(std::size_t n) { return std::to_string(n) + (n == 1 ? " file" : " files"); }

// "Today 14:05", "Yesterday 09:12", "Fri, Dec 18, 20:31".
std::string when(long long t) {
    const auto at = static_cast<std::time_t>(t);
    const std::string day = dnd::localTimeText("%Y-%m-%d", at), hour = dnd::localTimeText("%H:%M", at);
    if (day == dnd::todayDate()) return "Today " + hour;
    if (day == dnd::localTimeText("%Y-%m-%d", std::time(nullptr) - 86400)) return "Yesterday " + hour;
    const bool thisYear = day.substr(0, 4) == dnd::todayDate().substr(0, 4);
    return dnd::localTimeText(thisYear ? "%a, %b %d" : "%b %d, %Y", at) + ", " + hour;
}

const char* reason(const std::string& why) {
    if (why == "delete") return "before it was deleted";
    if (why == "rename") return "before it was renamed";
    if (why == "restore") return "before a restore";
    if (why == "import") return "before an import";
    if (why == "fix") return "before a fix";
    if (why == "snapshot") return "daily backup";
    return "";
}

bool isPicture(const std::string& file) {
    const std::string low = dnd::toLower(file);
    for (const char* e : {".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp"})
        if (dnd::endsWith(low, e)) return true;
    return false;
}

// How a file is shown: its name, whose it is (a campaign, the world, the app) and the folder in there.
struct Shown {
    std::string name, group, folder;
};
Shown shownAs(const std::string& file) {
    if (file == dnd::kSettingsBackup) return {"Settings", "App", ""};
    const bool app = dnd::startsWith(file, "app/");
    const std::string rel = file.substr(app ? 4 : 6);
    const auto slash = rel.rfind('/');
    Shown s{rel.substr(slash + 1), app ? "App" : "Vault", slash == std::string::npos ? "" : rel.substr(0, slash)};
    if (const auto dot = s.name.rfind('.'); dot != std::string::npos && dot > 0) { // pictures keep their ending
        const std::string end = dnd::toLower(s.name.substr(dot));
        if (end == ".json" || end == ".md" || end == ".txt") s.name.resize(dot);
    }
    if (app) {
        std::replace(s.name.begin(), s.name.end(), '_', ' '); // dice_macros.txt -> Dice macros
        if (s.folder.empty()) s.name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s.name[0])));
        return s;
    }
    std::string best;
    for (const auto& c : campaigns().campaignFolders)
        if (!c.empty() && c.size() > best.size() && dnd::startsWith(rel, c + "/")) best = c;
    if (best.empty())
        for (const auto& c : campaigns().campaignFolders)
            if (std::string w; dnd::worldFolderOfCampaign(c, w) && !w.empty() && dnd::startsWith(rel, w + "/"))
                best = w;
    if (!best.empty()) {
        s.group = best.substr(best.rfind('/') + 1);
        s.folder = s.folder.size() > best.size() ? s.folder.substr(best.size() + 1) : "";
    }
    if (s.folder == "DnD Toolbox")
        s.folder.clear();
    else if (dnd::startsWith(s.folder, "DnD Toolbox/"))
        s.folder = s.folder.substr(12);
    return s;
}

struct Window {
    bool open = false;
    int tab = 0;   // by day, by file
    int seen = -1; // the store's generation the lists are from
    std::string vault;

    std::vector<dnd::BackupSnapshot> days;
    long long day = 0;
    bool wanted = false; // to be compared once the vault is read
    std::future<std::vector<dnd::RestoreItem>> comparing;
    std::vector<dnd::RestoreItem> items;
    bool compared = false;
    std::string shownItem;

    std::vector<std::string> files;
    std::string search, file;
    std::vector<dnd::BackupVersion> versions;
    std::string version; // the picked one's hash

    // The preview: what's here now against the picked content.
    std::string previewOf;
    std::vector<dnd::DiffLine> lines;
    std::string note;    // instead of lines
    std::string picture; // a file to show
    FilePicker folderPicker;
};
Window& win() {
    static Window w;
    return w;
}

std::string vaultNow() { return campaigns().vaultConnected() ? settings().vaultPath : ""; }
std::string targetOf(const std::string& file) { return dnd::backupTarget(file, vaultNow(), dnd::userConfigDir()); }

void pickDay(Window& w, long long day) {
    w.day = day;
    w.compared = false;
    w.items.clear();
    w.shownItem.clear();
    w.wanted = true;
}

void compareDay(Window& w) {
    if (!w.wanted || (!w.vault.empty() && !vaultStore().ready())) return;
    w.wanted = false;
    const long long day = w.day;
    const auto s = std::find_if(w.days.begin(), w.days.end(), [&](const auto& d) { return d.time == day; });
    if (s == w.days.end()) return;
    w.comparing = std::async(std::launch::async, [s = *s, now = BackupSourcesNow(), vault = vaultNow()] {
        return dnd::compareSnapshot(backupStore(), s, now, vault, dnd::userConfigDir());
    });
}

void pickFile(Window& w, const std::string& file) {
    w.file = file;
    w.versions = backupStore().history(w.vault, file);
    w.version.clear();
    // The first one that isn't what's there now.
    const auto now = dnd::readFile(targetOf(file));
    for (const auto& v : w.versions) {
        const auto then = backupStore().read(v.hash);
        if (now && then && (file == dnd::kSettingsBackup ? dnd::settingsLike(*now, *then) : *now) == *then) continue;
        w.version = v.hash;
        break;
    }
    if (w.version.empty() && !w.versions.empty()) w.version = w.versions.front().hash;
}

void refresh(Window& w) {
    const std::string vault = vaultNow();
    if (w.seen == backupStore().generation() && w.vault == vault) return;
    w.seen = backupStore().generation();
    w.vault = vault;
    w.days = backupStore().snapshots(vault);
    w.files = backupStore().files(vault);
    if (std::none_of(w.days.begin(), w.days.end(), [&](const auto& d) { return d.time == w.day; }))
        pickDay(w, w.days.empty() ? 0 : w.days.front().time);
    if (!w.file.empty()) {
        const std::string version = w.version;
        pickFile(w, w.file);
        if (std::any_of(w.versions.begin(), w.versions.end(), [&](const auto& v) { return v.hash == version; }))
            w.version = version;
    }
}

// After files came back: everything that shows them reads them again.
void reloadEverything() {
    CampaignStore& store = campaigns();
    store.refreshVault();
    if (store.active()) store.reload();
    vaultStore().refreshSoon();
    Window& w = win();
    w.previewOf.clear();
    if (w.day) pickDay(w, w.day);
}

bool restoreSettings(const std::string& hash) {
    const auto text = backupStore().read(hash);
    if (!text) return false;
    dnd::Config cfg;
    settings().writeTo(cfg);
    for (std::size_t at = 0; at < text->size();) {
        const std::size_t end = std::min(text->find('\n', at), text->size());
        const std::string line = text->substr(at, end - at);
        at = end + 1;
        const auto eq = line.find('=');
        if (eq != std::string::npos && dnd::isBackedUpSetting(line.substr(0, eq)))
            cfg.set(line.substr(0, eq), line.substr(eq + 1));
    }
    settings().readFrom(cfg);
    settings().clamp();
    ReapplyTheme();
    const dnd::KeepVersion why("restore");
    saveSettings();
    return true;
}

void restore(const std::vector<dnd::RestoreItem>& items) {
    std::vector<std::string> failed;
    std::size_t back = 0, removed = 0;
    bool app = false;
    dnd::Config before;
    settings().writeTo(before);
    bool tookSettings = false;
    dnd::beginWriteCapture();
    for (const auto& i : items) {
        const std::string target = targetOf(i.file);
        std::string error = "it has no place here";
        if (i.file == dnd::kSettingsBackup) continue;
        if (i.state == State::Newer) {
            if (!target.empty() && dnd::removeFile(target))
                ++removed;
            else
                failed.push_back(shownAs(i.file).name);
            continue;
        }
        if (!target.empty() && dnd::restoreBackup(backupStore(), i.hash, target, &error)) {
            ++back;
            app = app || dnd::startsWith(i.file, "app/");
        } else {
            failed.push_back(shownAs(i.file).name);
            dnd::log::warning("Couldn't restore " + i.file + ": " + error);
        }
    }
    auto writes = dnd::endWriteCapture();
    for (const auto& i : items)
        if (i.file == dnd::kSettingsBackup) {
            tookSettings = restoreSettings(i.hash);
            if (tookSettings)
                ++back;
            else
                failed.emplace_back("Settings");
        }
    dnd::log::info("Restored " + std::to_string(back) + " files, removed " + std::to_string(removed));
    reloadEverything();
    if (!failed.empty())
        Toast("Couldn't restore " + failed.front() +
                  (failed.size() > 1 ? " and " + std::to_string(failed.size() - 1) + " more" : "") +
                  " (the app's log says why)",
              ToastKind::Error);
    if (!back && !removed) return;
    std::string text = "Restored " + filesText(back);
    if (removed) text += ", removed " + std::to_string(removed);
    if (app) text += ". Restart the app to use its lists and homebrew";
    OfferUndo(text, [writes = std::move(writes), before, tookSettings] {
        std::vector<std::string> skipped;
        dnd::restoreCapturedWrites(writes, &skipped);
        if (tookSettings) {
            settings().readFrom(before);
            ReapplyTheme();
            saveSettings();
        }
        reloadEverything();
        if (skipped.empty())
            Toast("Undone", ToastKind::Success);
        else
            Toast(filesText(skipped.size()) + " changed since and stayed as they are", ToastKind::Warning);
    });
}

// ---- the preview ----

void makePreview(Window& w, const std::string& file, const std::string& hash) {
    const std::string key = file + "\n" + hash;
    if (w.previewOf == key) return;
    w.previewOf = key;
    w.lines.clear();
    w.note.clear();
    w.picture.clear();
    auto now = dnd::readFile(targetOf(file));
    if (hash.empty()) { // made since
        w.note = "This file was made after that day. Tick it to remove it; its text stays in the backups.";
        return;
    }
    if (isPicture(file)) {
        w.picture = backupStore().objectPath(hash);
        w.note = now ? "The earlier picture:" : "The picture (it isn't there now):";
        return;
    }
    auto then = backupStore().read(hash);
    if (!then) {
        w.note = "This backup is missing or damaged.";
        return;
    }
    if (then->find('\0') != std::string::npos) {
        w.note = "Not a text file (" + sizeText(then->size()) + ").";
        return;
    }
    if (file == dnd::kSettingsBackup) {
        if (now) now = dnd::settingsToShow(dnd::settingsLike(*now, *then));
        then = dnd::settingsToShow(*then);
    }
    w.lines = dnd::diffLines(now.value_or(""), *then);
    if (w.lines.empty()) w.note = now ? "The same as now." : "An empty file.";
}

// A line of JSON to read: "maxHp": 49, -> maxHp: 49
std::string plainJson(std::string line) {
    if (!line.empty() && line.back() == ',') line.pop_back();
    const auto start = line.find('"'), end = line.find("\": ", start == std::string::npos ? 0 : start + 1);
    if (start != std::string::npos && end != std::string::npos && line.find_first_not_of(' ') == start)
        line = line.substr(0, start) + line.substr(start + 1, end - start - 1) + line.substr(end + 1);
    return line;
}

void drawPreview(Window& w, float height) {
    const Palette& p = palette();
    ImGui::BeginChild("##preview", ImVec2(0, height), ImGuiChildFlags_Borders);
    if (!w.note.empty()) ui::WrapText(p.textMuted, w.note);
    if (!w.picture.empty()) {
        if (const Texture t = LoadTexture(w.picture); t.valid()) {
            const ImVec2 room = ImGui::GetContentRegionAvail();
            const float scale = std::min(
                {1.0f, room.x / static_cast<float>(t.width), std::max(room.y, 40.0f) / static_cast<float>(t.height)});
            ImGui::Image(t.id, ImVec2(static_cast<float>(t.width) * scale, static_cast<float>(t.height) * scale));
        } else
            ui::WrapText(p.textMuted, "It can't be shown.");
    }
    const bool json = dnd::endsWith(w.previewOf.substr(0, w.previewOf.find('\n')), ".json");
    for (const auto& l : w.lines) {
        using Kind = dnd::DiffLine::Kind;
        if (l.kind == Kind::Gap) {
            ui::WrapText(p.textMuted, "... " + std::to_string(l.skipped) +
                                          (l.skipped == 1 ? " line that's the same" : " lines that are the same"));
            continue;
        }
        const std::string line = json ? plainJson(l.text) : l.text;
        const std::string text = line.size() > 2000 ? line.substr(0, 2000) + "..." : line;
        ui::WrapText(l.kind == Kind::Added     ? p.success
                     : l.kind == Kind::Removed ? p.danger
                                               : p.text,
                     (l.kind == Kind::Added     ? "+ "
                      : l.kind == Kind::Removed ? "- "
                                                : "   ") +
                         text);
    }
    ImGui::EndChild();
}

// A row's name with its folder after it, which may be cut. True when it's clicked.
bool nameRow(const Shown& s, bool selected, float width) {
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked =
        ui::Selectable("##row", selected, ImGuiSelectableFlags_AllowOverlap, ImVec2(width, ImGui::GetTextLineHeight()));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float maxX = at.x + width;
    ui::DrawFittedText(draw, at, maxX, ImGui::GetColorU32(ImGuiCol_Text), s.name.c_str());
    const float used = ImGui::CalcTextSize(s.name.c_str()).x + gap;
    if (!s.folder.empty() && used + ImGui::GetFontSize() * 3 < width)
        ui::DrawFittedText(draw, ImVec2(at.x + used, at.y), maxX, ImGui::GetColorU32(palette().textMuted),
                           s.folder.c_str());
    return clicked;
}

// ---- by day ----

void drawDays(Window& w, float height) {
    const Palette& p = palette();
    const float listW = ImGui::GetFontSize() * 13, gap = ImGui::GetStyle().ItemSpacing.x;
    const float side = std::min(listW, ImGui::GetContentRegionAvail().x * 0.34f);
    ImGui::BeginChild("##days", ImVec2(side, height), ImGuiChildFlags_Borders);
    for (const auto& d : w.days) {
        ImGui::PushID(static_cast<int>(d.time));
        const Shown row{when(d.time), "", d.byHand ? "by hand" : ""};
        if (nameRow(row, d.time == w.day, ImGui::GetContentRegionAvail().x) && d.time != w.day) pickDay(w, d.time);
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine(0, gap);
    ImGui::BeginChild("##day", ImVec2(0, height));
    compareDay(w);
    if (w.comparing.valid() &&
        (IsScreenshotMode() || w.comparing.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        w.items = w.comparing.get();
        w.compared = true;
        // By whose they are, then as they were sorted.
        std::stable_sort(w.items.begin(), w.items.end(), [](const auto& a, const auto& b) {
            const std::string x = shownAs(a.file).group, y = shownAs(b.file).group;
            return (x == "App") != (y == "App") ? y == "App" : x < y;
        });
        if (w.shownItem.empty() && !w.items.empty()) w.shownItem = w.items.front().file;
    }
    if (!w.compared)
        ui::WrapText(p.textMuted, "Comparing it with now...");
    else if (w.items.empty())
        ui::WrapText(p.textMuted, "Nothing is different from that day.");
    else {
        const float buttonH = ImGui::GetFrameHeightWithSpacing() * 2, room = ImGui::GetContentRegionAvail().y - buttonH;
        ImGui::BeginChild("##items", ImVec2(0, room * 0.5f), ImGuiChildFlags_Borders);
        std::string group;
        const char* states[] = {"changed", "gone now", "made since"};
        float stateW = 0;
        for (const char* s : states) stateW = std::max(stateW, ImGui::CalcTextSize(s).x);
        for (std::size_t n = 0; n < w.items.size(); ++n) {
            auto& i = w.items[n];
            const Shown s = shownAs(i.file);
            if (s.group != group) {
                group = s.group;
                bool all = true, any = false; // of the ones that come back
                for (const auto& o : w.items)
                    if (shownAs(o.file).group == group && o.state != State::Newer) any = true, all = all && o.chosen;
                ImGui::PushID(group.c_str());
                if (n) ImGui::Spacing();
                const char* title = group == "App" ? "The app's settings and lists" : group.c_str();
                if (!any)
                    ui::FitText(title);
                else if (ui::CheckboxWrapped(title, &all))
                    for (auto& o : w.items)
                        if (shownAs(o.file).group == group && (o.state != State::Newer || !all)) o.chosen = all;
                ImGui::PopID();
            }
            ImGui::PushID(static_cast<int>(n));
            ImGui::Indent();
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 0));
            ImGui::Checkbox("##pick", &i.chosen);
            ImGui::PopStyleVar();
            if (i.state == State::Newer) ui::Tooltip("Tick it to remove it");
            ImGui::SameLine();
            const float width = ImGui::GetContentRegionAvail().x - stateW - gap;
            const float x = ImGui::GetCursorPosX();
            if (nameRow(s, w.shownItem == i.file, width)) w.shownItem = i.file;
            ImGui::SameLine(x + width + gap);
            const auto state = static_cast<std::size_t>(i.state);
            ImGui::TextColored(i.state == State::Missing ? p.warning : p.textMuted, "%s", states[state]);
            ImGui::Unindent();
            ImGui::PopID();
        }
        ImGui::EndChild();
        const auto shown =
            std::find_if(w.items.begin(), w.items.end(), [&](const auto& i) { return i.file == w.shownItem; });
        if (shown != w.items.end()) {
            makePreview(w, shown->file, shown->hash);
            ui::FitTextColored(p.textMuted, "What restoring " + shownAs(shown->file).name + " changes");
            drawPreview(w, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing());
        }
        std::vector<dnd::RestoreItem> chosen;
        std::size_t gone = 0;
        for (const auto& i : w.items)
            if (i.chosen) chosen.push_back(i), gone += i.state == State::Newer;
        std::string label = ICON_FA_CLOCK_ROTATE_LEFT "  Restore " + filesText(chosen.size() - gone);
        if (gone) label += ", remove " + std::to_string(gone);
        ImGui::BeginDisabled(chosen.empty());
        const float width = std::min(ui::ButtonWidth(label.c_str()), ImGui::GetContentRegionAvail().x);
        if (ui::PrimaryButton(label.c_str(), ImVec2(width, 0))) restore(chosen);
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

// ---- by file ----

void drawFiles(Window& w, float height) {
    const Palette& p = palette();
    const float gap = ImGui::GetStyle().ItemSpacing.x, side = ImGui::GetContentRegionAvail().x * 0.42f;
    ImGui::BeginChild("##left", ImVec2(side, height));
    ui::SearchBox("##search", w.search, "Search files...");
    ImGui::BeginChild("##files", ImVec2(0, 0), ImGuiChildFlags_Borders);
    std::vector<std::size_t> list;
    const std::string wanted = dnd::toLower(dnd::trim(w.search));
    for (std::size_t n = 0; n < w.files.size(); ++n)
        if (wanted.empty() ||
            dnd::toLower(w.files[n].substr(w.files[n].find('/') + 1)).find(wanted) != std::string::npos)
            list.push_back(n);
    if (list.empty()) ui::WrapText(p.textMuted, w.files.empty() ? "Nothing yet." : "No file with that name.");
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(list.size()), ImGui::GetTextLineHeightWithSpacing());
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const std::string& file = w.files[list[static_cast<std::size_t>(row)]];
            Shown s = shownAs(file);
            s.folder = s.group + (s.folder.empty() ? "" : " / " + s.folder);
            ImGui::PushID(row);
            if (nameRow(s, file == w.file, ImGui::GetContentRegionAvail().x)) pickFile(w, file);
            ImGui::PopID();
        }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine(0, gap);
    ImGui::BeginChild("##file", ImVec2(0, height));
    if (w.file.empty())
        ui::WrapText(p.textMuted, "Pick a file to see its earlier versions.");
    else {
        const Shown s = shownAs(w.file);
        ui::FitText(s.name);
        ui::FitTextColored(p.textMuted, s.group + (s.folder.empty() ? "" : " / " + s.folder));
        const float room = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 2;
        ImGui::BeginChild("##versions", ImVec2(0, room * 0.4f), ImGuiChildFlags_Borders);
        for (std::size_t n = 0; n < w.versions.size(); ++n) {
            const auto& v = w.versions[n];
            ImGui::PushID(static_cast<int>(n));
            if (nameRow({when(v.saved ? v.saved : v.time), "", reason(v.why)}, v.hash == w.version,
                        ImGui::GetContentRegionAvail().x))
                w.version = v.hash;
            ImGui::PopID();
        }
        ImGui::EndChild();
        makePreview(w, w.file, w.version);
        ui::FitTextColored(p.textMuted, "What restoring it changes");
        drawPreview(w, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing());
        const bool same = w.lines.empty() && w.picture.empty();
        ImGui::BeginDisabled(same);
        if (ui::PrimaryButton(ICON_FA_CLOCK_ROTATE_LEFT "  Restore this version"))
            restore({{w.file, w.version, State::Changed, true}});
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

} // namespace

void ShowBackups(const std::string& what) {
    Window& w = win();
    w.open = true;
    w.seen = -1;
    w.day = 0;
    w.previewOf.clear();
    w.tab = dnd::startsWith(what, "file") ? 1 : 0;
    if (what.size() > 5) pickFile(w, what.substr(5)); // screenshots: "file:<name in the backups>"
}

void DrawBackupsWindow() {
    Window& w = win();
    static const char* kId = "Backups";
    if (w.open) {
        ImGui::OpenPopup(kId);
        w.open = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->WorkSize.x * 0.94f, ImGui::GetFontSize() * 66),
                                    std::min(vp->WorkSize.y * 0.94f, ImGui::GetFontSize() * 46)));
    if (!ImGui::BeginPopupModal(kId, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize)) return;
    refresh(w);
    const char* tabs[] = {"By day", "By file"};
    ui::SegmentedControl("##tab", tabs, 2, &w.tab);
    const float height = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing();
    if (w.tab == 0 && w.days.empty()) {
        ImGui::BeginChild("##none", ImVec2(0, height));
        ui::WrapText(palette().textMuted, BackupBusy() ? "The first backup is being made..."
                                                       : "No backups of this vault yet. The app makes one each day.");
        ImGui::EndChild();
    } else if (w.tab == 0)
        drawDays(w, height);
    else
        drawFiles(w, height);
    if (ui::Button("Close") || ImGui::Shortcut(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void DrawBackupSettings() {
    const Palette& p = palette();
    Window& w = win();
    const dnd::BackupStore& store = backupStore();
    ui::WrapText(p.textMuted, "Earlier versions of everything the app saves, and a backup of all of it each day, kept "
                              "outside your vault: 30 days, then one a week for 6 months.");
    const std::string problem = BackupProblem();
    if (!problem.empty())
        ui::WrapText(p.danger, ICON_FA_TRIANGLE_EXCLAMATION "  Backups stopped: " + problem + ".");
    else if (const long long last = store.lastSnapshot(vaultNow()); BackupBusy())
        ui::WrapText(p.text, "Working...");
    else
        ui::WrapText(p.text, last ? ICON_FA_CIRCLE_CHECK "  Last daily backup: " + when(last) + "."
                                  : std::string("No backup yet."));
    if (ui::Button(ICON_FA_CLOCK_ROTATE_LEFT "  Browse backups...")) ShowBackups();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FLOPPY_DISK "  Back up now"));
    ImGui::BeginDisabled(BackupBusy());
    if (ui::Button(ICON_FA_FLOPPY_DISK "  Back up now")) TakeSnapshotNow();
    ImGui::EndDisabled();

    ImGui::Spacing();
    ui::SectionLabel("Space");
    static const std::array<std::pair<int, const char*>, 6> kLimits = {
        {{512, "500 MB"}, {1024, "1 GB"}, {2048, "2 GB"}, {5120, "5 GB"}, {10240, "10 GB"}, {0, "No limit"}}};
    std::string limit = sizeText(static_cast<std::uint64_t>(settings().backupLimitMb) * 1024 * 1024);
    for (const auto& [mb, label] : kLimits)
        if (mb == settings().backupLimitMb) limit = label;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted((sizeText(store.used()) + " used. At most").c_str());
    ui::FlowSameLine(ImGui::GetFontSize() * 7);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    if (ImGui::BeginCombo("##limit", limit.c_str())) {
        for (const auto& [mb, label] : kLimits)
            if (ui::Selectable(label, mb == settings().backupLimitMb)) {
                settings().backupLimitMb = mb;
                saveSettings();
                BackupsTick(); // it reads the limit
                PruneBackups();
            }
        ImGui::EndCombo();
    }
    ui::Tooltip("When it's full, the oldest backups go first");

    ImGui::Spacing();
    ui::SectionLabel("Folder");
    ui::FitText(BackupDir());
    if (ui::Button(ICON_FA_FOLDER_OPEN "  Open")) OpenExternal(BackupDir());
    ui::FlowSameLine(ui::ButtonWidth("Change..."));
    ImGui::BeginDisabled(BackupBusy() || w.folderPicker.busy() || !FilePicker::available());
    if (ui::Button("Change...")) w.folderPicker.selectFolder("Where should the backups go?", BackupDir());
    ImGui::EndDisabled();
    ui::Tooltip(
        "Another drive keeps them safe if this one breaks. The backups move there, into a folder of their own.");
    if (!settings().backupDir.empty()) {
        ui::FlowSameLine(ui::ButtonWidth("Back to the usual folder"));
        ImGui::BeginDisabled(BackupBusy());
        if (ui::Button("Back to the usual folder")) MoveBackups("");
        ImGui::EndDisabled();
    }
    if (std::string chosen; w.folderPicker.done(chosen) && !chosen.empty()) {
        std::error_code ec;
        const fs::path to = fs::u8path(chosen);
        const std::string folder =
            fs::exists(to / dnd::kBackupMark, ec) ? chosen : (to / "DnD Toolbox backups").u8string();
        const std::string vault = vaultNow();
        if (!vault.empty() &&
            dnd::startsWith(fs::u8path(folder).generic_u8string() + "/", fs::u8path(vault).generic_u8string() + "/"))
            Toast("That's in your vault. Pick a folder outside it, so syncing doesn't copy every backup.",
                  ToastKind::Warning);
        else if (folder != BackupDir())
            MoveBackups(folder);
    }
}

} // namespace MyApp
