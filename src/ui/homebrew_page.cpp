// Homebrew workshop: the world's own homebrew file (<World>/DnD Toolbox/Homebrew.json), a tab per
// kind with a list, an editor (raw JSON for now, forms per kind come later) and a live preview,
// import and export, and the homebrew repository browser.

#include "core/bestiary.h"
#include "core/campaign.h" // safeNoteName
#include "core/cr_calc.h"
#include "core/monster_form.h"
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
#include <sstream>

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
    // Monster form, rebuilt when the JSON changes elsewhere.
    std::string formOf;
    bool formOk = false;
    json raw;
    dnd::Statblock before, form;
    std::string traits, actions, bonus, reactions, legendary; // "Name: description" per line
    dnd::CrInput cr;
};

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

// ---- Monsters: the form and the stat block note ---------------------------------------------------

std::string featuresText(const dnd::Statblock::Features& f) {
    std::string out;
    for (const auto& [name, desc] : f) out.append(name).append(desc.empty() ? "" : ": ").append(desc).append("\n");
    return out;
}

dnd::Statblock::Features parseFeatures(const std::string& text) {
    dnd::Statblock::Features out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = dnd::trim(line);
        if (line.empty()) continue;
        const auto colon = line.find(':');
        if (colon == std::string::npos)
            out.emplace_back(line, "");
        else
            out.emplace_back(dnd::trim(line.substr(0, colon)), dnd::trim(line.substr(colon + 1)));
    }
    return out;
}

void buildForm(Editor& e) {
    e.formOf = e.text;
    e.raw = json::parse(e.text, nullptr, false);
    const auto form = dnd::monsterFormFromJson(e.raw);
    e.formOk = form.has_value();
    if (!e.formOk) return;
    e.form = *form;
    e.traits = featuresText(e.form.traits);
    e.actions = featuresText(e.form.actions);
    e.bonus = featuresText(e.form.bonusActions);
    e.reactions = featuresText(e.form.reactions);
    e.legendary = featuresText(e.form.legendary);
    // As the text boxes read back, so an untouched list counts as unchanged.
    e.form.traits = parseFeatures(e.traits);
    e.form.actions = parseFeatures(e.actions);
    e.form.bonusActions = parseFeatures(e.bonus);
    e.form.reactions = parseFeatures(e.reactions);
    e.form.legendary = parseFeatures(e.legendary);
    e.before = e.form;
    json entry = e.raw;
    entry["source"] = "Draft";
    const auto monsters = dnd::parseBestiary({json{{"monster", json::array({entry})}}.dump()});
    e.cr = dnd::CrInput{};
    if (!monsters.empty()) {
        const dnd::Monster& m = monsters.front();
        e.cr.damagePerRound = dnd::estimateDamagePerRound(m);
        const int hit = dnd::estimateAttackBonus(m), dc = dnd::estimateSaveDc(m);
        e.cr.useSaveDc = hit == 0 && dc > 0;
        e.cr.attackBonus = e.cr.useSaveDc ? dc : std::max(hit, 0);
        e.cr.defenses = !m.immune.empty()   ? dnd::DamageDefenses::Immune
                        : !m.resist.empty() ? dnd::DamageDefenses::Resistant
                                            : dnd::DamageDefenses::None;
    }
}

