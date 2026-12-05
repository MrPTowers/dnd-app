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
    // Item forms: the description as paragraphs.
    std::string entriesText;
    bool entriesPlain = true;
    int entriesCursor = 0;
    std::string higherText;   // spells: "At higher levels"
    std::string subclassText; // spells: "Cleric: Light Domain, ..."
    // Classes and subclasses: text fields kept as typed (by field) and tag-button cursors.
    std::map<std::string, std::string> texts;
    std::map<std::string, int> cursors;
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
    e.index = b.file.putWithFeatures(e.prop, j, e.index);
    const json saved = dnd::featurePropOf(e.prop).empty() ? b.file.entries(e.prop)[static_cast<std::size_t>(e.index)]
                                                          : b.file.withFeatures(e.prop, e.index);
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
        if (ImGui::Selectable(label.c_str())) {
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

// ---- Items and item variants: form fields bound to the entry's JSON keys ---------------------------

void syncRaw(Editor& e) {
    if (e.formOf == e.text) return;
    e.formOf = e.text;
    e.raw = json::parse(e.text, nullptr, false);
    e.formOk = e.raw.is_object();
    e.entriesText.clear();
    e.entriesPlain = true;
    const json& obj = e.prop == "magicvariant" && e.formOk ? e.raw.value("inherits", json::object()) : e.raw;
    e.higherText.clear();
    e.subclassText.clear();
    e.texts.clear();
    if (e.formOk && e.prop == "spell") {
        for (const auto& h : e.raw.value("entriesHigherLevel", json::array()))
            for (const auto& p : h.is_object() ? h.value("entries", json::array()) : json::array())
                if (p.is_string()) e.higherText += (e.higherText.empty() ? "" : "\n\n") + p.get<std::string>();
        const json cls = e.raw.value("classes", json::object());
        for (const auto& sc : cls.is_object() ? cls.value("fromSubclass", json::array()) : json::array())
            if (sc.is_object() && sc.contains("class") && sc.contains("subclass"))
                e.subclassText += (e.subclassText.empty() ? "" : ", ") + sc["class"].value("name", "") + ": " +
                                  sc["subclass"].value("name", "");
    }
    if (e.formOk)
        for (const auto& p : obj.value("entries", json::array())) {
            if (!p.is_string())
                e.entriesPlain = false;
            else
                e.entriesText += (e.entriesText.empty() ? "" : "\n\n") + p.get<std::string>();
        }
}

void formRow(const char* label) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(palette().textMuted, "%s", label);
    ImGui::SameLine(ImGui::GetFontSize() * 9);
}

bool keyText(json& obj, const char* key, const char* label, const char* hint = "") {
    formRow(label);
    std::string v = obj.contains(key) && obj[key].is_string() ? obj[key].get<std::string>() : "";
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::InputTextWithHint((std::string("##") + key).c_str(), hint, &v)) return false;
    if (dnd::trim(v).empty())
        obj.erase(key);
    else
        obj[key] = v;
    return true;
}

bool keyInt(json& obj, const char* key, const char* label, int scale = 1) {
    formRow(label);
    int v = obj.contains(key) && obj[key].is_number() ? static_cast<int>(obj[key].get<double>() / scale) : 0;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    if (!ImGui::InputInt((std::string("##") + key).c_str(), &v)) return false;
    if (v <= 0)
        obj.erase(key);
    else
        obj[key] = v * scale;
    return true;
}

bool keyCombo(json& obj, const char* key, const char* label,
              const std::vector<std::pair<std::string, std::string>>& options) {
    formRow(label);
    const std::string v = obj.contains(key) && obj[key].is_string() ? obj[key].get<std::string>() : "";
    std::string shown = v.empty() ? "-" : v;
    for (const auto& [code, name] : options)
        if (code == v.substr(0, v.find('|'))) shown = name;
    bool changed = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo((std::string("##") + key).c_str(), shown.c_str())) {
        for (const auto& [code, name] : options)
            if (ImGui::Selectable(name.c_str(), code == v)) {
                if (code.empty())
                    obj.erase(key);
                else
                    obj[key] = code;
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

const std::vector<std::pair<std::string, std::string>>& rarities() {
    static const std::vector<std::pair<std::string, std::string>> r = {
        {"none", "None (mundane)"}, {"common", "Common"},       {"uncommon", "Uncommon"}, {"rare", "Rare"},
        {"very rare", "Very rare"}, {"legendary", "Legendary"}, {"artifact", "Artifact"}, {"unknown", "Unknown"}};
    return r;
}

bool attunement(json& obj) {
    formRow("Attunement");
    bool on = obj.contains("reqAttune") && obj["reqAttune"] != false;
    std::string by =
        obj.contains("reqAttune") && obj["reqAttune"].is_string() ? obj["reqAttune"].get<std::string>() : "";
    bool changed = ImGui::Checkbox("Requires attunement", &on);
    if (on) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        changed = ImGui::InputTextWithHint("##attuneby", "by a wizard (optional)", &by) || changed;
    }
    if (changed) {
        if (!on)
            obj.erase("reqAttune");
        else if (dnd::trim(by).empty())
            obj["reqAttune"] = true;
        else
            obj["reqAttune"] = by;
    }
    return changed;
}

bool bonuses(json& obj) {
    bool c = keyText(obj, "bonusWeapon", "Weapon bonus", "+1 to attack and damage");
    c = keyText(obj, "bonusAc", "AC bonus", "+1") || c;
    c = keyText(obj, "bonusSpellAttack", "Spell attack bonus", "+1") || c;
    c = keyText(obj, "bonusSavingThrow", "Saving throw bonus", "+1") || c;
    return c;
}

bool description(Editor& e, json& obj) {
    ui::SectionLabel("Description");
    if (!e.entriesPlain) {
        ImGui::TextColored(palette().textMuted, "It has lists or tables: edit the text in the JSON tab.");
        return false;
    }
    const std::string was = e.entriesText;
    DrawTagHelpers(e.entriesText, e.entriesCursor);
    ImGui::TextColored(palette().textMuted, "A blank line starts a new paragraph.");
    const bool typed =
        ImGui::InputTextMultiline("##entries", &e.entriesText, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 8),
                                  ImGuiInputTextFlags_CallbackAlways, trackCursor, &e.entriesCursor);
    if (!typed && was == e.entriesText) return false;
    json paragraphs = json::array();
    std::string part;
    std::istringstream in(e.entriesText);
    for (std::string line; std::getline(in, line);) {
        if (dnd::trim(line).empty()) {
            if (!dnd::trim(part).empty()) paragraphs.push_back(dnd::trim(part));
            part.clear();
        } else {
            part += (part.empty() ? "" : " ") + line;
        }
    }
    if (!dnd::trim(part).empty()) paragraphs.push_back(dnd::trim(part));
    obj["entries"] = paragraphs;
    return true;
}

bool lootBox(json& obj) {
    formRow("Loot and shops");
    bool on = !obj.value("dndToolboxNoLoot", false);
    if (!ImGui::Checkbox("Can appear in random loot and shops", &on)) return false;
    if (on)
        obj.erase("dndToolboxNoLoot");
    else
        obj["dndToolboxNoLoot"] = true;
    return true;
}

void DrawItemForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##itemform", ImVec2(0, 0));
    json& j = e.raw;
    bool c = keyText(j, "name", "Name");
    static const std::vector<std::pair<std::string, std::string>> types = {{"", "Wondrous item"},
                                                                           {"G", "Adventuring gear"},
                                                                           {"M", "Melee weapon"},
                                                                           {"R", "Ranged weapon"},
                                                                           {"A", "Ammunition"},
                                                                           {"LA", "Light armor"},
                                                                           {"MA", "Medium armor"},
                                                                           {"HA", "Heavy armor"},
                                                                           {"S", "Shield"},
                                                                           {"P", "Potion"},
                                                                           {"SC", "Scroll"},
                                                                           {"RD", "Rod"},
                                                                           {"WD", "Wand"},
                                                                           {"RG", "Ring"},
                                                                           {"SCF", "Spellcasting focus"},
                                                                           {"INS", "Instrument"},
                                                                           {"AT", "Artisan's tools"},
                                                                           {"T", "Tools"},
                                                                           {"TG", "Trade good"},
                                                                           {"FD", "Food and drink"}};
    if (keyCombo(j, "type", "Type", types)) {
        c = true;
        if (j.contains("type"))
            j.erase("wondrous");
        else
            j["wondrous"] = true;
    }
    c = keyCombo(j, "rarity", "Rarity", rarities()) || c;
    c = attunement(j) || c;
    formRow("Weight");
    float weight = j.contains("weight") && j["weight"].is_number() ? j["weight"].get<float>() : 0.0f;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    if (ImGui::InputFloat("lb.##weight", &weight, 0, 0, "%.2g")) {
        c = true;
        if (weight <= 0)
            j.erase("weight");
        else
            j["weight"] = weight;
    }
    c = keyInt(j, "value", "Value (gp)", 100) || c;
    const std::string type = j.value("type", "");
    const std::string base = type.substr(0, type.find('|'));
    if (base == "M" || base == "R" || base == "A") {
        ui::SectionLabel("Weapon");
        c = keyText(j, "dmg1", "Damage", "1d8") || c;
        static const std::vector<std::pair<std::string, std::string>> damage = {
            {"B", "Bludgeoning"}, {"P", "Piercing"}, {"S", "Slashing"},  {"A", "Acid"},     {"C", "Cold"},
            {"F", "Fire"},        {"O", "Force"},    {"L", "Lightning"}, {"N", "Necrotic"}, {"I", "Poison"},
            {"Y", "Psychic"},     {"R", "Radiant"},  {"T", "Thunder"}};
        c = keyCombo(j, "dmgType", "Damage type", damage) || c;
        c = keyText(j, "dmg2", "Versatile damage", "1d10") || c;
        c = keyText(j, "range", "Range", "80/320") || c;
        formRow("Properties");
        static const char* const props[][2] = {{"F", "Finesse"},     {"L", "Light"},      {"H", "Heavy"},
                                               {"2H", "Two-handed"}, {"V", "Versatile"},  {"T", "Thrown"},
                                               {"R", "Reach"},       {"A", "Ammunition"}, {"LD", "Loading"}};
        json list = j.value("property", json::array());
        int n = 0;
        for (const auto& pr : props) {
            bool on = false;
            for (const auto& x : list)
                on = on || (x.is_string() && x.get<std::string>().substr(0, x.get<std::string>().find('|')) == pr[0]);
            if (n++ % 3)
                ImGui::SameLine();
            else if (n > 1)
                ImGui::SetCursorPosX(ImGui::GetFontSize() * 9 + ImGui::GetStyle().WindowPadding.x);
            if (ImGui::Checkbox(pr[1], &on)) {
                c = true;
                json next = json::array();
                for (const auto& x : list)
                    if (!(x.is_string() && x.get<std::string>().substr(0, x.get<std::string>().find('|')) == pr[0]))
                        next.push_back(x);
                if (on) next.push_back(pr[0]);
                if (next.empty())
                    j.erase("property");
                else
                    j["property"] = next;
            }
        }
    }
    if (base == "LA" || base == "MA" || base == "HA" || base == "S") {
        ui::SectionLabel("Armor");
        c = keyInt(j, "ac", base == "S" ? "AC bonus" : "Armor class") || c;
        c = keyInt(j, "strength", "Strength needed") || c;
        formRow("Stealth");
        bool stealth = j.value("stealth", false);
        if (ImGui::Checkbox("Disadvantage on Stealth", &stealth)) {
            c = true;
            if (stealth)
                j["stealth"] = true;
            else
                j.erase("stealth");
        }
    }
    ui::SectionLabel("Magic");
    c = bonuses(j) || c;
    c = keyInt(j, "charges", "Charges") || c;
    c = keyText(j, "recharge", "Recharge", "dawn") || c;
    c = lootBox(j) || c;
    c = description(e, j) || c;
    ImGui::EndChild();
    if (c) {
        e.text = editorText(j);
        e.formOf = e.text;
    }
}

json paragraphsOf(const std::string& text) {
    json out = json::array();
    std::string part;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (dnd::trim(line).empty()) {
            if (!dnd::trim(part).empty()) out.push_back(dnd::trim(part));
            part.clear();
        } else {
            part += (part.empty() ? "" : " ") + line;
        }
    }
    if (!dnd::trim(part).empty()) out.push_back(dnd::trim(part));
    return out;
}

// A list of strings ("fire, cold") as one text field.
bool keyList(json& obj, const char* key, const char* label, const char* hint) {
    formRow(label);
    std::string v;
    for (const auto& x : obj.value(key, json::array()))
        if (x.is_string()) v += (v.empty() ? "" : ", ") + x.get<std::string>();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::InputTextWithHint((std::string("##") + key).c_str(), hint, &v)) return false;
    json list = json::array();
    std::istringstream in(v);
    for (std::string part; std::getline(in, part, ',');)
        if (!dnd::trim(part).empty()) list.push_back(dnd::toLower(dnd::trim(part)));
    if (list.empty())
        obj.erase(key);
    else
        obj[key] = list;
    return true;
}

bool spellTime(json& j, float narrow) {
    bool c = false;
    json& t = j["time"];
    if (!t.is_array() || t.empty() || !t[0].is_object()) t = json::array({{{"number", 1}, {"unit", "action"}}});
    formRow("Casting time");
    int n = t[0].value("number", 1);
    ImGui::SetNextItemWidth(narrow);
    if (ImGui::InputInt("##timen", &n)) {
        t[0]["number"] = std::max(1, n);
        c = true;
    }
    ImGui::SameLine();
    static const char* const units[] = {"action", "bonus", "reaction", "minute", "hour"};
    static const char* const unitNames[] = {"Action", "Bonus action", "Reaction", "Minute(s)", "Hour(s)"};
    int u = 0;
    for (int i = 0; i < 5; ++i)
        if (t[0].value("unit", "action") == units[i]) u = i;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::Combo("##timeu", &u, unitNames, 5)) {
        t[0]["unit"] = units[u];
        c = true;
    }
    if (u == 2) c = keyText(t[0], "condition", "Reaction trigger", "which you take when...") || c;
    return c;
}

bool spellRange(json& j, float narrow) {
    json& r = j["range"];
    if (!r.is_object()) r = {{"type", "point"}, {"distance", {{"type", "feet"}, {"amount", 60}}}};
    static const char* const shapes[] = {
        "Distance",    "Self",        "Touch",         "Sight",       "Unlimited",
        "Cone (self)", "Line (self)", "Radius (self)", "Cube (self)", "Emanation (self)"};
    static const char* const areas[] = {"cone", "line", "radius", "cube", "emanation"};
    static const char* const points[] = {"", "self", "touch", "sight", "unlimited"};
    const std::string type = r.value("type", "point");
    const json dist = r.value("distance", json::object());
    const std::string dtype = dist.value("type", "feet");
    int shape = 0;
    if (type == "point")
        for (int i = 1; i < 5; ++i)
            if (dtype == points[i]) shape = i;
    for (int i = 0; i < 5; ++i)
        if (type == areas[i] || (i == 2 && type == "sphere")) shape = 5 + i;
    formRow("Range");
    int amount = dist.value("amount", 60);
    bool miles = dtype == "miles";
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    bool changed = ImGui::Combo("##shape", &shape, shapes, 10);
    if (shape == 0 || shape >= 5) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(narrow);
        changed = ImGui::InputInt("##amount", &amount, 0) || changed;
        ImGui::SameLine();
        if (shape == 0)
            changed = ImGui::Checkbox("miles", &miles) || changed;
        else
            ImGui::TextUnformatted("ft.");
    }
    if (!changed) return false;
    amount = std::max(1, amount);
    if (shape == 0)
        r = {{"type", "point"}, {"distance", {{"type", miles ? "miles" : "feet"}, {"amount", amount}}}};
    else if (shape < 5)
        r = {{"type", "point"}, {"distance", {{"type", points[shape]}}}};
    else
        r = {{"type", areas[shape - 5]}, {"distance", {{"type", "feet"}, {"amount", amount}}}};
    return true;
}

bool spellComponents(json& j) {
    bool c = false;
    json& comp = j["components"];
    if (!comp.is_object()) comp = json::object();
    formRow("Components");
    bool v = comp.value("v", false), s = comp.value("s", false), m = comp.contains("m");
    bool changed = ImGui::Checkbox("V", &v);
    ImGui::SameLine();
    changed = ImGui::Checkbox("S", &s) || changed;
    ImGui::SameLine();
    changed = ImGui::Checkbox("M", &m) || changed;
    if (changed) {
        c = true;
        const auto flag = [&comp](const char* key, bool on) {
            if (on)
                comp[key] = true;
            else
                comp.erase(key);
        };
        flag("v", v);
        flag("s", s);
        if (m && !comp.contains("m")) comp["m"] = "a pinch of ash";
        if (!m) comp.erase("m");
    }
    if (!comp.contains("m")) return c;
    json mat =
        comp["m"].is_object() ? comp["m"] : json{{"text", comp["m"].is_string() ? comp["m"].get<std::string>() : ""}};
    bool edited = keyText(mat, "text", "Material", "a diamond worth 300+ GP, which the spell consumes");
    edited = keyInt(mat, "cost", "Cost (gp)", 100) || edited;
    formRow("Consumed");
    bool consume = mat.value("consume", false);
    if (ImGui::Checkbox("The spell consumes it", &consume)) {
        edited = true;
        if (consume)
            mat["consume"] = true;
        else
            mat.erase("consume");
    }
    if (edited) {
        c = true;
        comp["m"] = mat.size() == 1 && mat.contains("text") ? mat["text"] : mat;
    }
    return c;
}

