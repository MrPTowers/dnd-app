#pragma once

// The homebrew workshop's shared pieces (namespace MyApp::hb): the world's homebrew file, the entry editor's state, the
// form helpers and each kind's form. homebrew_page.cpp draws the page; the forms are in homebrew_forms.cpp (shared
// fields, items, spells, feats), homebrew_class_forms.cpp, homebrew_species_forms.cpp (species, backgrounds, item
// variants) and homebrew_monster_form.cpp.

#include "core/bestiary.h"
#include "core/cr_calc.h"
#include "core/reference.h"
#include "core/statblock.h"
#include "core/world_homebrew.h"
#include "ui/vault_file.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct ImGuiInputTextCallbackData;

namespace MyApp::hb {

namespace fs = std::filesystem;
using nlohmann::json;

// The world's homebrew file (<World>/DnD Toolbox/Homebrew.json).
struct WorldBrew {
    dnd::WorldHomebrew file = dnd::WorldHomebrew::fresh("World");
    VaultFileWatch watch; // <world>/DnD Toolbox/Homebrew.json (folder() = the world, "" = the vault)
    std::string error;
    int version = 0; // bumped whenever the file's content changes here
    int served = -1; // the version the data loaders last got
};

// The entry being edited: its JSON text, the live preview and each form's own fields.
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

inline const char* const kAbilityKeys[] = {"str", "dex", "con", "int", "wis", "cha"}; // homebrew JSON ability keys
int trackCursor(ImGuiInputTextCallbackData* data); // an InputText callback keeping the cursor for the tag buttons
WorldBrew& brew();
std::string editorText(const json& entry);
void DrawTagHelpers(std::string& text, int& cursor);
void syncRaw(Editor& e);
void formRow(const char* label);
bool keyText(json& obj, const char* key, const char* label, const char* hint = "");
bool keyInt(json& obj, const char* key, const char* label, int scale = 1);
bool keyCombo(json& obj, const char* key, const char* label,
              const std::vector<std::pair<std::string, std::string>>& options);
const std::vector<std::pair<std::string, std::string>>& rarities();
bool attunement(json& obj);
bool bonuses(json& obj);
bool description(Editor& e, json& obj);
bool lootBox(json& obj);
void DrawItemForm(Editor& e);
json paragraphsOf(const std::string& text);
bool keyList(json& obj, const char* key, const char* label, const char* hint);
void DrawSpellForm(Editor& e);
bool namesField(json& obj, const char* key, const char* label, const char* hint, bool named);
bool abilityChecks(const char* id, bool on[6]);
bool featAbility(json& j, bool withMax = true);
void DrawFeatForm(Editor& e);
std::string& cachedText(Editor& e, const std::string& key, const std::string& initial);
void finishForm(Editor& e, const json& j, bool changed, bool structural);
void DrawSubclassForm(Editor& e);
void DrawClassForm(Editor& e);
void DrawSpeciesForm(Editor& e);
void DrawBackgroundForm(Editor& e);
void DrawVariantForm(Editor& e);
void DrawMonsterForm(Editor& e);
void writeMonsterNote(const json& entry, const std::string& oldName);
void removeMonsterNote(const std::string& name);

} // namespace MyApp::hb