void DrawCr(Editor& e) {
    const Palette& p = palette();
    dnd::CrInput& in = e.cr;
    in.hitPoints = e.form.hitPoints;
    in.armorClass = e.form.armorClass;
    const float w = ImGui::GetFontSize() * 7;
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt("Damage per round", &in.damagePerRound);
    in.damagePerRound = std::clamp(in.damagePerRound, 0, 999);
    ImGui::SameLine();
    ui::HelpMarker("Average damage over three rounds of its best attacks or abilities, with every attack hitting. "
                   "Filled in with an estimate from its actions.");
    ImGui::SetNextItemWidth(w);
    ImGui::InputInt(in.useSaveDc ? "Save DC" : "Attack bonus", &in.attackBonus);
    in.attackBonus = std::clamp(in.attackBonus, 0, 30);
    ImGui::SameLine();
    ImGui::Checkbox("Uses a save DC", &in.useSaveDc);
    int defenses = static_cast<int>(in.defenses);
    static const char* const labels[] = {"No resistances", "Resistant", "Immune"};
    if (ui::SegmentedControl("##defenses", labels, 3, &defenses))
        in.defenses = static_cast<dnd::DamageDefenses>(defenses);
    ui::Tooltip("Resistance or immunity to most damage (e.g. nonmagical weapons) raises its effective hit points");
    const dnd::CrResult r = dnd::calculateCr(in);
    ImGui::Text("Defensive CR %s", r.defensive.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(%d effective HP, AC %d)", r.effectiveHp, in.armorClass);
    ImGui::Text("Offensive CR %s", r.offensive.c_str());
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "(%d damage, %s%d)", in.damagePerRound, in.useSaveDc ? "DC " : "+", in.attackBonus);
    ImGui::TextColored(p.accent, ICON_FA_SCALE_BALANCED "  Suggested CR %s", r.final.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Use it")) e.form.challenge = r.final;
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(p.textMuted,
                       "Typical at CR %s: AC %d, +%d to hit, save DC %d, proficiency +%d. From the 2014 "
                       "DMG table, used for both editions.",
                       r.final.c_str(), r.expectedAc, r.expectedAttack, r.expectedDc, r.proficiency);
    ImGui::PopTextWrapPos();
}

void DrawMonsterForm(Editor& e) {
    const Palette& p = palette();
    if (e.formOf != e.text) buildForm(e);
    if (!e.formOk) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(p.warning, "%s",
                           e.raw.is_object() && e.raw.contains("_copy")
                               ? "This monster is a copy of another (\"_copy\"): edit it in the JSON "
                                 "tab."
                               : "The form can't read this JSON yet: fix it in the JSON tab.");
        ImGui::PopTextWrapPos();
        return;
    }
    ImGui::BeginChild("##form", ImVec2(0, 0));
    dnd::Statblock& d = e.form;
    const float field = -FLT_MIN;
    const auto row = [](const char* label) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(palette().textMuted, "%s", label);
        ImGui::SameLine(ImGui::GetFontSize() * 9);
    };
    row("Name");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##name", &d.name);
    row("Size and type");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##sizetype", "Medium humanoid (elf)", &d.sizeType);
    row("Alignment");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##alignment", "neutral evil", &d.alignment);
    const float narrow = ImGui::GetFontSize() * 6;
    row("AC / HP");
    ImGui::SetNextItemWidth(narrow);
    ImGui::InputInt("##ac", &d.armorClass);
    d.armorClass = std::clamp(d.armorClass, 1, 30);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(narrow);
    ImGui::InputInt("##hp", &d.hitPoints);
    d.hitPoints = std::clamp(d.hitPoints, 1, 9999);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##hd", "hit dice: 6d8 + 18", &d.hitDice);
    row("Speed");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##speed", "30 ft., fly 60 ft. (hover)", &d.speed);
    static const char* const abilities[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    row("Abilities");
    const float column = ImGui::GetCursorPosX();
    for (int i = 0; i < 6; ++i) {
        if (i == 3)
            ImGui::SetCursorPosX(column); // two rows of three
        else if (i)
            ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.2f);
        ImGui::DragInt(abilities[i], &d.stats[static_cast<std::size_t>(i)], 0.2f, 1, 30);
    }
    row("Senses");
    ImGui::SetNextItemWidth(field);
    ImGui::InputTextWithHint("##senses", "darkvision 60 ft., passive Perception 13", &d.senses);
    row("Languages");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##languages", &d.languages);
    row("Resistances");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##resist", &d.resistances);
    row("Immunities");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##immune", &d.immunities);
    row("Vulnerabilities");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##vulnerable", &d.vulnerabilities);
    row("Condition immun.");
    ImGui::SetNextItemWidth(field);
    ImGui::InputText("##conditions", &d.conditionImmunities);
    row("CR");
    ImGui::SetNextItemWidth(narrow);
    ImGui::InputText("##cr", &d.challenge);
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%d XP", dnd::xpForChallenge(d.challenge));
    ImGui::Spacing();
    ImGui::TextColored(p.textMuted, "One per line: \"Name: description\". Tags like {@hit 4} work.");
    const auto features = [](const char* label, std::string* text) {
        ui::SectionLabel(label);
        ImGui::InputTextMultiline((std::string("##") + label).c_str(), text,
                                  ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.5f));
    };
    features("Traits", &e.traits);
    features("Actions", &e.actions);
    features("Bonus actions", &e.bonus);
    features("Reactions", &e.reactions);
    features("Legendary actions", &e.legendary);
    ImGui::Spacing();
    ui::SectionLabel("Challenge rating");
    DrawCr(e);
    ImGui::EndChild();
    d.traits = parseFeatures(e.traits);
    d.actions = parseFeatures(e.actions);
    d.bonusActions = parseFeatures(e.bonus);
    d.reactions = parseFeatures(e.reactions);
    d.legendary = parseFeatures(e.legendary);
    // The JSON follows the form.
    std::string text = editorText(dnd::monsterJsonFromForm(e.raw, e.before, d));
    if (text != e.text) {
        e.text = text;
        e.formOf = text;
    }
}