bool spellDuration(json& j, float narrow) {
    bool c = false;
    json& d = j["duration"];
    if (!d.is_array() || d.empty() || !d[0].is_object()) d = json::array({{{"type", "instant"}}});
    static const char* const kinds[] = {"Instantaneous", "Timed", "Until dispelled", "Special"};
    static const char* const codes[] = {"instant", "timed", "permanent", "special"};
    int kind = 0;
    for (int i = 0; i < 4; ++i)
        if (d[0].value("type", "instant") == codes[i]) kind = i;
    formRow("Duration");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::Combo("##dkind", &kind, kinds, 4)) {
        c = true;
        d[0] = {{"type", codes[kind]}};
        if (kind == 1) d[0]["duration"] = {{"type", "minute"}, {"amount", 1}};
        if (kind == 2) d[0]["ends"] = json::array({"dispel"});
    }
    if (kind != 1) return c;
    json& span = d[0]["duration"];
    if (!span.is_object()) span = {{"type", "minute"}, {"amount", 1}};
    ImGui::SameLine();
    int amount = span.value("amount", 1);
    ImGui::SetNextItemWidth(narrow);
    if (ImGui::InputInt("##damount", &amount, 0)) {
        span["amount"] = std::max(1, amount);
        c = true;
    }
    ImGui::SameLine();
    static const char* const spans[] = {"round", "minute", "hour", "day"};
    int si = 1;
    for (int i = 0; i < 4; ++i)
        if (span.value("type", "minute") == spans[i]) si = i;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    if (ImGui::Combo("##dspan", &si, spans, 4)) {
        span["type"] = spans[si];
        c = true;
    }
    formRow("Concentration");
    bool conc = d[0].value("concentration", false);
    if (ImGui::Checkbox("Needs concentration", &conc)) {
        c = true;
        if (conc)
            d[0]["concentration"] = true;
        else
            d[0].erase("concentration");
    }
    return c;
}

bool spellLists(Editor& e, json& j) {
    bool c = false;
    json& cls = j["classes"];
    if (!cls.is_object()) cls = json::object();
    json from = cls.value("fromClassList", json::array());
    std::vector<std::pair<std::string, std::string>> classes; // name, source
    const auto known = [&classes](const std::string& name) {
        return std::any_of(classes.begin(), classes.end(), [&name](const auto& x) { return x.first == name; });
    };
    if (const dnd::ReferenceData* data = LoadedReference())
        for (const auto& r : data->entries)
            if (r.kind == dnd::RefKind::Class && r.name.find(':') == std::string::npos &&
                r.source.rfind("UA", 0) != 0 && !known(r.name))
                classes.emplace_back(r.name, r.source);
    for (const auto& x : from)
        if (x.is_object() && !known(x.value("name", "")))
            classes.emplace_back(x.value("name", ""), x.value("source", ""));
    std::sort(classes.begin(), classes.end());
    const float col = ImGui::GetFontSize() * 9.5f;
    const int cols = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / col));
    int n = 0;
    for (const auto& [name, source] : classes) {
        bool on = std::any_of(from.begin(), from.end(),
                              [&name](const json& x) { return x.is_object() && x.value("name", "") == name; });
        if (n % cols) ImGui::SameLine(col * static_cast<float>(n % cols));
        ++n;
        if (ImGui::Checkbox(name.c_str(), &on)) {
            c = true;
            json next = json::array();
            for (const auto& x : from)
                if (!(x.is_object() && x.value("name", "") == name)) next.push_back(x);
            if (on) next.push_back({{"name", name}, {"source", source}});
            from = next;
            if (next.empty())
                cls.erase("fromClassList");
            else
                cls["fromClassList"] = next;
        }
    }
    if (classes.empty()) ImGui::TextColored(palette().textMuted, "The 5etools data is loading...");
    formRow("Subclasses");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##subclasses", "Cleric: Light Domain, Warlock: The Fiend", &e.subclassText)) {
        c = true;
        json subs = json::array();
        std::istringstream in(e.subclassText);
        for (std::string part; std::getline(in, part, ',');) {
            const auto colon = part.find(':');
            if (colon == std::string::npos) continue;
            const std::string className = dnd::trim(part.substr(0, colon)), sub = dnd::trim(part.substr(colon + 1));
            if (className.empty() || sub.empty()) continue;
            std::string source = "PHB";
            for (const auto& [name, src] : classes)
                if (dnd::equalsIgnoreCase(name, className)) source = src;
            subs.push_back({{"class", {{"name", className}, {"source", source}}},
                            {"subclass", {{"name", sub}, {"shortName", sub}, {"source", source}}}});
        }
        if (subs.empty())
            cls.erase("fromSubclass");
        else
            cls["fromSubclass"] = subs;
    }
    if (cls.empty()) j.erase("classes");
    return c;
}

void DrawSpellForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##spellform", ImVec2(0, 0));
    json& j = e.raw;
    const float narrow = ImGui::GetFontSize() * 6;
    bool c = keyText(j, "name", "Name");
    formRow("Level");
    int level = j.value("level", 1);
    ImGui::SetNextItemWidth(narrow);
    if (ImGui::InputInt("##level", &level)) {
        j["level"] = std::clamp(level, 0, 9);
        c = true;
    }
    ImGui::SameLine();
    ImGui::TextColored(palette().textMuted, "%s", j.value("level", 1) == 0 ? "cantrip" : "");
    static const std::vector<std::pair<std::string, std::string>> schools = {
        {"A", "Abjuration"}, {"C", "Conjuration"}, {"D", "Divination"}, {"E", "Enchantment"},
        {"V", "Evocation"},  {"I", "Illusion"},    {"N", "Necromancy"}, {"T", "Transmutation"}};
    c = keyCombo(j, "school", "School", schools) || c;
    c = spellTime(j, narrow) || c;
    c = spellRange(j, narrow) || c;
    c = spellComponents(j) || c;
    c = spellDuration(j, narrow) || c;
    formRow("Ritual");
    bool ritual = j.contains("meta") && j["meta"].is_object() && j["meta"].value("ritual", false);
    if (ImGui::Checkbox("Can be cast as a ritual", &ritual)) {
        c = true;
        if (ritual) {
            j["meta"]["ritual"] = true;
        } else if (j.contains("meta")) {
            j["meta"].erase("ritual");
            if (j["meta"].empty()) j.erase("meta");
        }
    }
    c = keyList(j, "damageInflict", "Damage types", "fire, radiant") || c;
    c = keyList(j, "savingThrow", "Saving throws", "dexterity") || c;
    ui::SectionLabel("Spell lists");
    c = spellLists(e, j) || c;
    c = description(e, j) || c;
    ui::SectionLabel("At higher levels");
    if (ImGui::InputTextMultiline("##higher", &e.higherText, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4))) {
        c = true;
        const json paragraphs = paragraphsOf(e.higherText);
        if (paragraphs.empty())
            j.erase("entriesHigherLevel");
        else
            j["entriesHigherLevel"] =
                json::array({{{"type", "entries"}, {"name", "At Higher Levels"}, {"entries", paragraphs}}});
    }
    ImGui::EndChild();
    if (c) {
        e.text = editorText(j);
        e.formOf = e.text;
    }
}

const char* const kAbilityKeys[] = {"str", "dex", "con", "int", "wis", "cha"};
const char* const kAbilityShort[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};

// A comma list as a text field: strings, or {"name": ...} objects when `named`.
bool namesField(json& obj, const char* key, const char* label, const char* hint, bool named) {
    formRow(label);
    std::string v;
    for (const auto& x : obj.value(key, json::array())) {
        const std::string name = x.is_string() ? x.get<std::string>() : x.is_object() ? x.value("name", "") : "";
        if (!name.empty()) v += (v.empty() ? "" : ", ") + name.substr(0, name.find('|'));
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::InputTextWithHint((std::string("##") + key).c_str(), hint, &v)) return false;
    json list = json::array();
    std::istringstream in(v);
    for (std::string part; std::getline(in, part, ',');) {
        const std::string name = dnd::trim(part);
        if (name.empty()) continue;
        if (named)
            list.push_back({{"name", name}});
        else
            list.push_back(dnd::toLower(name));
    }
    if (list.empty())
        obj.erase(key);
    else
        obj[key] = list;
    return true;
}

// Ability checkboxes, three per row; returns true when one was toggled.
bool abilityChecks(const char* id, bool on[6]) {
    bool c = false;
    const float col = ImGui::GetFontSize() * 5.5f;
    for (int i = 0; i < 6; ++i) {
        if (i == 3)
            formRow("");
        else if (i % 3)
            ImGui::SameLine(ImGui::GetFontSize() * 9 + col * static_cast<float>(i % 3));
        if (ImGui::Checkbox((std::string(kAbilityShort[i]) + "##" + id).c_str(), &on[i])) c = true;
    }
    return c;
}

