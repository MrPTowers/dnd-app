// Homebrew workshop: the world's own homebrew file (<World>/DnD Toolbox/Homebrew.json), a tab per
// kind with a list, an editor (raw JSON for now, forms per kind come later) and a live preview,
// import and export, and the homebrew repository browser.

#include "ui/homebrew_page_internal.h"

#include "core/bestiary.h"
#include "core/campaign.h" // safeNoteName
#include "core/cr_calc.h"
#include "core/monster_form.h"
#include "core/reference.h"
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
#include "ui/undo.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <sstream>

namespace MyApp {

namespace fs = std::filesystem;
using nlohmann::json;

namespace hb {

// ---- The world's file ---------------------------------------------------------------------------

WorldBrew& brew() {
    static WorldBrew b;
    return b;
}

std::string worldName(const std::string& world) {
    if (!world.empty()) return fs::u8path(world).filename().u8string();
    const std::string root = vaultStore().root();
    return root.empty() ? "World" : fs::u8path(root).filename().u8string();
}

void loadFile(WorldBrew& b) {
    b.error.clear();
    ++b.version;
    const auto text = b.watch.read();
    const std::string name = worldName(b.watch.folder());
    if (!text) {
        b.file = dnd::WorldHomebrew::fresh(name);
        return;
    }
    std::string error;
    b.file = dnd::WorldHomebrew::parse(*text, name, &error);
    if (!error.empty()) b.error = "Couldn't read " + b.watch.rel() + ": " + error + ". Saving will replace it.";
}

// Follows the vault and campaign (another world), and the file changing on disk (a sync).
void refresh(WorldBrew& b) {
    if (b.watch.update(VaultFileScope::World, dnd::worldHomebrewPath)) loadFile(b);
}

bool saveFile(WorldBrew& b) {
    if (!b.watch.available()) {
        Toast("Connect your Obsidian vault first: homebrew lives in the world folder.", ToastKind::Error);
        return false;
    }
    b.file.touch(
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    if (!b.watch.write(b.file.dump(), "")) return false;
    b.error.clear();
    ++b.version;
    vaultStore().refreshSoon();
    return true;
}

// ---- Page state ---------------------------------------------------------------------------------

struct CopyPicker {
    bool open = false;
    std::string query;
    std::future<json> found;
    std::string waitingFor;
    std::string waitingKey; // name|source
};

struct PageState {
    std::string search[16];
    Editor editor;
    CopyPicker copy;
    std::string title, abbreviation; // rename fields
    std::string renameKey;
    FilePicker importPicker;
    FilePicker exportPicker;
};

PageState& page() {
    static PageState s;
    return s;
}

std::string singular(const std::string& prop) {
    if (prop == "race") return "species";
    if (prop == "class") return "class";
    if (prop == "subclass") return "subclass";
    std::string label;
    for (const auto& k : dnd::workshopKinds())
        if (prop == k.prop) label = dnd::toLower(k.label);
    return label.empty() || label.back() != 's' ? label : label.substr(0, label.size() - 1);
}

dnd::RefKind refKindOf(const std::string& prop) {
    if (prop == "monster") return dnd::RefKind::Monster;
    if (prop == "item") return dnd::RefKind::Item;
    if (prop == "feat") return dnd::RefKind::Feat;
    if (prop == "class" || prop == "subclass") return dnd::RefKind::Class;
    if (prop == "race") return dnd::RefKind::Race;
    if (prop == "background") return dnd::RefKind::Background;
    if (prop == "magicvariant") return dnd::RefKind::Item;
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
    if (prop == "magicvariant")
        return {{"name", "New variant"},
                {"type", "GV"},
                {"requires", json::array({{{"weapon", true}}})},
                {"inherits",
                 {{"nameSuffix", " of Ash"}, {"rarity", "uncommon"}, {"entries", {"Describe what it adds here."}}}}};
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
                {"subclassTitle", "Path"},
                {"dndToolboxFeatures", json::array({{{"level", 1}, {"name", "New feature"}, {"entries", text}},
                                                    {{"level", 3},
                                                     {"name", "Path"},
                                                     {"gainSubclassFeature", true},
                                                     {"entries", {"You choose a path."}}}})}};
    if (prop == "subclass")
        return {{"name", "New subclass"},
                {"shortName", "New subclass"},
                {"className", "Fighter"},
                {"classSource", "XPHB"},
                {"dndToolboxFeatures", json::array({{{"level", 3}, {"name", "New feature"}, {"entries", text}}})}};
    if (prop == "race")
        return {
            {"name", "New species"},
            {"creatureTypes", {"humanoid"}},
            {"size", {"M"}},
            {"speed", 30},
            {"entries",
             json::array({"Describe the people here.",
                          {{"type", "entries"}, {"name", "New trait"}, {"entries", {"Describe the trait here."}}}})}};
    return {{"name", "New background"},
            {"skillProficiencies", json::array({{{"insight", true}, {"religion", true}}})},
            {"entries", text}};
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
    if (e.prop == "magicvariant" && j.contains("inherits") && j["inherits"].is_object())
        j["inherits"]["source"] = b.file.sourceId();
    json doc = {{"_meta",
                 {{"sources", json::array({{{"json", b.file.sourceId()},
                                            {"abbreviation", b.file.abbreviation()},
                                            {"full", b.file.title()}}})}}},
                {e.prop, json::array({j})}};
    if (const std::string featureProp = dnd::featurePropOf(e.prop); !featureProp.empty()) {
        // Split the features out like saving does, on a scratch copy of the file.
        dnd::WorldHomebrew scratch = dnd::WorldHomebrew::fresh("Preview");
        const int at = scratch.putWithFeatures(e.prop, j);
        json entry = scratch.entries(e.prop)[static_cast<std::size_t>(at)];
        json features = scratch.entries(featureProp);
        const std::string id = scratch.sourceId();
        const auto move = [&](json& x) { // to the world's source
            for (const char* key : {"source", "classSource", "subclassSource", "raceSource"})
                if (x.contains(key) && x[key] == id) x[key] = b.file.sourceId();
        };
        move(entry);
        for (auto& f : features) move(f);
        doc[e.prop] = json::array({entry});
        doc[featureProp] = features;
    }
    if (e.prop == "monster") {
        e.monsters = dnd::parseBestiary({doc.dump()});
        return;
    }
    e.preview = std::make_unique<dnd::ReferenceData>();
    if (const dnd::ReferenceData* loaded = LoadedReference()) e.preview->baseItemsJson = loaded->baseItemsJson;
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
    const std::string oldName = e.index >= 0 && e.index < static_cast<int>(b.file.entries(e.prop).size())
                                    ? b.file.entries(e.prop)[static_cast<std::size_t>(e.index)].value("name", "")
                                    : "";
    if (existing >= 0 && existing != e.index && e.index >= 0) { // renamed onto another entry: drop this one
        b.file.remove(e.prop, e.index);
        e.index = b.file.find(e.prop, name);
    }
    e.index = b.file.putWithFeatures(e.prop, j, e.index);
    const json saved = dnd::featurePropOf(e.prop).empty() ? b.file.entries(e.prop)[static_cast<std::size_t>(e.index)]
                                                          : b.file.withFeatures(e.prop, e.index);
    if (saveFile(b)) {
        if (e.prop == "monster") writeMonsterNote(saved, oldName);
        Toast("Saved " + name + " to " + b.watch.rel() + (e.prop == "monster" ? " and its stat block note" : ""),
              ToastKind::Success);
    }
    e.text = editorText(saved);
}

// ---- Drawing ------------------------------------------------------------------------------------

void DrawHeader(PageState& s, WorldBrew& b) {
    const Palette& p = palette();
    if (s.renameKey != b.watch.abs() + b.file.title() + b.file.abbreviation()) {
        s.renameKey = b.watch.abs() + b.file.title() + b.file.abbreviation();
        s.title = b.file.title();
        s.abbreviation = b.file.abbreviation();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Source");
    ui::FlowSameLine(ImGui::GetFontSize() * 14);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    ImGui::InputText("##title", &s.title);
    ui::Tooltip("Shown next to everything you make here, like PHB or MM.");
    ui::FlowSameLine(ImGui::GetFontSize() * 6);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::InputText("##abbr", &s.abbreviation);
    ui::Tooltip("Short form");
    const bool renamed = dnd::trim(s.title) != b.file.title() || dnd::trim(s.abbreviation) != b.file.abbreviation();
    ui::FlowSameLine(ui::ButtonWidth("Rename"));
    ImGui::BeginDisabled(!renamed || dnd::trim(s.title).empty() || dnd::trim(s.abbreviation).empty());
    if (ui::Button("Rename")) {
        b.file.rename(s.title, s.abbreviation);
        if (saveFile(b)) Toast("Renamed to " + b.file.title(), ToastKind::Success);
    }
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_IMPORT "  Import..."), 16);
    ImGui::BeginDisabled(s.importPicker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FILE_IMPORT "  Import..."))
        s.importPicker.openFile("Import a 5etools homebrew file", "", std::vector<std::string>{"JSON", "*.json"});
    ui::Tooltip("Adds the monsters, items, spells, feats, classes, species and backgrounds of a 5etools homebrew "
                "file to your homebrew (entries with the same name are replaced).");
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_EXPORT "  Export..."));
    ImGui::BeginDisabled(s.exportPicker.busy() || !FilePicker::available() || b.file.size() == 0);
    if (ui::Button(ICON_FA_FILE_EXPORT "  Export..."))
        s.exportPicker.saveFile("Export your homebrew", b.file.title() + ".json",
                                std::vector<std::string>{"JSON", "*.json"});
    ui::Tooltip("Saves your homebrew as a 5etools homebrew file to share or load elsewhere.");
    ImGui::EndDisabled();
    ui::WrapText(p.textMuted, std::to_string(b.file.size()) + (b.file.size() == 1 ? " entry in " : " entries in ") +
                                  b.watch.rel() + ", for every campaign in this world");
    if (!b.error.empty()) ImGui::TextColored(p.warning, "%s", b.error.c_str());

    if (std::string file; s.importPicker.done(file)) {
        if (!file.empty()) {
            const auto text = dnd::readFile(file);
            std::string error;
            const int n = text ? b.file.import(*text, &error) : -1;
            if (n < 0)
                Toast("Couldn't import " + fs::u8path(file).filename().u8string() + ": " +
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
    if (std::string target; s.exportPicker.done(target)) {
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
        if (prop == "monster" && (raw.is_null() || raw.contains("_copy")))
            if (const dnd::Monster* m = FindMonster(c.waitingKey)) // copies of copies: the resolved monster
                raw = dnd::monsterJsonFromForm(json::object(), dnd::Statblock{}, dnd::monsterForm(*m));
        if (raw.is_null()) {
            Toast("Couldn't find the original data for " + c.waitingFor, ToastKind::Error);
        } else {
            raw["name"] = raw.value("name", c.waitingFor) + " (variant)";
            if (prop == "subclass") raw["shortName"] = raw["name"];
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
    // Rows: shown name, entry name, source.
    std::vector<std::array<std::string, 3>> rows;
    for (const auto& e : data->entries) {
        if (e.kind != kind) continue;
        if (prop == "subclass") {
            if (e.subtitle == "Class") // the book subclasses are folded into their class
                for (const auto& n : e.body) {
                    if (n.kind != dnd::EntryNode::Kind::Section || !n.collapsible) continue;
                    const auto open = n.name.rfind(" (");
                    if (open == std::string::npos || n.name.back() != ')') continue;
                    rows.push_back({e.name + ": " + n.name.substr(0, open), n.name.substr(0, open),
                                    n.name.substr(open + 2, n.name.size() - open - 3)});
                }
            else if (e.subtitle.rfind("Subclass of ", 0) == 0)
                rows.push_back({e.name, e.name.substr(e.name.find(": ") + 2), e.source});
            continue;
        }
        if (prop == "class" && e.subtitle != "Class") continue;
        rows.push_back({e.name, e.name, e.source});
    }
    for (const auto& [shownName, name, source] : rows) {
        if (!q.empty() && dnd::toLower(shownName).find(q) == std::string::npos) continue;
        if (++shown > 200) break;
        std::string label = shownName;
        label.append("  (").append(source).append(")##").append(shownName).append("|").append(source);
        if (ui::Selectable(label.c_str())) {
            c.waitingFor = name;
            c.waitingKey = name;
            c.waitingKey.append("|").append(source);
            c.found = std::async(std::launch::async,
                                 [dir = fiveTools().path(), texts = EnabledHomebrewTexts(), prop, name = name,
                                  source = source] { return dnd::findRawEntry(dir, texts, prop, name, source); });
            ImGui::CloseCurrentPopup();
        }
    }
    if (shown == 0) ImGui::TextColored(palette().textMuted, "Nothing matches.");
    ImGui::EndChild();
    ImGui::EndPopup();
}

// Buttons that put a 5etools tag where the text cursor was.
void DrawTagHelpers(std::string& text, int& cursor) {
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
            const std::size_t at = std::min<std::size_t>(static_cast<std::size_t>(std::max(cursor, 0)), text.size());
            text.insert(at, t[1]);
            cursor = static_cast<int>(at + std::char_traits<char>::length(t[1]));
        }
        ui::Tooltip(t[1]);
    }
}

int trackCursor(ImGuiInputTextCallbackData* data) {
    *static_cast<int*>(data->UserData) = data->CursorPos;
    return 0;
}

void DrawEditor(ToolContext& ctx, PageState& s, WorldBrew& b) {
    const Palette& p = palette();
    Editor& e = s.editor;
    const bool saved = e.index >= 0 && e.index < static_cast<int>(b.file.entries(e.prop).size());
    if (ui::PrimaryButton(ICON_FA_FLOPPY_DISK "  Save")) saveEntry(s, false);
    ImGui::SameLine();
    if (saved && ui::Button(ICON_FA_TRASH "  Delete")) {
        const std::string name = b.file.entries(e.prop)[static_cast<std::size_t>(e.index)].value("name", "");
        ui::RequestConfirm("Delete " + name + "?",
                           e.prop == "monster" ? "It's removed from your homebrew file, and its stat block note is "
                                                 "deleted."
                                               : "It's removed from your homebrew file.",
                           "Delete", [name] {
                               PageState& st = page();
                               WorldBrew& w = brew();
                               UndoableDelete undo("Deleted " + name); // #455
                               if (w.file.remove(st.editor.prop, st.editor.index) && saveFile(w)) {
                                   if (st.editor.prop == "monster") removeMonsterNote(name);
                               }
                               st.editor = Editor{};
                           });
    }
    if (saved) ImGui::SameLine();
    if (ui::Button("Close")) {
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
        if (e.prop == "monster" && ImGui::BeginTabItem("Form")) {
            DrawMonsterForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "item" && ImGui::BeginTabItem("Form")) {
            DrawItemForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "spell" && ImGui::BeginTabItem("Form")) {
            DrawSpellForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "feat" && ImGui::BeginTabItem("Form")) {
            DrawFeatForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "class" && ImGui::BeginTabItem("Form")) {
            DrawClassForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "subclass" && ImGui::BeginTabItem("Form")) {
            DrawSubclassForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "race" && ImGui::BeginTabItem("Form")) {
            DrawSpeciesForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "background" && ImGui::BeginTabItem("Form")) {
            DrawBackgroundForm(e);
            ImGui::EndTabItem();
        }
        if (e.prop == "magicvariant" && ImGui::BeginTabItem("Form")) {
            DrawVariantForm(e);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("JSON")) {
            DrawTagHelpers(e.text, e.cursor);
            ImGui::InputTextMultiline("##json", &e.text, ImVec2(-FLT_MIN, -FLT_MIN),
                                      ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackAlways,
                                      trackCursor, &e.cursor);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::TableNextColumn();
    ImGui::BeginChild("##preview", ImVec2(0, 0));
    if (!e.monsters.empty())
        DrawMonsterCard(ctx, e.monsters.front(), e.monsters.front().name);
    else if (e.preview && !e.preview->entries.empty()) {
        if (e.prop == "magicvariant")
            ImGui::TextColored(p.textMuted,
                               "A generic variant: it makes %zu items from the base items it applies to. One of them, "
                               "for example:",
                               e.preview->entries.size());
        DrawReferenceEntry(ctx, e.preview->entries.front());
    } else if (e.prop == "magicvariant" && e.error.empty())
        ui::EmptyState(ICON_FA_EYE,
                       LoadedReference() ? "No base item fits what it applies to." : "The 5etools data is loading...");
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
    // New: from scratch or from an existing entry (and, for items, a generic variant).
    const std::string word = singular(prop);
    if (ui::Button((ICON_FA_PLUS "  New " + word + "...").c_str())) ImGui::OpenPopup("new_entry");
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("new_entry")) {
        const float wrap = ImGui::GetFontSize() * 22;
        const auto choice = [&](const char* label, const std::string& help) {
            const bool picked = ui::Selectable(label);
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
            ImGui::TextColored(p.textMuted, "%s", help.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            return picked;
        };
        if (choice(ICON_FA_FILE "  From scratch", "A blank " + word + " to fill in.")) {
            openEntry(s.editor, prop, -1, blank(prop));
            ImGui::CloseCurrentPopup();
        }
        if (choice(prop == "item" ? ICON_FA_COPY "  From a base item"
                                  : (ICON_FA_COPY "  From an existing " + word).c_str(),
                   prop == "item" ? "Copy one item to tweak, official or homebrew: a longsword that becomes your own "
                                    "blade."
                                  : "Copy any " + word + ", official or homebrew, and change what you like.")) {
            s.copy.open = true;
            s.copy.query.clear();
            ImGui::CloseCurrentPopup();
        }
        if (prop == "item" &&
            choice(ICON_FA_LAYER_GROUP "  A generic variant",
                   "One change that applies to many base items, like \"+1 Weapon\" for every sword and axe, or "
                   "\"Flame Tongue\" for any sword. The app makes the matching items for you.")) {
            openEntry(s.editor, "magicvariant", -1, blank("magicvariant"));
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    DrawCopyPicker(s, prop);
    std::string& q = s.search[k];
    ui::SearchBox("##q", q);
    ImGui::BeginChild("##entries", ImVec2(0, 0));
    struct Row {
        std::string name, prop;
        int index;
    };
    std::vector<Row> rows;
    const auto addRows = [&](const std::string& from) {
        const json& entries = b.file.entries(from);
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const std::string name = (from == "subclass" ? entries[i].value("className", "?") + ": " : std::string()) +
                                     entries[i].value("name", "?");
            if (q.empty() || dnd::toLower(name).find(dnd::toLower(dnd::trim(q))) != std::string::npos)
                rows.push_back({name, from, static_cast<int>(i)});
        }
    };
    addRows(prop);
    if (prop == "item") addRows("magicvariant"); // items and generic variants share the tab
    std::sort(rows.begin(), rows.end(),
              [](const Row& a, const Row& z) { return dnd::toLower(a.name) < dnd::toLower(z.name); });
    for (const auto& r : rows) {
        const bool selected = s.editor.prop == r.prop && s.editor.index == r.index;
        if (ui::Selectable((r.name + "##" + r.prop + std::to_string(r.index)).c_str(), selected))
            openEntry(s.editor, r.prop, r.index,
                      dnd::featurePropOf(r.prop).empty() ? b.file.entries(r.prop)[static_cast<std::size_t>(r.index)]
                                                         : b.file.withFeatures(r.prop, r.index));
        if (r.prop == "magicvariant") {
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("variant").x);
            ImGui::TextColored(p.textMuted, "variant");
            ui::Tooltip("A generic variant: it applies to many base items");
        }
    }
    if (rows.empty() && list.empty() && (prop != "item" || b.file.entries("magicvariant").empty()))
        ImGui::TextColored(p.textMuted, "No %s yet.",
                           dnd::toLower(dnd::workshopKinds()[static_cast<std::size_t>(k)].label).c_str());
    ImGui::EndChild();
    ImGui::TableNextColumn();
    if (s.editor.prop == prop || (prop == "item" && s.editor.prop == "magicvariant"))
        DrawEditor(ctx, s, b);
    else
        ui::EmptyState(ICON_FA_FLASK, (std::string(std::strchr("aeiou", singular(prop)[0]) ? "Pick an " : "Pick a ") +
                                       singular(prop) + " or make a new one (from scratch or from an existing one).")
                                          .c_str());
    ImGui::EndTable();
}

} // namespace hb

using namespace hb;

std::string WorldHomebrewText() {
    WorldBrew& b = brew();
    refresh(b);
    b.served = b.version;
    return b.file.size() ? b.file.dump() : "";
}

int WorldHomebrewVersion() { return brew().version; }

bool WorldHomebrewHas(const std::string& prop, const std::string& name) {
    WorldBrew& b = brew();
    refresh(b);
    return b.file.find(prop, name) >= 0;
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

namespace {
const char* kindIcon(const std::string& prop) { // the Reference's
    if (prop == "monster") return ICON_FA_DRAGON;
    if (prop == "item") return ICON_FA_GEM;
    if (prop == "spell") return ICON_FA_WAND_SPARKLES;
    if (prop == "feat") return ICON_FA_MEDAL;
    if (prop == "class") return ICON_FA_HAT_WIZARD;
    if (prop == "subclass") return ICON_FA_GRADUATION_CAP;
    if (prop == "race") return ICON_FA_PEOPLE_GROUP;
    return ICON_FA_SCROLL;
}
} // namespace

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
    const auto& kinds = dnd::workshopKinds();
    const auto tabName = [&](std::size_t k) {
        const std::string prop = kinds[k].prop;
        const std::size_t n =
            b.file.entries(prop).size() + (prop == "item" ? b.file.entries("magicvariant").size() : 0);
        return std::string(kinds[k].label) + (n ? " (" + std::to_string(n) + ")" : "");
    };
    std::vector<std::string> names = {ICON_FA_DOWNLOAD "  Browse"};
    for (std::size_t k = 0; k < kinds.size(); ++k)
        if (std::string(kinds[k].prop) != "magicvariant") names.push_back(tabName(k));
    const bool iconsOnly = !ui::TabNamesFit(names); // a narrow window or a large zoom (#406)
    if (!ImGui::BeginTabBar("##homebrewtabs", ImGuiTabBarFlags_FittingPolicyMixed)) return;
    for (int k = 0; k < static_cast<int>(kinds.size()); ++k) {
        const std::string kindProp = kinds[static_cast<std::size_t>(k)].prop;
        if (kindProp == "magicvariant") continue; // shown in the Items tab
        const std::string name = tabName(static_cast<std::size_t>(k));
        if (iconsOnly ? ui::TabItem(kindIcon(kindProp), name, kindProp.c_str(), true)
                      : ImGui::BeginTabItem(std::string(name).append("###").append(kindProp).c_str())) {
            DrawKind(ctx, s, b, k);
            ImGui::EndTabItem();
        }
    }
    if (ui::TabItem(ICON_FA_DOWNLOAD, "Browse", "browse", iconsOnly)) {
        ImGui::BeginChild("##browse", ImVec2(0, 0));
        DrawHomebrewSettings(ctx);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

} // namespace MyApp
