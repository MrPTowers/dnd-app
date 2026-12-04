// Homebrew workshop: the world's own homebrew file (<World>/DnD Toolbox/Homebrew.json), a tab per
// kind with a list, an editor (raw JSON for now, forms per kind come later) and a live preview,
// import and export, and the homebrew repository browser.

#include "core/bestiary.h"
#include "core/reference.h"
#include "core/reorganize.h" // detectWorldFolder
#include "core/storage.h"
#include "core/text.h"
#include "core/world_homebrew.h"
#include "ui/campaign_store.h"
#include "ui/fivetools_store.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <portable-file-dialogs.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>

namespace MyApp {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

// ---- The world's file ---------------------------------------------------------------------------

struct WorldBrew {
    dnd::WorldHomebrew file = dnd::WorldHomebrew::fresh("World");
    std::string world; // vault-relative world folder ("" = the vault)
    std::string rel;   // vault-relative file path
    std::string abs;
    std::string key; // vault root + world it was loaded for
    std::string error;
    dnd::FileStamp stamp;
    double checked = 0.0;
    int version = 0; // bumped whenever the file's content changes here
    int served = -1; // the version the data loaders last got
};

WorldBrew& brew() {
    static WorldBrew b;
    return b;
}

std::string worldFolder() {
    const VaultStore& vault = vaultStore();
    std::string world;
    if (campaigns().active() && dnd::worldFolderOfCampaign(campaigns().campaign->folder(), world)) return world;
    return vault.ready() ? dnd::detectWorldFolder(vault.index()) : "";
}

std::string worldName(const std::string& world) {
    if (!world.empty()) return fs::u8path(world).filename().u8string();
    const std::string root = vaultStore().root();
    return root.empty() ? "World" : fs::u8path(root).filename().u8string();
}

void loadFile(WorldBrew& b) {
    b.error.clear();
    ++b.version;
    b.stamp = dnd::fileStamp(b.abs);
    if (!b.stamp.exists) {
        b.file = dnd::WorldHomebrew::fresh(worldName(b.world));
        return;
    }
    const auto text = dnd::readFile(b.abs);
    std::string error;
    b.file = dnd::WorldHomebrew::parse(text ? *text : "", worldName(b.world), &error);
    if (!error.empty()) b.error = "Couldn't read " + b.rel + ": " + error + ". Saving will replace it.";
}

// Follows the vault and campaign (another world), and the file changing on disk (a sync).
void refresh(WorldBrew& b) {
    const VaultStore& vault = vaultStore();
    if (!vault.ready()) {
        if (!b.key.empty()) {
            const int version = b.version;
            b = WorldBrew{};
            b.version = version + 1;
        }
        return;
    }
    const std::string world = worldFolder();
    const std::string key = vault.root() + "|" + world;
    if (key != b.key) {
        b.key = key;
        b.world = world;
        b.rel = dnd::worldHomebrewPath(world);
        b.abs = vault.index().absolutePath(b.rel);
        loadFile(b);
        return;
    }
    const double now = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
    if (now - b.checked < 2.0) return;
    b.checked = now;
    if (dnd::fileStamp(b.abs) != b.stamp) loadFile(b);
}

bool saveFile(WorldBrew& b) {
    if (b.abs.empty()) {
        Toast("Connect your Obsidian vault first: homebrew lives in the world folder.", ToastKind::Error);
        return false;
    }
    b.file.touch(
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    std::string error;
    if (!dnd::writeFileAtomic(b.abs, b.file.dump(), &error)) {
        Toast("Couldn't save " + b.rel + ": " + error, ToastKind::Error);
        return false;
    }
    b.stamp = dnd::fileStamp(b.abs);
    b.error.clear();
    ++b.version;
    vaultStore().refreshSoon();
    return true;
}

// ---- Page state ---------------------------------------------------------------------------------

struct Editor {
    std::string prop;
    int index = -1; // in the file; -1 = not saved yet
    std::string text;
    std::string error;
    int cursor = 0;
    // Preview, rebuilt when the text changes.
    std::string previewOf;
    std::unique_ptr<dnd::ReferenceData> preview;
    std::vector<dnd::Monster> monsters;
};

struct CopyPicker {
    bool open = false;
    std::string query;
    std::future<json> found;
    std::string waitingFor;
};

struct PageState {
    std::string search[16];
    Editor editor;
    CopyPicker copy;
    std::string title, abbreviation; // rename fields
    std::string renameKey;
    std::unique_ptr<pfd::open_file> importPicker;
    std::unique_ptr<pfd::save_file> exportPicker;
};

PageState& page() {
    static PageState s;
    return s;
}

std::string singular(const std::string& prop) {
    if (prop == "race") return "species";
    if (prop == "class") return "class";
    std::string label;
    for (const auto& k : dnd::workshopKinds())
        if (prop == k.prop) label = dnd::toLower(k.label);
    return label.empty() || label.back() != 's' ? label : label.substr(0, label.size() - 1);
}

dnd::RefKind refKindOf(const std::string& prop) {
    if (prop == "monster") return dnd::RefKind::Monster;
    if (prop == "item") return dnd::RefKind::Item;
    if (prop == "feat") return dnd::RefKind::Feat;
    if (prop == "class") return dnd::RefKind::Class;
    if (prop == "race") return dnd::RefKind::Race;
    if (prop == "background") return dnd::RefKind::Background;
    return dnd::RefKind::Spell;
}

// A blank entry of each kind with the fields 5etools needs.
json blank(const std::string& prop) {
    const json text = json::array({"Describe it here."});
    if (prop == "monster")
        return {{"name", "New monster"},
                {"size", {"M"}},
                {"type", "humanoid"},
                {"alignment", {"N"}},
                {"ac", {12}},
                {"hp", {{"average", 11}, {"formula", "2d8 + 2"}}},
                {"speed", {{"walk", 30}}},
                {"str", 10},
                {"dex", 12},
                {"con", 12},
                {"int", 10},
                {"wis", 10},
                {"cha", 10},
                {"passive", 10},
                {"cr", "1/2"},
                {"action", json::array({{{"name", "Club"},
                                         {"entries",
                                          {"{@atk mw} {@hit 2} to hit, reach 5 ft., one target. {@h}3 "
                                           "({@damage 1d4}) bludgeoning damage."}}}})}};
    if (prop == "item") return {{"name", "New item"}, {"type", "G"}, {"rarity", "none"}, {"entries", text}};
    if (prop == "spell")
        return {{"name", "New spell"},
                {"level", 1},
                {"school", "V"},
                {"time", json::array({{{"number", 1}, {"unit", "action"}}})},
                {"range", {{"type", "point"}, {"distance", {{"type", "feet"}, {"amount", 60}}}}},
                {"components", {{"v", true}, {"s", true}}},
                {"duration", json::array({{{"type", "instant"}}})},
                {"entries", text}};
    if (prop == "feat") return {{"name", "New feat"}, {"category", "G"}, {"entries", text}};
    if (prop == "class")
        return {{"name", "New class"},
                {"hd", {{"number", 1}, {"faces", 8}}},
                {"proficiency", {"str", "con"}},
                {"classFeatures", json::array()}};
    if (prop == "race") return {{"name", "New species"}, {"size", {"M"}}, {"speed", 30}, {"entries", text}};
    return {{"name", "New background"}, {"entries", text}};
}

// The entry as editor text, its name first (nlohmann sorts keys).
std::string editorText(const json& entry) {
    nlohmann::ordered_json out;
    if (entry.contains("name")) out["name"] = entry["name"];
    for (auto it = entry.begin(); it != entry.end(); ++it)
        if (it.key() != "name" && it.key() != "source") out[it.key()] = it.value();
    return out.dump(2);
}

void openEntry(Editor& e, const std::string& prop, int index, const json& entry) {
    e = Editor{};
    e.prop = prop;
    e.index = index;
    e.text = editorText(entry);
}

// The draft as JSON, or null with `error` set.
json parsedDraft(Editor& e) {
    json j = json::parse(e.text, nullptr, false);
    if (j.is_discarded()) {
        e.error = "Not valid JSON yet.";
        return nullptr;
    }
    if (!j.is_object() || !j.contains("name") || !j["name"].is_string() ||
        dnd::trim(j["name"].get<std::string>()).empty()) {
        e.error = "The entry needs a \"name\".";
        return nullptr;
    }
    e.error.clear();
    return j;
}

void rebuildPreview(Editor& e) {
    if (e.previewOf == e.text) return;
    e.previewOf = e.text;
    e.preview.reset();
    e.monsters.clear();
    json j = parsedDraft(e);
    if (j.is_null()) return;
    WorldBrew& b = brew();
    j["source"] = b.file.sourceId();
    json doc = {{"_meta",
                 {{"sources", json::array({{{"json", b.file.sourceId()},
                                            {"abbreviation", b.file.abbreviation()},
                                            {"full", b.file.title()}}})}}},
                {e.prop, json::array({j})}};
    if (e.prop == "monster") {
        e.monsters = dnd::parseBestiary({doc.dump()});
        return;
    }
    e.preview = std::make_unique<dnd::ReferenceData>();
    dnd::addReferenceDocument(*e.preview, doc.dump());
}

void saveEntry(PageState& s, bool replaceExisting) {
    Editor& e = s.editor;
    json j = parsedDraft(e);
    if (j.is_null()) {
        Toast(e.error, ToastKind::Error);
        return;
    }
    WorldBrew& b = brew();
    const std::string name = dnd::trim(j["name"].get<std::string>());
    j["name"] = name;
    const int existing = b.file.find(e.prop, name);
    if (existing >= 0 && existing != e.index && !replaceExisting) {
        ui::RequestConfirm("Replace " + name + "?",
                           "Your homebrew already has a " + singular(e.prop) + " named " + name + ".", "Replace",
                           [] { saveEntry(page(), true); });
        return;
    }
    if (existing >= 0 && existing != e.index && e.index >= 0) { // renamed onto another entry: drop this one
        b.file.remove(e.prop, e.index);
        e.index = b.file.find(e.prop, name);
    }
    e.index = b.file.put(e.prop, j, e.index);
    if (saveFile(b)) Toast("Saved " + name + " to " + b.rel, ToastKind::Success);
    e.text = editorText(b.file.entries(e.prop)[static_cast<std::size_t>(e.index)]);
}

// ---- Drawing ------------------------------------------------------------------------------------

void DrawHeader(PageState& s, WorldBrew& b) {
    const Palette& p = palette();
    if (s.renameKey != b.key + b.file.title() + b.file.abbreviation()) {
        s.renameKey = b.key + b.file.title() + b.file.abbreviation();
        s.title = b.file.title();
        s.abbreviation = b.file.abbreviation();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Source");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    ImGui::InputText("##title", &s.title);
    ui::Tooltip("Shown next to everything you make here, like PHB or MM.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputText("##abbr", &s.abbreviation);
    ui::Tooltip("Short form");
    const bool renamed = dnd::trim(s.title) != b.file.title() || dnd::trim(s.abbreviation) != b.file.abbreviation();
    ImGui::SameLine();
    ImGui::BeginDisabled(!renamed || dnd::trim(s.title).empty() || dnd::trim(s.abbreviation).empty());
    if (ImGui::Button("Rename")) {
        b.file.rename(s.title, s.abbreviation);
        if (saveFile(b)) Toast("Renamed to " + b.file.title(), ToastKind::Success);
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, 16);
    ImGui::BeginDisabled(s.importPicker != nullptr || !pfd::settings::available());
    if (ImGui::Button(ICON_FA_FILE_IMPORT "  Import..."))
        s.importPicker = std::make_unique<pfd::open_file>("Import a 5etools homebrew file", "",
                                                          std::vector<std::string>{"JSON", "*.json"});
    ui::Tooltip("Adds the monsters, items, spells, feats, classes, species and backgrounds of a 5etools homebrew "
                "file to your homebrew (entries with the same name are replaced).");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(s.exportPicker != nullptr || !pfd::settings::available() || b.file.size() == 0);
    if (ImGui::Button(ICON_FA_FILE_EXPORT "  Export..."))
        s.exportPicker = std::make_unique<pfd::save_file>("Export your homebrew", b.file.title() + ".json",
                                                          std::vector<std::string>{"JSON", "*.json"});
    ui::Tooltip("Saves your homebrew as a 5etools homebrew file to share or load elsewhere.");
    ImGui::EndDisabled();
    ImGui::TextColored(p.textMuted, "%zu %s in %s, for every campaign in this world", b.file.size(),
                       b.file.size() == 1 ? "entry" : "entries", b.rel.c_str());
    if (!b.error.empty()) ImGui::TextColored(p.warning, "%s", b.error.c_str());

    if (s.importPicker && s.importPicker->ready(0)) {
        const auto files = s.importPicker->result();
        s.importPicker.reset();
        if (!files.empty()) {
            const auto text = dnd::readFile(files[0]);
            std::string error;
            const int n = text ? b.file.import(*text, &error) : -1;
            if (n < 0)
                Toast("Couldn't import " + fs::u8path(files[0]).filename().u8string() + ": " +
                          (text ? error : std::string("can't read it")),
                      ToastKind::Error);
            else if (n == 0)
                Toast("Nothing to import: the file has no monsters, items, spells, feats, classes, species or "
                      "backgrounds.",
                      ToastKind::Warning);
            else if (saveFile(b))
                Toast("Imported " + std::to_string(n) + (n == 1 ? " entry" : " entries"), ToastKind::Success);
        }
    }
    if (s.exportPicker && s.exportPicker->ready(0)) {
        std::string target = s.exportPicker->result();
        s.exportPicker.reset();
        if (!target.empty()) {
            if (fs::u8path(target).extension().empty()) target += ".json";
            std::string error;
            if (dnd::writeFileAtomic(target, b.file.dump(), &error))
                Toast("Exported to " + target, ToastKind::Success);
            else
                Toast("Couldn't export: " + error, ToastKind::Error);
        }
    }
}

void DrawCopyPicker(PageState& s, const std::string& prop) {
    CopyPicker& c = s.copy;
    if (c.found.valid() && c.found.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        json raw = c.found.get();
        if (raw.is_null()) {
            Toast("Couldn't find the original data for " + c.waitingFor, ToastKind::Error);
        } else {
            raw["name"] = raw.value("name", c.waitingFor) + " (variant)";
            openEntry(s.editor, prop, -1, raw);
        }
    }
    if (c.open) {
        ImGui::OpenPopup("Copy an entry");
        c.open = false;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26, ImGui::GetFontSize() * 24), ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("Copy an entry")) return;
    const dnd::ReferenceData* data = LoadedReference();
    if (!data) {
        ImGui::TextUnformatted("The 5etools data is still loading...");
        ImGui::EndPopup();
        return;
    }
    ImGui::TextColored(palette().textMuted, "Start from a copy of any %s", singular(prop).c_str());
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ui::SearchBox("##copyq", c.query, "Search by name...");
    ImGui::BeginChild("##copylist", ImVec2(0, 0));
    const dnd::RefKind kind = refKindOf(prop);
    const std::string q = dnd::toLower(dnd::trim(c.query));
    int shown = 0;
    for (const auto& e : data->entries) {
        if (e.kind != kind || (!q.empty() && dnd::toLower(e.name).find(q) == std::string::npos)) continue;
        if (++shown > 200) break;
        const std::string label = e.name + "  (" + e.source + ")##" + e.key();
        if (ImGui::Selectable(label.c_str())) {
            c.waitingFor = e.name;
            c.found = std::async(std::launch::async,
                                 [dir = fiveTools().path(), texts = EnabledHomebrewTexts(), prop, name = e.name,
                                  source = e.source] { return dnd::findRawEntry(dir, texts, prop, name, source); });
            ImGui::CloseCurrentPopup();
        }
    }
    if (shown == 0) ImGui::TextColored(palette().textMuted, "Nothing matches.");
    ImGui::EndChild();
    ImGui::EndPopup();
}

// Buttons that put a 5etools tag where the text cursor was.
void DrawTagHelpers(Editor& e) {
    static const char* const tags[][2] = {
        {"Dice", "{@dice 1d6}"},
        {"Damage", "{@damage 2d6}"},
        {"To hit", "{@hit 5}"},
        {"DC", "{@dc 13}"},
        {"Condition", "{@condition prone}"},
        {"Spell", "{@spell fireball}"},
        {"Item", "{@item longsword}"},
        {"Creature", "{@creature goblin}"},
        {"Skill", "{@skill Perception}"},
        {"Recharge", "{@recharge 5}"},
    };
    ImGui::TextColored(palette().textMuted, "Insert");
    const ImGuiStyle& style = ImGui::GetStyle();
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (const auto& t : tags) {
        const float w = ImGui::CalcTextSize(t[0]).x + style.FramePadding.x * 2;
        ImGui::SameLine();
        if (ImGui::GetCursorScreenPos().x + w > right) ImGui::NewLine();
        if (ImGui::SmallButton(t[0])) {
            const std::size_t at =
                std::min<std::size_t>(static_cast<std::size_t>(std::max(e.cursor, 0)), e.text.size());
            e.text.insert(at, t[1]);
            e.cursor = static_cast<int>(at + std::char_traits<char>::length(t[1]));
        }
        ui::Tooltip(t[1]);
    }
}

int trackCursor(ImGuiInputTextCallbackData* data) {
    static_cast<Editor*>(data->UserData)->cursor = data->CursorPos;
    return 0;
}

void DrawEditor(ToolContext& ctx, PageState& s, WorldBrew& b) {
    const Palette& p = palette();
    Editor& e = s.editor;
    const bool saved = e.index >= 0 && e.index < static_cast<int>(b.file.entries(e.prop).size());
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save")) saveEntry(s, false);
    ImGui::SameLine();
    if (saved && ImGui::Button(ICON_FA_TRASH "  Delete")) {
        const std::string name = b.file.entries(e.prop)[static_cast<std::size_t>(e.index)].value("name", "");
        ui::RequestConfirm("Delete " + name + "?", "It's removed from your homebrew file.", "Delete", [] {
            PageState& st = page();
            WorldBrew& w = brew();
            if (w.file.remove(st.editor.prop, st.editor.index) && saveFile(w)) Toast("Deleted", ToastKind::Success);
            st.editor = Editor{};
        });
    }
    if (saved) ImGui::SameLine();
    if (ImGui::Button("Close")) {
        e = Editor{};
        return;
    }
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%s", saved ? "" : "Not saved yet");
    if (!e.error.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(p.warning, "%s", e.error.c_str());
    }

    rebuildPreview(e);
    if (!ImGui::BeginTable("##editor", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) return;
    ImGui::TableNextColumn();
    if (ImGui::BeginTabBar("##editortabs")) {
        if (ImGui::BeginTabItem("JSON")) {
            DrawTagHelpers(e);
            ImGui::InputTextMultiline("##json", &e.text, ImVec2(-FLT_MIN, -FLT_MIN),
                                      ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackAlways,
                                      trackCursor, &e);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::TableNextColumn();
    ImGui::BeginChild("##preview", ImVec2(0, 0));
    if (!e.monsters.empty())
        DrawMonsterCard(ctx, e.monsters.front(), e.monsters.front().name);
    else if (e.preview && !e.preview->entries.empty())
        DrawReferenceEntry(ctx, e.preview->entries.front());
    else
        ui::EmptyState(ICON_FA_EYE, e.error.empty() ? "Nothing to preview." : e.error.c_str());
    ImGui::EndChild();
    ImGui::EndTable();
}

void DrawKind(ToolContext& ctx, PageState& s, WorldBrew& b, int k) {
    const Palette& p = palette();
    const std::string prop = dnd::workshopKinds()[static_cast<std::size_t>(k)].prop;
    const json& list = b.file.entries(prop);
    if (!ImGui::BeginTable("##kind", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) return;
    ImGui::TableSetupColumn("list", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 14);
    ImGui::TableSetupColumn("editor", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextColumn();
    if (ImGui::Button((ICON_FA_PLUS "  New " + singular(prop)).c_str())) openEntry(s.editor, prop, -1, blank(prop));
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_COPY "  Copy...")) {
        s.copy.open = true;
        s.copy.query.clear();
    }
    ui::Tooltip(("Start from any " + singular(prop) + ", official or homebrew").c_str());
    DrawCopyPicker(s, prop);
    std::string& q = s.search[k];
    ui::SearchBox("##q", q);
    ImGui::BeginChild("##entries", ImVec2(0, 0));
    std::vector<std::pair<std::string, int>> rows;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string name = list[i].value("name", "?");
        if (q.empty() || dnd::toLower(name).find(dnd::toLower(dnd::trim(q))) != std::string::npos)
            rows.emplace_back(name, static_cast<int>(i));
    }
    std::sort(rows.begin(), rows.end(),
              [](const auto& a, const auto& z) { return dnd::toLower(a.first) < dnd::toLower(z.first); });
    for (const auto& [name, i] : rows)
        if (ImGui::Selectable((name + "##" + std::to_string(i)).c_str(), s.editor.prop == prop && s.editor.index == i))
            openEntry(s.editor, prop, i, list[static_cast<std::size_t>(i)]);
    if (list.empty())
        ImGui::TextColored(p.textMuted, "No %s yet.",
                           dnd::toLower(dnd::workshopKinds()[static_cast<std::size_t>(k)].label).c_str());
    ImGui::EndChild();
    ImGui::TableNextColumn();
    if (s.editor.prop == prop)
        DrawEditor(ctx, s, b);
    else
        ui::EmptyState(ICON_FA_FLASK,
                       ("Pick a " + singular(prop) + ", make a new one or copy one to start from.").c_str());
    ImGui::EndTable();
}

} // namespace

std::string WorldHomebrewText() {
    WorldBrew& b = brew();
    refresh(b);
    b.served = b.version;
    return b.file.size() ? b.file.dump() : "";
}

void AddWorldHomebrewSource(std::map<std::string, std::string>& sources) {
    WorldBrew& b = brew();
    refresh(b);
    if (b.file.size() == 0) return;
    sources[b.file.sourceId()] = b.file.title();
    sources[b.file.abbreviation()] = b.file.title();
}

void WorldHomebrewTick() {
    WorldBrew& b = brew();
    refresh(b);
    // Saved, imported, synced or another world: the data loaders get the new file.
    if (b.served < 0 || b.served == b.version || !fiveTools().attempted) return;
    b.served = b.version;
    fiveTools().load(false);
    ReloadReference();
}

void DrawHomebrewPage(ToolContext& ctx) {
    PageState& s = page();
    WorldBrew& b = brew();
    refresh(b);
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_FLASK, "Connect your Obsidian vault in Settings: your homebrew is saved in the world "
                                      "folder so every campaign can use it.");
        ImGui::Spacing();
        DrawHomebrewSettings(ctx);
        return;
    }
    DrawHeader(s, b);
    ImGui::Spacing();
    if (!ImGui::BeginTabBar("##homebrewtabs")) return;
    const auto& kinds = dnd::workshopKinds();
    for (int k = 0; k < static_cast<int>(kinds.size()); ++k) {
        const std::size_t n = b.file.entries(kinds[static_cast<std::size_t>(k)].prop).size();
        const std::string label = std::string(kinds[static_cast<std::size_t>(k)].label) +
                                  (n ? " (" + std::to_string(n) + ")" : "") + "###" +
                                  kinds[static_cast<std::size_t>(k)].prop;
        if (ImGui::BeginTabItem(label.c_str())) {
            DrawKind(ctx, s, b, k);
            ImGui::EndTabItem();
        }
    }
    if (ImGui::BeginTabItem(ICON_FA_DOWNLOAD "  Browse")) {
        ImGui::BeginChild("##browse", ImVec2(0, 0));
        DrawHomebrewSettings(ctx);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

} // namespace MyApp