bool featPrerequisites(json& j) {
    json pre = j.contains("prerequisite") && j["prerequisite"].is_array() && !j["prerequisite"].empty() &&
                       j["prerequisite"][0].is_object()
                   ? j["prerequisite"][0]
                   : json::object();
    bool c = keyInt(pre, "level", "Minimum level");
    // Ability scores: any of the checked ones at the minimum ([{"str": 13}, {"dex": 13}]).
    bool on[6] = {};
    int minimum = 13;
    for (const auto& o : pre.value("ability", json::array()))
        if (o.is_object())
            for (int i = 0; i < 6; ++i)
                if (o.contains(kAbilityKeys[i]) && o[kAbilityKeys[i]].is_number()) {
                    on[i] = true;
                    minimum = o[kAbilityKeys[i]].get<int>();
                }
    formRow("Ability score");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    bool abilityChanged = ImGui::InputInt("##premin", &minimum, 0);
    ImGui::SameLine();
    ImGui::TextColored(palette().textMuted, "or higher in any of:");
    formRow("");
    abilityChanged = abilityChecks("pre", on) || abilityChanged;
    if (abilityChanged) {
        c = true;
        minimum = std::clamp(minimum, 1, 30);
        json list = json::array();
        for (int i = 0; i < 6; ++i)
            if (on[i]) list.push_back({{kAbilityKeys[i], minimum}});
        if (list.empty())
            pre.erase("ability");
        else
            pre["ability"] = list;
    }
    formRow("Spellcasting");
    bool caster = pre.contains("spellcasting2020") || pre.contains("spellcasting");
    if (ImGui::Checkbox("Must be able to cast at least one spell", &caster)) {
        c = true;
        pre.erase("spellcasting");
        if (caster)
            pre["spellcasting2020"] = true;
        else
            pre.erase("spellcasting2020");
    }
    c = namesField(pre, "race", "Species", "Elf, Half-Elf", true) || c;
    c = namesField(pre, "feat", "Other feat", "Alert", false) || c;
    c = keyText(pre, "other", "Other", "Proficiency with martial weapons") || c;
    if (c) {
        if (pre.empty())
            j.erase("prerequisite");
        else
            j["prerequisite"] = json::array({pre});
    }
    return c;
}

bool featAbility(json& j, bool withMax = true) {
    json a = j.contains("ability") && j["ability"].is_array() && !j["ability"].empty() && j["ability"][0].is_object()
                 ? j["ability"][0]
                 : json::object();
    int mode = a.contains("choose") ? 2 : a.empty() ? 0 : 1;
    static const char* const modes[] = {"None", "Fixed increase", "Choose one of"};
    formRow("Ability increase");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    bool c = false;
    if (ImGui::Combo("##asimode", &mode, modes, 3)) {
        c = true;
        const json max = a.value("max", json());
        a = json::object();
        if (mode == 1) a["str"] = 1;
        if (mode == 2) a["choose"] = {{"from", json::array({"str", "dex"})}, {"amount", 1}};
        if (!max.is_null() && mode) a["max"] = max;
    }
    if (mode == 1) {
        const float col = ImGui::GetFontSize() * 7.5f;
        for (int i = 0; i < 6; ++i) {
            if (i % 3 == 0)
                formRow(i ? "" : "Increase by");
            else
                ImGui::SameLine(ImGui::GetFontSize() * 9 + col * static_cast<float>(i % 3));
            int n = a.value(kAbilityKeys[i], 0);
            ImGui::TextUnformatted(kAbilityShort[i]);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.5f);
            if (ImGui::InputInt((std::string("##fix") + kAbilityKeys[i]).c_str(), &n, 0)) {
                c = true;
                if (n > 0)
                    a[kAbilityKeys[i]] = std::min(n, 10);
                else
                    a.erase(kAbilityKeys[i]);
            }
        }
    } else if (mode == 2) {
        json& ch = a["choose"];
        bool on[6] = {};
        for (const auto& k : ch.value("from", json::array()))
            for (int i = 0; i < 6; ++i)
                if (k == kAbilityKeys[i]) on[i] = true;
        formRow("From");
        if (abilityChecks("asi", on)) {
            c = true;
            json from = json::array();
            for (int i = 0; i < 6; ++i)
                if (on[i]) from.push_back(kAbilityKeys[i]);
            ch["from"] = from;
        }
        formRow("Increase by");
        int amount = ch.value("amount", 1);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ImGui::InputInt("##amount", &amount)) {
            c = true;
            ch["amount"] = std::clamp(amount, 1, 10);
        }
    }
    if (mode && withMax) {
        c = keyInt(a, "max", "Up to (max score)") || c;
        if (!a.contains("max")) {
            ImGui::SameLine();
            ImGui::TextColored(palette().textMuted, "(0 = the usual 20)");
        }
    }
    if (c) {
        if (a.empty() || (a.size() == 1 && a.contains("max")))
            j.erase("ability");
        else
            j["ability"] = json::array({a});
    }
    return c;
}

void DrawFeatForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##featform", ImVec2(0, 0));
    json& j = e.raw;
    bool c = keyText(j, "name", "Name");
    static const std::vector<std::pair<std::string, std::string>> categories = {
        {"O", "Origin"}, {"G", "General"}, {"FS", "Fighting Style"}, {"EB", "Epic Boon"}, {"", "Other"}};
    c = keyCombo(j, "category", "Category", categories) || c;
    formRow("Repeatable");
    bool repeatable = j.value("repeatable", false);
    if (ImGui::Checkbox("Can be taken more than once", &repeatable)) {
        c = true;
        if (repeatable)
            j["repeatable"] = true;
        else
            j.erase("repeatable");
    }
    ui::SectionLabel("Prerequisites");
    c = featPrerequisites(j) || c;
    ui::SectionLabel("Ability score increase");
    c = featAbility(j) || c;
    c = description(e, j) || c;
    ImGui::EndChild();
    if (c) {
        e.text = editorText(j);
        e.formOf = e.text;
    }
}

// A text field whose text is kept while typing ("2, 3," stays as typed) and starts from the JSON.
std::string& cachedText(Editor& e, const std::string& key, const std::string& initial) {
    auto it = e.texts.find(key);
    if (it == e.texts.end()) it = e.texts.emplace(key, initial).first;
    return it->second;
}

// "1, 2, 3" <-> [1, 2, 3].
std::string numbersText(const json& list) {
    std::string out;
    for (const auto& n : list.is_array() ? list : json::array())
        if (n.is_number_integer()) out += (out.empty() ? "" : ", ") + n.dump();
    return out;
}
json numbersOf(const std::string& text) {
    json out = json::array();
    std::istringstream in(text);
    for (std::string part; std::getline(in, part, ',');)
        if (!dnd::trim(part).empty()) out.push_back(std::atoi(dnd::trim(part).c_str()));
    return out;
}

// A number list field ("one number per level, 1 to 20").
bool numbersField(Editor& e, json& obj, const char* key, const char* label, const char* hint) {
    formRow(label);
    std::string& v = cachedText(e, key, numbersText(obj.value(key, json::array())));
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::InputTextWithHint((std::string("##") + key).c_str(), hint, &v)) return false;
    const json list = numbersOf(v);
    if (list.empty())
        obj.erase(key);
    else
        obj[key] = list;
    return true;
}

bool casterFields(json& j, bool subclass) {
    static const std::vector<std::pair<std::string, std::string>> classKinds = {
        {"", "None"},
        {"full", "Full caster (like a wizard)"},
        {"1/2", "Half caster (like a paladin)"},
        {"1/3", "Third caster (like an eldritch knight)"},
        {"pact", "Pact magic (like a warlock)"}};
    bool c = keyCombo(j, "casterProgression", subclass ? "Grants spellcasting" : "Spellcasting", classKinds);
    if (!j.contains("casterProgression")) {
        if (c) j.erase("spellcastingAbility");
        return c;
    }
    static const std::vector<std::pair<std::string, std::string>> abilities = {
        {"int", "Intelligence"}, {"wis", "Wisdom"},    {"cha", "Charisma"},
        {"str", "Strength"},     {"dex", "Dexterity"}, {"con", "Constitution"}};
    if (!j.contains("spellcastingAbility")) j["spellcastingAbility"] = "int";
    return keyCombo(j, "spellcastingAbility", "Spellcasting ability", abilities) || c;
}

