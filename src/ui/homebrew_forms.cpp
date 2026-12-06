// Homebrew workshop: form fields bound to an entry's JSON keys, and the item, spell and feat forms.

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

bool keyText(json& obj, const char* key, const char* label, const char* hint) {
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

bool keyInt(json& obj, const char* key, const char* label, int scale) {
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

bool featAbility(json& j, bool withMax) {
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

} // namespace MyApp::hb