// The stat block note next to the JSON, in the monster folder (where the old monster builder saved).
std::string monsterNotePath(const std::string& name) {
    const std::string folder = LayoutFolder("monster");
    return vaultStore().index().absolutePath((folder.empty() ? "" : folder + "/") + dnd::safeNoteName(name) + ".md");
}

bool ourNote(const std::string& path) {
    const auto text = dnd::readFile(path);
    return text && text->find("dnd-toolbox/monster") != std::string::npos;
}

void writeMonsterNote(const json& entry, const std::string& oldName) {
    const std::string name = entry.value("name", "");
    auto form = dnd::monsterFormFromJson(entry);
    if (!form || name.empty()) return;
    for (auto* list : {&form->traits, &form->actions, &form->bonusActions, &form->reactions, &form->legendary})
        for (auto& f : *list) f.second = dnd::monsterPlainText(f.second);
    const std::string path = monsterNotePath(name);
    if (dnd::fileStamp(path).exists && !ourNote(path)) {
        Toast("Kept your note " + fs::u8path(path).filename().u8string() + ": it isn't a stat block from the workshop",
              ToastKind::Warning);
        return;
    }
    const std::string text =
        "---\ntags:\n  - monster\n  - dnd-toolbox/monster\n---\n# " + name + "\n\n" + dnd::statblockBlock(*form);
    std::string error;
    if (!dnd::writeFileAtomic(path, text, &error))
        Toast("Couldn't save the stat block note: " + error, ToastKind::Error);
    if (!oldName.empty() && !dnd::equalsIgnoreCase(oldName, name)) {
        const std::string old = monsterNotePath(oldName);
        std::error_code ec;
        if (ourNote(old)) fs::remove(fs::u8path(old), ec);
    }
}

void removeMonsterNote(const std::string& name) {
    const std::string path = monsterNotePath(name);
    std::error_code ec;
    if (ourNote(path)) fs::remove(fs::u8path(path), ec);
    vaultStore().refreshSoon();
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
    e.index = b.file.put(e.prop, j, e.index);
    const json& saved = b.file.entries(e.prop)[static_cast<std::size_t>(e.index)];
    if (saveFile(b)) {
        if (e.prop == "monster") writeMonsterNote(saved, oldName);
        Toast("Saved " + name + " to " + b.rel + (e.prop == "monster" ? " and its stat block note" : ""),
              ToastKind::Success);
    }
    e.text = editorText(saved);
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
        if (prop == "monster" && (raw.is_null() || raw.contains("_copy")))
            if (const dnd::Monster* m = FindMonster(c.waitingKey)) // copies of copies: the resolved monster
                raw = dnd::monsterJsonFromForm(json::object(), dnd::Statblock{}, dnd::monsterForm(*m));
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
            c.waitingKey = e.key();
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
        ui::RequestConfirm("Delete " + name + "?",
                           e.prop == "monster" ? "It's removed from your homebrew file, and its stat block note is "
                                                 "deleted."
                                               : "It's removed from your homebrew file.",
                           "Delete", [name] {
                               PageState& st = page();
                               WorldBrew& w = brew();
                               if (w.file.remove(st.editor.prop, st.editor.index) && saveFile(w)) {
                                   if (st.editor.prop == "monster") removeMonsterNote(name);
                                   Toast("Deleted " + name, ToastKind::Success);
                               }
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
        if (e.prop == "monster" && ImGui::BeginTabItem("Form")) {
            DrawMonsterForm(e);
            ImGui::EndTabItem();
        }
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