// A feature's limited uses: {"name", "uses": 2 | "pb" | "wis" | {"3": 2, "6": 3}, "rest": "short" | "long"}.
bool featureResource(Editor& e, json& f, int i) {
    formRow("Limited uses");
    bool on = f.contains("dndToolboxResource") && f["dndToolboxResource"].is_object();
    bool c = false;
    if (ImGui::Checkbox("Has a number of uses", &on)) {
        c = true;
        if (on)
            f["dndToolboxResource"] = {{"name", f.value("name", "Uses")}, {"uses", {{"1", 2}}}, {"rest", "long"}};
        else
            f.erase("dndToolboxResource");
    }
    if (!on) return c;
    json& r = f["dndToolboxResource"];
    c = keyText(r, "name", "Shown as", "Ember Points") || c;
    static const char* const kinds[] = {"By level",           "Proficiency bonus",     "Strength modifier",
                                        "Dexterity modifier", "Constitution modifier", "Intelligence modifier",
                                        "Wisdom modifier",    "Charisma modifier"};
    const json uses = r.value("uses", json());
    int kind = 0;
    if (uses == "pb") kind = 1;
    for (int a = 0; a < 6; ++a)
        if (uses == kAbilityKeys[a]) kind = 2 + a;
    formRow("Uses");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    if (ImGui::Combo("##useskind", &kind, kinds, 8)) {
        c = true;
        r["uses"] = kind == 0 ? json{{"1", 2}} : kind == 1 ? json("pb") : json(kAbilityKeys[kind - 2]);
        e.texts.erase("uses" + std::to_string(i));
    }
    if (kind == 0) {
        std::string initial;
        if (uses.is_object()) {
            std::vector<std::pair<int, std::string>> steps; // by level, not as text ("11" < "3")
            for (auto it = uses.begin(); it != uses.end(); ++it)
                steps.emplace_back(std::atoi(it.key().c_str()), it.value().dump());
            std::sort(steps.begin(), steps.end());
            for (const auto& [level, n] : steps)
                initial += (initial.empty() ? "" : ", ") + std::to_string(level) + ":" + n;
        } else if (uses.is_number_integer())
            initial = "1:" + uses.dump();
        formRow("");
        std::string& v = cachedText(e, "uses" + std::to_string(i), initial);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##usessteps", "level:uses, e.g. 3:2, 6:3, 11:4", &v)) {
            c = true;
            json steps = json::object();
            std::istringstream in(v);
            for (std::string part; std::getline(in, part, ',');) {
                const auto colon = part.find(':');
                if (colon == std::string::npos) continue;
                const int level = std::atoi(dnd::trim(part.substr(0, colon)).c_str());
                const int n = std::atoi(dnd::trim(part.substr(colon + 1)).c_str());
                if (level >= 1 && level <= 20 && n >= 0) steps[std::to_string(level)] = n;
            }
            r["uses"] = steps;
        }
    }
    static const std::vector<std::pair<std::string, std::string>> rests = {{"short", "Short or long rest"},
                                                                           {"long", "Long rest"}};
    return keyCombo(r, "rest", "Regained on a", rests) || c;
}

// The class or subclass features, each folded under "Level 3: Name". Sets `structural` when one
// was added or removed (the cached texts start over).
bool featureList(Editor& e, json& j, bool forClass, bool& structural) {
    ui::SectionLabel("Features");
    json& list = j["dndToolboxFeatures"];
    if (!list.is_array()) list = json::array();
    bool c = false;
    int removeAt = -1;
    for (std::size_t i = 0; i < list.size(); ++i) {
        json& f = list[i];
        if (!f.is_object()) continue;
        ImGui::PushID(static_cast<int>(i));
        const std::string header = "Level " + std::to_string(f.value("level", 1)) + ": " + f.value("name", "?") +
                                   (f.value("gainSubclassFeature", false) ? "  (subclass)" : "") +
                                   (f.contains("dndToolboxResource") ? "  " ICON_FA_BATTERY_HALF : "") + "###feature";
        if (ImGui::CollapsingHeader(header.c_str())) {
            formRow("Level");
            int level = f.value("level", 1);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            if (ImGui::InputInt("##level", &level)) {
                f["level"] = std::clamp(level, 1, 20);
                c = true;
            }
            c = keyText(f, "name", "Name") || c;
            if (forClass) {
                formRow("Subclass");
                bool gain = f.value("gainSubclassFeature", false);
                if (ImGui::Checkbox("The subclass is chosen here", &gain)) {
                    c = true;
                    if (gain)
                        f["gainSubclassFeature"] = true;
                    else
                        f.erase("gainSubclassFeature");
                }
            }
            bool plain = true;
            std::string initial;
            for (const auto& p : f.value("entries", json::array())) {
                if (!p.is_string())
                    plain = false;
                else
                    initial += (initial.empty() ? "" : "\n\n") + p.get<std::string>();
            }
            if (plain) {
                const std::string key = "feature" + std::to_string(i);
                std::string& text = cachedText(e, key, initial);
                int& cursor = e.cursors[key];
                const std::string before = text;
                DrawTagHelpers(text, cursor);
                const bool typed =
                    ImGui::InputTextMultiline("##text", &text, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 6),
                                              ImGuiInputTextFlags_CallbackAlways, trackCursor, &cursor);
                if (typed || text != before) {
                    c = true;
                    json paragraphs = paragraphsOf(text);
                    if (paragraphs.empty()) paragraphs.push_back("");
                    f["entries"] = paragraphs;
                }
            } else {
                ImGui::TextColored(palette().textMuted,
                                   "This feature has lists or tables: edit its text in the JSON tab.");
            }
            c = featureResource(e, f, static_cast<int>(i)) || c;
            if (ImGui::SmallButton(ICON_FA_TRASH "  Remove this feature")) removeAt = static_cast<int>(i);
            ImGui::Spacing();
        }
        ImGui::PopID();
    }
    if (removeAt >= 0) {
        list.erase(static_cast<std::size_t>(removeAt));
        structural = c = true;
    }
    if (ImGui::Button(ICON_FA_PLUS "  Add a feature")) {
        const int level = list.empty() ? (forClass ? 1 : 3) : list.back().value("level", 1);
        list.push_back({{"level", level}, {"name", "New feature"}, {"entries", {"Describe it here."}}});
        structural = c = true;
    }
    return c;
}

void finishForm(Editor& e, const json& j, bool changed, bool structural) {
    if (!changed) return;
    e.text = editorText(j);
    e.formOf = structural ? "" : e.text; // after an add or remove the cached texts start over
}

void DrawSubclassForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##subclassform", ImVec2(0, 0));
    json& j = e.raw;
    bool structural = false;
    bool c = keyText(j, "name", "Name");
    c = keyText(j, "shortName", "Short name", "the name without \"Domain\", \"College of\"...") || c;
    // The class: any loaded one or one of the world's own.
    std::vector<std::pair<std::string, std::string>> classes;
    if (const dnd::ReferenceData* data = LoadedReference())
        for (const auto& r : data->entries)
            if (r.kind == dnd::RefKind::Class && r.subtitle == "Class" && r.source.rfind("UA", 0) != 0)
                classes.emplace_back(r.name, r.source);
    for (const auto& own : brew().file.entries("class"))
        classes.emplace_back(own.value("name", ""), brew().file.sourceId());
    std::sort(classes.begin(), classes.end());
    classes.erase(std::unique(classes.begin(), classes.end()), classes.end());
    formRow("Class");
    const std::string shown = j.value("className", "") + " (" + j.value("classSource", "") + ")";
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo("##class", shown.c_str())) {
        for (const auto& [name, source] : classes)
            if (ImGui::Selectable(std::string(name).append(" (").append(source).append(")").c_str(),
                                  name == j.value("className", "") && source == j.value("classSource", ""))) {
                j["className"] = name;
                j["classSource"] = source;
                c = true;
            }
        ImGui::EndCombo();
    }
    c = casterFields(j, true) || c;
    c = featureList(e, j, false, structural) || c;
    ImGui::EndChild();
    finishForm(e, j, c, structural);
}

void DrawClassForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##classform", ImVec2(0, 0));
    json& j = e.raw;
    bool structural = false;
    bool c = keyText(j, "name", "Name");
    formRow("Hit die");
    static const int dice[] = {6, 8, 10, 12};
    int faces = j.value("hd", json::object()).value("faces", 8);
    for (const int d : dice) {
        if (ImGui::RadioButton(("d" + std::to_string(d)).c_str(), faces == d)) {
            j["hd"] = {{"number", 1}, {"faces", d}};
            c = true;
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    // Saving throws.
    bool saves[6] = {};
    for (const auto& s : j.value("proficiency", json::array()))
        for (int a = 0; a < 6; ++a)
            if (s == kAbilityKeys[a]) saves[a] = true;
    formRow("Saving throws");
    if (abilityChecks("saves", saves)) {
        c = true;
        json list = json::array();
        for (int a = 0; a < 6; ++a)
            if (saves[a]) list.push_back(kAbilityKeys[a]);
        j["proficiency"] = list;
    }
    ui::SectionLabel("Proficiencies");
    json& start = j["startingProficiencies"];
    if (!start.is_object()) start = json::object();
    const auto flags = [&](const char* key, const char* label,
                           std::initializer_list<std::pair<const char*, const char*>> opts) {
        formRow(label);
        json list = start.value(key, json::array());
        bool first = true;
        for (const auto& [code, name] : opts) {
            if (!first) ImGui::SameLine();
            first = false;
            bool on = std::find(list.begin(), list.end(), json(code)) != list.end();
            if (ImGui::Checkbox(name, &on)) {
                c = true;
                json next = json::array();
                for (const auto& x : list)
                    if (x != code) next.push_back(x);
                if (on) next.push_back(code);
                list = next;
                if (list.empty())
                    start.erase(key);
                else
                    start[key] = list;
            }
        }
    };
    flags("armor", "Armor", {{"light", "Light"}, {"medium", "Medium"}, {"heavy", "Heavy"}, {"shield", "Shields"}});
    flags("weapons", "Weapons", {{"simple", "Simple"}, {"martial", "Martial"}});
    // Skills: choose N from the checked ones.
    static const char* const skills[] = {
        "acrobatics",  "animal handling", "arcana",        "athletics",       "deception", "history",
        "insight",     "intimidation",    "investigation", "medicine",        "nature",    "perception",
        "performance", "persuasion",      "religion",      "sleight of hand", "stealth",   "survival"};
    json choose = json::object();
    for (const auto& s : start.value("skills", json::array()))
        if (s.is_object() && s.contains("choose") && s["choose"].is_object()) choose = s["choose"];
    formRow("Skills: choose");
    int count = choose.value("count", 2);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    bool skillsChanged = ImGui::InputInt("##skillcount", &count);
    ImGui::SameLine();
    ImGui::TextColored(palette().textMuted, "from:");
    json from = choose.value("from", json::array());
    const float col = ImGui::GetFontSize() * 8.5f;
    const int cols = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 9) / col));
    for (int s = 0; s < 18; ++s) {
        if (s % cols == 0)
            formRow("");
        else
            ImGui::SameLine(ImGui::GetFontSize() * 9 + col * static_cast<float>(s % cols));
        bool on = std::find(from.begin(), from.end(), json(skills[s])) != from.end();
        std::string label = skills[s];
        label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
        if (ImGui::Checkbox(label.c_str(), &on)) {
            skillsChanged = true;
            json next = json::array();
            for (const auto& x : from)
                if (x != skills[s]) next.push_back(x);
            if (on) next.push_back(skills[s]);
            from = next;
        }
    }
    if (skillsChanged) {
        c = true;
        if (from.empty())
            start.erase("skills");
        else
            start["skills"] = json::array({{{"choose", {{"from", from}, {"count", std::clamp(count, 1, 18)}}}}});
    }
    formRow("Tools");
    std::string& tools = cachedText(e, "tools", [&start] {
        std::string out;
        for (const auto& x : start.value("tools", json::array()))
            if (x.is_string()) out += (out.empty() ? "" : ", ") + x.get<std::string>();
        return out;
    }());
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##tools", "Thieves' Tools, one musical instrument", &tools)) {
        c = true;
        json list = json::array();
        std::istringstream in(tools);
        for (std::string part; std::getline(in, part, ',');)
            if (!dnd::trim(part).empty()) list.push_back(dnd::trim(part));
        if (list.empty())
            start.erase("tools");
        else
            start["tools"] = list;
    }
    if (start.empty()) j.erase("startingProficiencies");
    formRow("Starting gear");
    std::string& gear = cachedText(e, "gear", [&j] {
        std::string out;
        const json eq = j.value("startingEquipment", json::object());
        for (const auto& p : eq.is_object() ? eq.value("entries", json::array()) : json::array())
            if (p.is_string()) out += (out.empty() ? "" : "\n\n") + p.get<std::string>();
        return out;
    }());
    if (ImGui::InputTextMultiline("##gear", &gear, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3))) {
        c = true;
        const json paragraphs = paragraphsOf(gear);
        if (paragraphs.empty())
            j.erase("startingEquipment");
        else
            j["startingEquipment"] = {{"entries", paragraphs}};
    }
    ui::SectionLabel("Progression");
    c = keyText(j, "subclassTitle", "Subclass title", "Path, Oath, Circle...") || c;
    // Ability Score Improvement features at these levels (level up offers the ASI or a feat there).
    json& features = j["dndToolboxFeatures"];
    if (!features.is_array()) features = json::array();
    std::string asiInitial;
    for (const auto& f : features)
        if (f.is_object() && f.value("name", "") == "Ability Score Improvement")
            asiInitial += (asiInitial.empty() ? "" : ", ") + std::to_string(f.value("level", 4));
    formRow("Ability score improvements");
    std::string& asi = cachedText(e, "asi", asiInitial);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##asi", "4, 8, 12, 16, 19", &asi)) {
        c = true;
        json kept = json::array();
        for (const auto& f : features)
            if (!(f.is_object() && f.value("name", "") == "Ability Score Improvement")) kept.push_back(f);
        for (const auto& level : numbersOf(asi))
            if (level.get<int>() >= 1 && level.get<int>() <= 20)
                kept.push_back({{"level", level},
                                {"name", "Ability Score Improvement"},
                                {"entries",
                                 {"Increase one ability score by 2, or two ability scores by 1 each, or take a feat "
                                  "you qualify for. You can't increase a score above 20 this way."}}});
        features = kept;
        structural = true;
    }
    ui::SectionLabel("Spellcasting");
    c = casterFields(j, false) || c;
    if (j.contains("casterProgression")) {
        c = numbersField(e, j, "cantripProgression", "Cantrips known", "by level: 2, 2, 2, 3, 3, ...") || c;
        static const char* const ways[] = {"Prepares: level + modifier", "Prepares: half level + modifier",
                                           "Prepares: a number by level", "Knows: a number by level"};
        int way = j.contains("spellsKnownProgression")                                        ? 3
                  : j.contains("preparedSpellsProgression")                                   ? 2
                  : j.value("preparedSpells", std::string()).find("/ 2") != std::string::npos ? 1
                                                                                              : 0;
        formRow("Spells");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const std::string ability = j.value("spellcastingAbility", "int");
        if (ImGui::Combo("##spellway", &way, ways, 4)) {
            c = true;
            j.erase("preparedSpells");
            j.erase("preparedSpellsProgression");
            j.erase("spellsKnownProgression");
            if (way == 2) j["preparedSpellsProgression"] = json::array({2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
            if (way == 3) j["spellsKnownProgression"] = json::array({2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
            e.texts.erase("preparedSpellsProgression");
            e.texts.erase("spellsKnownProgression");
        }
        if (way < 2) {
            const std::string formula =
                std::string(way == 1 ? "<$level$> / 2" : "<$level$>") + " + <$" + ability + "_mod$>";
            if (j.value("preparedSpells", std::string()) != formula) {
                j["preparedSpells"] = formula; // follows the ability
                c = true;
            }
        } else if (way == 2) {
            c = numbersField(e, j, "preparedSpellsProgression", "Prepared", "by level: 4, 5, 6, 7, ...") || c;
        } else {
            c = numbersField(e, j, "spellsKnownProgression", "Known", "by level: 2, 3, 4, 5, ...") || c;
        }
    } else if (c) {
        for (const char* key :
             {"cantripProgression", "preparedSpells", "preparedSpellsProgression", "spellsKnownProgression"})
            j.erase(key);
    }
    c = featureList(e, j, true, structural) || c;
    ImGui::EndChild();
    finishForm(e, j, c || structural, structural);
}

// ---- Species and backgrounds: description paragraphs plus named sections ---------------------------

bool isSection(const json& x) {
    if (!x.is_object() || x.value("type", "") != "entries" || !x.contains("name")) return false;
    for (const auto& p : x.value("entries", json::array()))
        if (!p.is_string()) return false;
    return true;
}

std::string sectionText(const json& x) {
    std::string out;
    for (const auto& p : x.value("entries", json::array()))
        if (p.is_string()) out += (out.empty() ? "" : "\n\n") + p.get<std::string>();
    return out;
}

json section(const std::string& name, const std::string& text) {
    json paragraphs = paragraphsOf(text);
    if (paragraphs.empty()) paragraphs.push_back("");
    return {{"type", "entries"}, {"name", name}, {"entries", paragraphs}};
}

// A multiline text with the tag buttons; true when it changed.
bool tagText(Editor& e, const std::string& key, const std::string& initial, float lines) {
    std::string& text = cachedText(e, key, initial);
    int& cursor = e.cursors[key];
    const std::string before = text;
    DrawTagHelpers(text, cursor);
    const bool typed =
        ImGui::InputTextMultiline(("##" + key).c_str(), &text, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * lines),
                                  ImGuiInputTextFlags_CallbackAlways, trackCursor, &cursor);
    return typed || text != before;
}

// The entries as a description (the plain paragraphs) and named sections ("Darkvision", "Fey
// Ancestry"); sections `skip` names are left to other fields, and lists or tables stay as they are.
bool entriesParts(Editor& e, json& obj, const std::string& prefix, const char* sectionWord, bool& structural,
                  const std::function<bool(const std::string&)>& skip = nullptr) {
    json paragraphs = json::array(), sections = json::array(), others = json::array();
    int unedited = 0; // lists and tables no field edits
    for (const auto& x : obj.value("entries", json::array())) {
        const bool skipped = x.is_object() && skip && skip(x.value("name", ""));
        if (x.is_string())
            paragraphs.push_back(x);
        else if (isSection(x) && !skipped)
            sections.push_back(x);
        else {
            others.push_back(x);
            unedited += skipped ? 0 : 1;
        }
    }
    bool c = false;
    ui::SectionLabel("Description");
    std::string initial;
    for (const auto& p : paragraphs) initial += (initial.empty() ? "" : "\n\n") + p.get<std::string>();
    if (tagText(e, prefix + "desc", initial, 4)) {
        paragraphs = paragraphsOf(e.texts[prefix + "desc"]);
        c = true;
    }
    ui::SectionLabel((std::string(sectionWord) + "s").c_str());
    int removeAt = -1;
    for (std::size_t i = 0; i < sections.size(); ++i) {
        json& s = sections[i];
        ImGui::PushID((prefix + std::to_string(i)).c_str());
        const std::string header = s.value("name", "?") + "###section";
        if (ImGui::CollapsingHeader(header.c_str())) {
            c = keyText(s, "name", "Name") || c;
            if (tagText(e, prefix + "section" + std::to_string(i), sectionText(s), 4)) {
                s = section(s.value("name", ""), e.texts[prefix + "section" + std::to_string(i)]);
                c = true;
            }
            if (ImGui::SmallButton(ICON_FA_TRASH "  Remove")) removeAt = static_cast<int>(i);
            ImGui::Spacing();
        }
        ImGui::PopID();
    }
    if (removeAt >= 0) {
        sections.erase(static_cast<std::size_t>(removeAt));
        structural = c = true;
    }
    if (ImGui::Button((ICON_FA_PLUS "  Add a " + dnd::toLower(sectionWord) + "##" + prefix).c_str())) {
        sections.push_back(section("New " + dnd::toLower(sectionWord), "Describe it here."));
        structural = c = true;
    }
    if (unedited > 0)
        ImGui::TextColored(palette().textMuted, "%d more part%s (lists or tables) kept as they are: see the JSON tab.",
                           unedited, unedited == 1 ? "" : "s");
    if (c) {
        for (const auto& s : sections) paragraphs.push_back(s);
        for (const auto& o : others) paragraphs.push_back(o);
        obj["entries"] = paragraphs; // the paragraphs, then the sections, then the rest
    }
    return c;
}

// [{"common": true, "elvish": true, "anyStandard": 1}] as "Common, Elvish" plus a count.
bool languagesField(Editor& e, json& obj, const std::string& prefix) {
    json lang = obj.contains("languageProficiencies") && obj["languageProficiencies"].is_array() &&
                        !obj["languageProficiencies"].empty() && obj["languageProficiencies"][0].is_object()
                    ? obj["languageProficiencies"][0]
                    : json::object();
    std::string initial;
    for (auto it = lang.begin(); it != lang.end(); ++it)
        if (it.value() == true) {
            std::string n = it.key();
            n[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(n[0])));
            initial += (initial.empty() ? "" : ", ") + n;
        }
    formRow("Languages");
    std::string& v = cachedText(e, prefix + "lang", initial);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 6);
    bool c = ImGui::InputTextWithHint("##lang", "Common, Elvish", &v);
    ImGui::SameLine();
    ImGui::TextColored(palette().textMuted, "+ any");
    ImGui::SameLine();
    int any = lang.value("anyStandard", 0);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 2.5f);
    c = ImGui::InputInt("##any", &any, 0) || c;
    if (!c) return false;
    json next = json::object();
    std::istringstream in(v);
    for (std::string part; std::getline(in, part, ',');)
        if (!dnd::trim(part).empty()) next[dnd::toLower(dnd::trim(part))] = true;
    if (any > 0) next["anyStandard"] = std::min(any, 5);
    if (next.empty())
        obj.erase("languageProficiencies");
    else
        obj["languageProficiencies"] = json::array({next});
    return true;
}

