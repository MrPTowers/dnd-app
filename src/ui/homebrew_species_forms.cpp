// Homebrew workshop: the species, background and item variant forms.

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

} // namespace MyApp::hb
