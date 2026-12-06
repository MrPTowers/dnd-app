// Homebrew workshop: the class and subclass forms (features, resources, caster fields).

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

namespace MyApp::hb {

using nlohmann::json;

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

} // namespace MyApp::hb