// [{"insight": true, "religion": true}] as "Insight, Religion".
bool flagsField(Editor& e, json& obj, const char* key, const char* label, const char* hint) {
    const json first = obj.contains(key) && obj[key].is_array() && !obj[key].empty() && obj[key][0].is_object()
                           ? obj[key][0]
                           : json::object();
    std::string initial;
    for (auto it = first.begin(); it != first.end(); ++it)
        if (it.value() == true) initial += (initial.empty() ? "" : ", ") + it.key();
    formRow(label);
    std::string& v = cachedText(e, key, initial);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (!ImGui::InputTextWithHint((std::string("##") + key).c_str(), hint, &v)) return false;
    json next = json::object();
    std::istringstream in(v);
    for (std::string part; std::getline(in, part, ',');)
        if (!dnd::trim(part).empty()) next[dnd::toLower(dnd::trim(part))] = true;
    if (next.empty())
        obj.erase(key);
    else
        obj[key] = json::array({next});
    return true;
}

bool speedFields(json& j) {
    json s = j.value("speed", json(30));
    if (s.is_number()) s = {{"walk", s}};
    if (!s.is_object()) s = {{"walk", 30}};
    bool c = false;
    static const char* const kinds[][2] = {{"walk", "Walk"}, {"fly", "Fly"}, {"swim", "Swim"}, {"climb", "Climb"}};
    formRow("Speed");
    for (int i = 0; i < 4; ++i) {
        if (i == 2) formRow("");
        if (i % 2) ImGui::SameLine(ImGui::GetFontSize() * 17);
        ImGui::TextColored(palette().textMuted, "%s", kinds[i][1]);
        ImGui::SameLine(ImGui::GetFontSize() * (i % 2 ? 20.5f : 12.5f));
        int v = s.contains(kinds[i][0]) && s[kinds[i][0]].is_number() ? s[kinds[i][0]].get<int>() : 0;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.5f);
        if (ImGui::InputInt((std::string("##speed") + kinds[i][0]).c_str(), &v, 0)) {
            c = true;
            if (v > 0)
                s[kinds[i][0]] = v;
            else
                s.erase(kinds[i][0]);
        }
    }
    if (c) j["speed"] = s.size() == 1 && s.contains("walk") ? s["walk"] : s;
    return c;
}

void DrawSpeciesForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##speciesform", ImVec2(0, 0));
    json& j = e.raw;
    bool structural = false;
    bool c = keyText(j, "name", "Name");
    c = namesField(j, "creatureTypes", "Creature type", "humanoid", false) || c;
    formRow("Size");
    static const char* const sizes[][2] = {{"T", "Tiny"}, {"S", "Small"}, {"M", "Medium"}, {"L", "Large"}};
    json size = j.value("size", json::array());
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        bool on = std::find(size.begin(), size.end(), json(sizes[i][0])) != size.end();
        if (ImGui::Checkbox(sizes[i][1], &on)) {
            c = true;
            json next = json::array();
            for (const auto& [code, name] : sizes) {
                const bool keep = std::string(code) == sizes[i][0]
                                      ? on
                                      : std::find(size.begin(), size.end(), json(code)) != size.end();
                if (keep) next.push_back(code);
            }
            j["size"] = next;
        }
    }
    c = speedFields(j) || c;
    c = keyInt(j, "darkvision", "Darkvision (ft.)") || c;
    c = languagesField(e, j, "") || c;
    c = keyList(j, "resist", "Resistances", "fire, poison") || c;
    ui::SectionLabel("Ability score bonuses (2014 style)");
    c = featAbility(j, false) || c;
    c = entriesParts(e, j, "", "Trait", structural) || c;
    // Subraces or lineages.
    ui::SectionLabel("Subraces and lineages");
    json& subs = j["dndToolboxSubraces"];
    if (!subs.is_array()) subs = json::array();
    int removeAt = -1;
    for (std::size_t i = 0; i < subs.size(); ++i) {
        json& s = subs[i];
        if (!s.is_object()) continue;
        ImGui::PushID(static_cast<int>(1000 + i));
        const std::string header = j.value("name", "") + " (" + s.value("name", "?") + ")###sub";
        if (ImGui::CollapsingHeader(header.c_str())) {
            ImGui::Indent();
            c = keyText(s, "name", "Name") || c;
            c = keyInt(s, "darkvision", "Darkvision (ft.)") || c;
            c = featAbility(s, false) || c;
            c = entriesParts(e, s, "sub" + std::to_string(i), "Trait", structural) || c;
            if (ImGui::SmallButton(ICON_FA_TRASH "  Remove this subrace")) removeAt = static_cast<int>(i);
            ImGui::Unindent();
            ImGui::Spacing();
        }
        ImGui::PopID();
    }
    if (removeAt >= 0) {
        subs.erase(static_cast<std::size_t>(removeAt));
        structural = c = true;
    }
    if (ImGui::Button(ICON_FA_PLUS "  Add a subrace or lineage")) {
        subs.push_back(
            {{"name", "New lineage"}, {"entries", json::array({section("New trait", "Describe it here.")})}});
        structural = c = true;
    }
    ImGui::EndChild();
    finishForm(e, j, c, structural);
}

// The 2014 personality tables, one line per entry.
const char* const kPersonality[][2] = {
    {"Personality Trait", "Personality traits"}, {"Ideal", "Ideals"}, {"Bond", "Bonds"}, {"Flaw", "Flaws"}};

bool personalityTables(Editor& e, json& j) {
    json& entries = j["entries"];
    if (!entries.is_array()) entries = json::array();
    int at = -1;
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (entries[i].is_object() && entries[i].value("name", "") == "Suggested Characteristics")
            at = static_cast<int>(i);
    std::string initial[4];
    if (at >= 0)
        for (const auto& t : entries[static_cast<std::size_t>(at)].value("entries", json::array())) {
            if (!t.is_object() || t.value("type", "") != "table") continue;
            const json labels = t.value("colLabels", json::array());
            const std::string label = labels.size() > 1 && labels[1].is_string() ? labels[1].get<std::string>() : "";
            for (int k = 0; k < 4; ++k)
                if (label == kPersonality[k][0])
                    for (const auto& row : t.value("rows", json::array()))
                        if (row.is_array() && row.size() > 1 && row[1].is_string())
                            initial[k] += (initial[k].empty() ? "" : "\n") + row[1].get<std::string>();
        }
    bool c = false;
    for (int k = 0; k < 4; ++k) {
        formRow(kPersonality[k][1]);
        std::string& v = cachedText(e, std::string("personality") + std::to_string(k), initial[k]);
        if (ImGui::InputTextMultiline((std::string("##personality") + std::to_string(k)).c_str(), &v,
                                      ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4)))
            c = true;
    }
    if (!c) return false;
    json tables = json::array();
    for (int k = 0; k < 4; ++k) {
        json rows = json::array();
        std::istringstream in(e.texts[std::string("personality") + std::to_string(k)]);
        for (std::string line; std::getline(in, line);)
            if (!dnd::trim(line).empty()) rows.push_back({std::to_string(rows.size() + 1), dnd::trim(line)});
        if (rows.empty()) continue;
        tables.push_back({{"type", "table"},
                          {"colLabels", {"d" + std::to_string(rows.size()), kPersonality[k][0]}},
                          {"colStyles", {"col-1 text-center", "col-11"}},
                          {"rows", rows}});
    }
    if (at >= 0) entries.erase(static_cast<std::size_t>(at));
    if (!tables.empty())
        entries.push_back({{"type", "entries"}, {"name", "Suggested Characteristics"}, {"entries", tables}});
    return true;
}

// A named section kept in the entries by its own field ("Equipment", "Feature: Shelter of the Faithful").
bool namedSection(Editor& e, json& j, const std::string& prefixName, const char* label, bool named) {
    json& entries = j["entries"];
    if (!entries.is_array()) entries = json::array();
    int at = -1;
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (isSection(entries[i]) && entries[i].value("name", "").rfind(prefixName, 0) == 0) at = static_cast<int>(i);
    const json old = at >= 0 ? entries[static_cast<std::size_t>(at)] : json();
    bool c = false;
    std::string title = old.is_null() ? "" : old.value("name", "").substr(prefixName.size());
    if (named) {
        formRow((std::string(label) + " name").c_str());
        std::string& v = cachedText(e, prefixName + "name", title);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint(("##" + prefixName + "name").c_str(), "Shelter of the Faithful", &v)) c = true;
        title = v;
    }
    formRow(label);
    std::string& text = cachedText(e, prefixName + "text", old.is_null() ? "" : sectionText(old));
    if (ImGui::InputTextMultiline(("##" + prefixName + "text").c_str(), &text,
                                  ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3)))
        c = true;
    if (!c) return false;
    if (at >= 0) entries.erase(static_cast<std::size_t>(at));
    if (!dnd::trim(text).empty() || (named && !dnd::trim(title).empty()))
        entries.push_back(section(prefixName + dnd::trim(title), text));
    return true;
}

void DrawBackgroundForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##backgroundform", ImVec2(0, 0));
    json& j = e.raw;
    bool structural = false;
    bool c = keyText(j, "name", "Name");
    ui::SectionLabel("2024 rules");
    // Ability scores: +2/+1 or +1/+1/+1 among the checked three.
    bool on[6] = {};
    for (const auto& a : j.value("ability", json::array()))
        if (a.is_object() && a.contains("choose") && a["choose"].is_object() && a["choose"].contains("weighted"))
            for (const auto& k : a["choose"]["weighted"].value("from", json::array()))
                for (int i = 0; i < 6; ++i)
                    if (k == kAbilityKeys[i]) on[i] = true;
    formRow("Ability scores");
    if (abilityChecks("bgability", on)) {
        c = true;
        json from = json::array();
        for (int i = 0; i < 6; ++i)
            if (on[i]) from.push_back(kAbilityKeys[i]);
        if (from.empty())
            j.erase("ability");
        else
            j["ability"] = json::array({{{"choose", {{"weighted", {{"from", from}, {"weights", {2, 1}}}}}}},
                                        {{"choose", {{"weighted", {{"from", from}, {"weights", {1, 1, 1}}}}}}}});
    }
    // Origin feat: [{"alert|xphb": true}].
    std::string feat;
    for (const auto& f : j.value("feats", json::array()))
        if (f.is_object())
            for (auto it = f.begin(); it != f.end(); ++it) {
                feat = it.key().substr(0, it.key().find('|'));
                if (!feat.empty()) feat[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(feat[0])));
            }
    formRow("Origin feat");
    std::string& featText = cachedText(e, "feat", feat);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##feat", "Alert", &featText)) {
        c = true;
        const std::string name = dnd::trim(featText);
        std::string source;
        if (const dnd::ReferenceData* data = LoadedReference())
            for (const auto& r : data->entries)
                if (r.kind == dnd::RefKind::Feat && dnd::equalsIgnoreCase(r.name, name) &&
                    (source.empty() || r.source == "XPHB"))
                    source = r.source;
        if (name.empty())
            j.erase("feats");
        else
            j["feats"] =
                json::array({{{dnd::toLower(name) + (source.empty() ? "" : "|" + dnd::toLower(source)), true}}});
    }
    c = flagsField(e, j, "skillProficiencies", "Skills", "insight, religion") || c;
    c = flagsField(e, j, "toolProficiencies", "Tools", "calligrapher's supplies") || c;
    c = namedSection(e, j, "Equipment", "Equipment", false) || c;
    ui::SectionLabel("2014 extras");
    c = languagesField(e, j, "bg") || c;
    c = namedSection(e, j, "Feature: ", "Feature", true) || c;
    c = personalityTables(e, j) || c;
    c = entriesParts(e, j, "", "Section", structural,
                     [](const std::string& name) {
                         return name == "Equipment" || name.rfind("Feature: ", 0) == 0 ||
                                name == "Suggested Characteristics";
                     }) ||
        c;
    ImGui::EndChild();
    finishForm(e, j, c, structural);
}

void DrawVariantForm(Editor& e) {
    syncRaw(e);
    if (!e.formOk) {
        ImGui::TextColored(palette().warning, "The form can't read this JSON yet: fix it in the JSON tab.");
        return;
    }
    ImGui::BeginChild("##variantform", ImVec2(0, 0));
    json& j = e.raw;
    if (!j.contains("inherits") || !j["inherits"].is_object()) j["inherits"] = json::object();
    json& in = j["inherits"];
    bool c = keyText(j, "name", "Name", "Flametongue");
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(palette().textMuted, "Becomes one item per base item it applies to, named prefix + base item + "
                                            "suffix (\"Longsword of Ash\").");
    ImGui::PopTextWrapPos();
    formRow("Applies to");
    static const char* const groups[][2] = {{"weapon", "Any weapon"},  {"sword", "Swords"},
                                            {"axe", "Axes"},           {"bow", "Bows"},
                                            {"crossbow", "Crossbows"}, {"armor", "Any armor"}};
    json req = j.value("requires", json::array());
    for (int i = 0; i < 6; ++i) {
        const json want = {{groups[i][0], true}};
        bool on = std::find(req.begin(), req.end(), want) != req.end();
        if (i % 3)
            ImGui::SameLine();
        else if (i)
            ImGui::SetCursorPosX(ImGui::GetFontSize() * 9 + ImGui::GetStyle().WindowPadding.x);
        if (ImGui::Checkbox(groups[i][1], &on)) {
            c = true;
            req.erase(std::remove(req.begin(), req.end(), want), req.end());
            if (on) req.push_back(want);
            j["requires"] = req;
        }
    }
    formRow("Shields");
    {
        const json want = {{"type", "S"}};
        bool on = std::find(req.begin(), req.end(), want) != req.end();
        if (ImGui::Checkbox("Shields##s", &on)) {
            c = true;
            req.erase(std::remove(req.begin(), req.end(), want), req.end());
            if (on) req.push_back(want);
            j["requires"] = req;
        }
    }
    c = keyText(in, "namePrefix", "Name prefix", "+1 ") || c;
    c = keyText(in, "nameSuffix", "Name suffix", " of Ash") || c;
    c = keyCombo(in, "rarity", "Rarity", rarities()) || c;
    c = attunement(in) || c;
    c = bonuses(in) || c;
    c = lootBox(j) || c;
    c = description(e, in) || c;
    ImGui::EndChild();
    if (c) {
        in["source"] = brew().file.sourceId();
        e.text = editorText(j);
        e.formOf = e.text;
    }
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
    if (ImGui::Button((ICON_FA_PLUS "  New " + word + "...").c_str())) ImGui::OpenPopup("new_entry");
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("new_entry")) {
        const float wrap = ImGui::GetFontSize() * 22;
        const auto choice = [&](const char* label, const std::string& help) {
            const bool picked = ImGui::Selectable(label);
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
        if (ImGui::Selectable((r.name + "##" + r.prop + std::to_string(r.index)).c_str(), selected))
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

} // namespace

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
        const std::string kindProp = kinds[static_cast<std::size_t>(k)].prop;
        if (kindProp == "magicvariant") continue; // shown in the Items tab
        const std::size_t n =
            b.file.entries(kindProp).size() + (kindProp == "item" ? b.file.entries("magicvariant").size() : 0);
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
