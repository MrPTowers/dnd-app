// Characters page: the Features tab (features, companions, wild shape).

#include "ui/characters_page_internal.h"

#include "core/companion.h"
#include "core/text.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>

namespace MyApp::chars {

// The beasts a Druid can Wild Shape into now (for the player page), cached by name, limit and edition.
const std::vector<dnd::WildShape>& wildShapesFor(SheetState& s, const dnd::Character& c) {
    static const std::vector<dnd::WildShape> kNone;
    if (std::none_of(c.classes.begin(), c.classes.end(),
                     [](const dnd::CharacterClass& k) { return dnd::toLower(k.name) == "druid" && k.level >= 2; }))
        return kNone;
    const std::string key = c.name + "|" + dnd::wildShapeLimit(c) + "|" + std::to_string(c.edition);
    auto cached = s.wildShapes.find(key);
    if (cached == s.wildShapes.end()) {
        std::vector<dnd::WildShape> list;
        for (const dnd::Monster* m : MonstersForEdition())
            if (list.size() < 150 && dnd::canWildShapeInto(c, *m)) list.push_back(dnd::wildShapeFrom(*m));
        cached = s.wildShapes.emplace(key, std::move(list)).first;
    }
    return cached->second;
}

void EditList(SheetState& s, const char* label, std::vector<std::string>& list) {
    std::string text;
    for (const auto& v : list) text += (text.empty() ? "" : ", ") + v;
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize(label).x - ImGui::GetStyle().ItemInnerSpacing.x * 2);
    if (ImGui::InputText(label, &text, ImGuiInputTextFlags_EnterReturnsTrue) || ImGui::IsItemDeactivatedAfterEdit()) {
        list.clear();
        std::size_t start = 0;
        while (start <= text.size()) {
            auto end = text.find(',', start);
            if (end == std::string::npos) end = text.size();
            const std::string v = dnd::trim(text.substr(start, end - start));
            if (!v.empty()) list.push_back(v);
            start = end + 1;
        }
        markDirty(s);
    }
}

namespace {

// "Record..." on an improvement level the sheet doesn't explain (#376).
struct AsiRecordForm {
    std::string character, className;
    int level = 0;
    int mode = 0;     // 0 a feat, 1 +2 to one score, 2 +1 to two
    std::string feat; // a feat on the sheet, or typed
    int featAbility = -1, featAmount = 1;
    int first = 5, second = -1;
    bool apply = false;
};
AsiRecordForm& asiForm() {
    static AsiRecordForm f;
    return f;
}
const char* const kAbilityAbbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};

bool abilityCombo(const char* id, int& index, bool allowNone) {
    bool changed = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
    if (ImGui::BeginCombo(id, index < 0 ? "none" : kAbilityAbbr[index])) {
        if (allowNone && ui::Selectable("none", index < 0)) {
            index = -1;
            changed = true;
        }
        for (int i = 0; i < 6; ++i)
            if (ui::Selectable(kAbilityAbbr[i], index == i)) {
                index = i;
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

bool featOnSheet(const dnd::Character& c, const std::string& name) {
    return std::any_of(c.features.begin(), c.features.end(), [&](const dnd::CharacterFeature& f) {
        return dnd::equalsIgnoreCase(dnd::trim(f.name), dnd::trim(name)) &&
               dnd::toLower(f.source).rfind("feat, ", 0) != 0;
    });
}

// Each class's improvement levels and what they were; the DM records the ones the sheet doesn't say, so the
// player's Manage character can change them.
void DrawAsiLevels(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    bool header = false;
    for (const auto& k : c.classes) {
        for (const int level : dnd::asiLevels(k.name, c.edition)) {
            if (level > k.level) continue;
            if (!header) {
                ImGui::Spacing();
                ui::SectionLabel("Ability score improvements");
                ui::WrapText(p.textMuted, "What each level gave. Record the ones the sheet doesn't say (an import or a "
                                          "sheet made by hand), so the player can change them in Manage character.");
                header = true;
            }
            const dnd::AsiRecord r = dnd::asiRecord(c, k.name, level);
            const std::string id = k.name + " " + std::to_string(level);
            ImGui::PushID(id.c_str());
            const std::string inc = dnd::increaseText(r.increase);
            const std::string what = !r.known         ? "not recorded"
                                     : r.feat.empty() ? inc
                                                      : r.feat + (inc.empty() ? "" : " (" + inc + ")");
            ImGui::AlignTextToFramePadding();
            ui::FitTextColored(r.known ? p.text : p.warning, (std::string(id).append(": ").append(what)).c_str(),
                               ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 6);
            if (!r.known) {
                ui::FlowSameLine(ImGui::GetFontSize() * 5);
                if (ui::Button("Record...")) {
                    AsiRecordForm& f = asiForm();
                    f = {};
                    f.character = c.name;
                    f.className = k.name;
                    f.level = level;
                    for (const auto& x : c.features) // the first feat no level claims yet
                        if (dnd::toLower(x.source) == "feat") {
                            f.feat = x.name;
                            break;
                        }
                    f.mode = f.feat.empty() ? 1 : 0;
                    ImGui::OpenPopup("record_asi");
                }
            }
            if (ImGui::BeginPopup("record_asi")) {
                AsiRecordForm& f = asiForm();
                ImGui::TextUnformatted(("What " + id + " gave").c_str());
                static const char* const kModes[] = {"A feat", "+2 to one", "+1 to two"};
                ui::SegmentedControl("##mode", kModes, 3, &f.mode);
                std::array<int, 6> increase{};
                bool ready = true, missing = false;
                if (f.mode == 0) {
                    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
                    if (ImGui::BeginCombo("##feat", f.feat.empty() ? "Choose a feat" : f.feat.c_str())) {
                        for (const auto& x : c.features)
                            if (dnd::toLower(x.source).rfind("feat", 0) == 0 &&
                                dnd::toLower(x.source).rfind("feat, ", 0) != 0 &&
                                ui::Selectable(x.name.c_str(), f.feat == x.name))
                                f.feat = x.name;
                        ImGui::EndCombo();
                    }
                    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
                    ImGui::InputTextWithHint("##typed", "Or type a feat's name", &f.feat);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted("Its increase");
                    ImGui::SameLine();
                    abilityCombo("##fa", f.featAbility, true);
                    if (f.featAbility >= 0) {
                        ImGui::SameLine();
                        static const char* const kAmounts[] = {"+1", "+2"};
                        int amount = f.featAmount - 1;
                        if (ui::SegmentedControl("##amount", kAmounts, 2, &amount)) f.featAmount = amount + 1;
                        increase[static_cast<std::size_t>(f.featAbility)] = f.featAmount;
                    }
                    ready = !dnd::trim(f.feat).empty();
                    missing = ready && !featOnSheet(c, f.feat);
                } else {
                    abilityCombo("##first", f.first, false);
                    if (f.mode == 2) {
                        ImGui::SameLine();
                        abilityCombo("##second", f.second, false);
                    }
                    if (f.mode == 1)
                        increase[static_cast<std::size_t>(f.first)] = 2;
                    else if (f.second >= 0 && f.second != f.first) {
                        increase[static_cast<std::size_t>(f.first)] = 1;
                        increase[static_cast<std::size_t>(f.second)] = 1;
                    } else {
                        ready = false;
                    }
                }
                // A feat that isn't on the sheet yet is added, with its increase; otherwise the scores already have it.
                if (missing) {
                    ui::WrapText(p.textMuted, f.feat + " isn't on the sheet: it's added (with its increase to the "
                                                       "scores). Add any spells it gives in Manage spells.");
                } else {
                    ImGui::Checkbox("Also add the increase to the scores", &f.apply);
                    ui::Tooltip("Leave it off when the scores already include it (imports do)");
                }
                ImGui::BeginDisabled(!ready);
                if (ui::PrimaryButton("Record")) {
                    std::string text;
                    if (missing)
                        if (const dnd::RefEntry* e =
                                FindReferenceEntry(dnd::RefKind::Feat, dnd::trim(f.feat), c.edition))
                            text = dnd::nodesMarkdown(e->body);
                    dnd::recordAsi(c, f.className, f.level, f.mode == 0 ? dnd::trim(f.feat) : "", increase,
                                   missing || f.apply, text);
                    markDirty(s);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndDisabled();
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }
}

} // namespace

void DrawFeatures(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    (void)ctx;
    const Palette& p = palette();
    if (s.editing) { // shown on the main sheet (Proficiencies & Training) when not editing
        ui::SectionLabel("Proficiencies and languages");
        EditList(s, "Armor", c.armorProficiencies);
        EditList(s, "Weapons", c.weaponProficiencies);
        EditList(s, "Tools", c.toolProficiencies);
        EditList(s, "Languages", c.languages);
        EditList(s, "Senses", c.senses);
        EditList(s, "Resistances", c.resistances);
        EditList(s, "Immunities", c.immunities);
        EditList(s, "Vulnerabilities", c.vulnerabilities);
        if (c.edition == 2024) {
            EditList(s, "Weapon masteries", c.masteries);
            ui::Tooltip(("Weapons the character mastered (up to " + std::to_string(dnd::masteryLimit(c)) +
                         "), comma-separated: Longsword, Shortbow")
                            .c_str());
        }
    }
    ImGui::Spacing();
    if (!s.editing && c.features.size() > 6)
        ui::SearchBox("##featsearch", s.featureSearch, "Search features...", ImGui::GetFontSize() * 16);
    if (!s.editing) { // grouped by where they come from
        static const std::pair<dnd::FeatureGroup, const char*> groups[] = {
            {dnd::FeatureGroup::Class, "Class features"},
            {dnd::FeatureGroup::Species, "Species traits"},
            {dnd::FeatureGroup::Feat, "Feats"},
            {dnd::FeatureGroup::Background, "Background"},
            {dnd::FeatureGroup::Other, "Other"}};
        for (const auto& [group, title] : groups) {
            bool any = false;
            for (std::size_t i = 0; i < c.features.size(); ++i) {
                const auto& f = c.features[i];
                if (dnd::featureGroup(c, f) != group) continue;
                if (!s.featureSearch.empty() && !dnd::containsIgnoreCase(f.name, s.featureSearch) &&
                    !dnd::containsIgnoreCase(f.text, s.featureSearch))
                    continue;
                if (!any) {
                    ImGui::Spacing();
                    ui::SectionLabel(title);
                    any = true;
                }
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::CollapsingHeader((f.name + (f.source.empty() ? "" : "  \xc2\xb7  " + f.source)).c_str())) {
                    DrawFeatureText(f.text);
                }
                ImGui::PopID();
            }
        }
        if (c.features.empty()) ImGui::TextColored(p.textMuted, "No features.");
        if (s.featureSearch.empty()) DrawAsiLevels(s, c);
        return;
    }
    ui::SectionLabel("Features and traits");
    int remove = -1;
    for (std::size_t i = 0; i < c.features.size(); ++i) {
        auto& f = c.features[i];
        ImGui::PushID(static_cast<int>(i));
        if (s.editing) {
            bool changed = false;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
            changed |= ImGui::InputText("##name", &f.name);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
            changed |= ImGui::InputTextWithHint("##src", "Source", &f.source);
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            changed |= ImGui::InputTextMultiline("##text", &f.text, ImVec2(-1, ImGui::GetFontSize() * 5));
            if (changed) markDirty(s);
        } else if (ImGui::CollapsingHeader((f.name + (f.source.empty() ? "" : "  \xc2\xb7  " + f.source)).c_str())) {
            DrawFeatureText(f.text);
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.features.erase(c.features.begin() + remove);
        markDirty(s);
    }
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add a feature")) {
        c.features.push_back({"New feature", "", ""});
        markDirty(s);
    }
}

// "Add a companion": any bestiary creature (search) or a class companion built for the owner.
void DrawAddCompanion(SheetState& s, dnd::Character& c) {
    static std::string query;
    static int kind = 0;
    static const char* kKinds[] = {"Companion", "Familiar", "Summon", "Mount"};
    if (ui::Button(ICON_FA_PLUS " Add a companion")) {
        query.clear();
        ImGui::OpenPopup("add_companion");
    }
    if (!ImGui::BeginPopup("add_companion")) return;
    const auto add = [&](const dnd::Companion& m) {
        if (c.companions.size() >= 20) return;
        c.companions.push_back(m);
        markDirty(s);
        ImGui::CloseCurrentPopup();
    };
    ui::SectionLabel("Class companions (scale with your level)");
    for (const auto& name : dnd::classCompanionNames())
        if (ui::Selectable(name.c_str()))
            if (auto m = dnd::classCompanion(name, c)) add(*m);
    ImGui::Separator();
    ui::SectionLabel("From the bestiary");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::Combo("as", &kind, kKinds, 4);
    ImGui::SameLine();
    ui::SearchBox("##companion_search", query, "Owl, Wolf, Riding Horse...", ImGui::GetFontSize() * 14);
    if (query.size() >= 2) {
        const std::string q = dnd::toLower(query);
        int shown = 0;
        ImGui::BeginChild("##companion_results", ImVec2(ImGui::GetFontSize() * 24, ImGui::GetFontSize() * 12));
        for (const dnd::Monster* m : MonstersForEdition()) {
            if (dnd::toLower(m->name).find(q) == std::string::npos) continue;
            if (++shown > 60) break;
            if (ui::Selectable((m->name + "  (CR " + m->challenge + ", " + m->source + ")").c_str()))
                add(dnd::companionFromMonster(*m, kKinds[kind]));
        }
        if (shown == 0) ImGui::TextDisabled("No creature matches.");
        ImGui::EndChild();
    }
    ImGui::EndPopup();
}

// A monster's stat block in a popup (#360), opened with OpenStatBlock(id) from a name or an info button.
void StatBlockPopup(ToolContext& ctx, const char* id, const std::string& key, const std::string& who) {
    const dnd::Monster* m = key.empty() ? nullptr : FindMonster(key);
    if (!m) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSizeConstraints(ImVec2(em * 22, 0), ImVec2(em * 30, em * 34));
    if (ImGui::BeginPopup(id)) {
        ImGui::PushFont(nullptr, em * 1.15f);
        ui::FitText(m->name.c_str());
        ImGui::PopFont();
        DrawMonsterCard(ctx, *m, who);
        ImGui::EndPopup();
    }
}

// A name that opens its monster's stat block (accent text, hand cursor); plain text without a stat block.
void MonsterName(ToolContext& ctx, const std::string& name, const std::string& key, const std::string& who,
                 const char* id, float fontScale = 1.0f) {
    const Palette& p = palette();
    const bool known = !key.empty() && FindMonster(key);
    if (fontScale != 1.0f) ImGui::PushFont(nullptr, ImGui::GetFontSize() * fontScale);
    if (known) ImGui::PushStyleColor(ImGuiCol_Text, p.accent);
    ImGui::TextUnformatted(name.c_str());
    if (known) ImGui::PopStyleColor();
    if (fontScale != 1.0f) ImGui::PopFont();
    if (!known) return;
    if (ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ui::Tooltip("See its stat block");
    }
    if (ImGui::IsItemClicked()) ImGui::OpenPopup(id);
    StatBlockPopup(ctx, id, key, who);
}

// Wild Shape (Druids): the beasts allowed now, searched; the form shows on the HP card with Revert.
void DrawWildShape(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    const Palette& p = palette();
    bool druid = false;
    for (const auto& k : c.classes) druid = druid || dnd::toLower(k.name) == "druid";
    if (!druid && !c.wildShape) return;
    ui::SectionLabel("Wild Shape");
    if (c.wildShape) {
        const auto& w = *c.wildShape;
        ImGui::TextUnformatted(ICON_FA_PAW);
        ImGui::SameLine();
        MonsterName(ctx, w.name, w.monster, c.name + " (" + w.name + ")", "ws_statblock");
        ImGui::SameLine();
        ImGui::Text("  " ICON_FA_SHIELD_HALVED " %d   %s   STR %d DEX %d CON %d", w.armorClass, w.speed.c_str(),
                    w.physical[0], w.physical[1], w.physical[2]);
        if (w.ownHp) ImGui::TextColored(p.textMuted, "Form HP %d / %d (damage past 0 carries over)", w.hp, w.maxHp);
        if (ui::Button("Revert")) {
            dnd::endWildShape(c);
            markDirty(s);
        }
        ImGui::Spacing();
        return;
    }
    static std::string query;
    ImGui::TextColored(p.textMuted, "Allowed: %s", dnd::wildShapeLimit(c).c_str());
    for (const auto& r : c.resources) // uses left (#361); none left means a form can't be taken
        if (dnd::toLower(r.name) == "wild shape") {
            ImGui::SameLine();
            if (r.used >= r.max)
                ImGui::TextColored(p.warning, "  No uses left (%s rest)", r.shortRest ? "short or long" : "long");
            else
                ImGui::TextColored(p.textMuted, "  %d of %d uses left", r.max - r.used, r.max);
            break;
        }
    ui::SearchBox("##wildshape_search", query, "Beast: Wolf, Brown Bear...", ImGui::GetFontSize() * 14);
    if (query.size() < 2) return;
    const std::string q = dnd::toLower(query);
    int shown = 0;
    for (const dnd::Monster* m : MonstersForEdition()) {
        if (dnd::toLower(m->name).find(q) == std::string::npos) continue;
        std::string why;
        const bool allowed = dnd::canWildShapeInto(c, *m, &why);
        if (!allowed && dnd::toLower(m->sizeType).find("beast") == std::string::npos) continue;
        // The beast's stat block before choosing (#360).
        ImGui::PushID(m->key().c_str());
        if (ui::SmallIconButton(ICON_FA_CIRCLE_INFO, "##wsinfo")) ImGui::OpenPopup("ws_form_statblock");
        ui::Tooltip("See its stat block");
        StatBlockPopup(ctx, "ws_form_statblock", m->key(), m->name);
        ImGui::PopID();
        ImGui::SameLine();
        if (!allowed) {
            ImGui::TextDisabled("%s (CR %s): %s", m->name.c_str(), m->challenge.c_str(), why.c_str());
        } else if (ui::Selectable((ICON_FA_PAW " " + m->name + "  (CR " + m->challenge + ", AC " +
                                   std::to_string(m->armorClass) + ", " + std::to_string(m->hitPoints) + " HP, " +
                                   m->speed + ")")
                                      .c_str())) {
            if (dnd::startWildShape(c, dnd::wildShapeFrom(*m))) {
                markDirty(s);
                query.clear();
            } else {
                Toast("No Wild Shape uses left", ToastKind::Warning);
            }
            break;
        }
        if (++shown >= 12) break;
    }
}

// The Companions tab: each companion's mini sheet (HP, conditions, attacks, notes, stat block),
// editable in edit mode; scaling class companions offer "Rescale" when the owner's level changes them.
void DrawCompanions(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    DrawWildShape(s, c, ctx);
    if (c.companions.empty())
        ui::WrapText(p.textMuted, "No companions. Familiars, beast companions, summons and mounts go here.");
    int remove = -1;
    for (std::size_t i = 0; i < c.companions.size(); ++i) {
        dnd::Companion& m = c.companions[i];
        ImGui::PushID(static_cast<int>(i) + 500);
        const std::string who = c.name + "'s " + m.name;
        const auto rollFor = [&](const std::string& what, const std::string& formula) {
            RollToHistory(formula, kPage, RollTarget::Default, std::string(who).append(": ").append(what));
        };
        ImGui::Spacing();
        MonsterName(ctx, m.name, m.monster, who, "companion_statblock", 1.15f);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s   " ICON_FA_SHIELD_HALVED " %d   %s", m.kind.c_str(), m.armorClass,
                           m.speed.c_str());
        if (dnd::companionNeedsRescale(m, c)) {
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_FA_ARROWS_ROTATE " Rescale")) {
                dnd::rescaleCompanion(m, c);
                markDirty(s);
            }
            ui::Tooltip(("Your level or scores changed its numbers: update its AC, HP and attacks for level " +
                         std::to_string(c.level()) + " (other edits stay)")
                            .c_str());
        }
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##rmc")) ImGui::OpenPopup("remove_companion");
        ui::Tooltip("Remove this companion");
        if (ImGui::BeginPopup("remove_companion")) {
            ImGui::Text("Remove %s?", m.name.c_str());
            if (ui::Button("Remove")) {
                remove = static_cast<int>(i);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        // HP
        if (const int change = ui::HpBar("##chp", m.hp, m.maxHp, em * 14, true, m.tempHp); change != 0) {
            if (change < 0) {
                const int fromTemp = std::min(m.tempHp, -change);
                m.tempHp -= fromTemp;
                m.hp = std::max(0, m.hp + change + fromTemp);
            } else {
                m.hp = std::min(m.maxHp, m.hp + change);
            }
            markDirty(s);
        }
        // Conditions
        int removeCondition = -1;
        for (std::size_t k = 0; k < m.conditions.size(); ++k) {
            bool closed = false;
            ImGui::PushID(static_cast<int>(k));
            ui::Chip(m.conditions[k].c_str(), p.warning, true, &closed);
            ImGui::PopID();
            if (closed) removeCondition = static_cast<int>(k);
            ImGui::SameLine();
        }
        if (removeCondition >= 0) {
            m.conditions.erase(m.conditions.begin() + removeCondition);
            markDirty(s);
        }
        if (ImGui::SmallButton(ICON_FA_PLUS " Condition")) ImGui::OpenPopup("companion_condition");
        if (ImGui::BeginPopup("companion_condition")) {
            for (const char* name : dnd::kConditionNames)
                if (std::find(m.conditions.begin(), m.conditions.end(), name) == m.conditions.end() &&
                    ui::Selectable(name)) {
                    m.conditions.emplace_back(name);
                    markDirty(s);
                }
            ImGui::EndPopup();
        }
        // Scores: click for a check
        static const char* kNames[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
        for (std::size_t a = 0; a < 6; ++a) {
            const int mod = m.abilities[a] >= 10 ? (m.abilities[a] - 10) / 2 : -((11 - m.abilities[a]) / 2);
            if (a > 0) ImGui::SameLine();
            ImGui::PushID(static_cast<int>(a));
            if (s.editing) {
                ImGui::SetNextItemWidth(em * 3.2f);
                if (ui::InputInt(kNames[a], &m.abilities[a], 0)) {
                    m.abilities[a] = std::clamp(m.abilities[a], 1, 30);
                    markDirty(s);
                }
            } else if (ImGui::SmallButton((std::string(kNames[a]) + " " + std::to_string(m.abilities[a]) + " (" +
                                           signedText(mod) + ")")
                                              .c_str())) {
                rollFor(std::string(kNames[a]) + " check", d20(mod));
            }
            ImGui::PopID();
        }
        // Attacks
        int removeAttack = -1;
        for (std::size_t k = 0; k < m.attacks.size(); ++k) {
            auto& a = m.attacks[k];
            ImGui::PushID(static_cast<int>(k) + 100);
            if (s.editing) {
                bool changed = false;
                ImGui::SetNextItemWidth(em * 9);
                changed |= ImGui::InputTextWithHint("##an", "Attack", &a.name);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(em * 3.5f);
                changed |= ImGui::InputTextWithHint("##ah", "+4", &a.toHit);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(em * 9);
                changed |= ImGui::InputTextWithHint("##ad", "1d6+2 piercing", &a.damage);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(em * 5);
                changed |= ImGui::InputTextWithHint("##ar", "5 ft.", &a.range);
                ImGui::SameLine();
                if (ui::SmallIconButton(ICON_FA_XMARK, "##rma")) removeAttack = static_cast<int>(k);
                if (changed) markDirty(s);
            } else {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(a.name.c_str());
                ImGui::SameLine();
                if (!a.toHit.empty() && ImGui::SmallButton(a.toHit.c_str()))
                    rollFor(a.name + " attack", d20(std::atoi(a.toHit.c_str())));
                ui::Tooltip(("Roll " + a.name + " attack" + kAdvantageTip).c_str());
                std::string dice = a.damage.substr(0, a.damage.find(' '));
                if (!a.damage.empty()) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton((a.damage + "##dmg").c_str()) && !dice.empty())
                        rollFor(a.name + " damage", dice);
                }
                if (!a.range.empty()) {
                    ImGui::SameLine();
                    ImGui::TextColored(p.textMuted, "%s", a.range.c_str());
                }
            }
            ImGui::PopID();
        }
        if (removeAttack >= 0) {
            m.attacks.erase(m.attacks.begin() + removeAttack);
            markDirty(s);
        }
        if (s.editing) {
            bool changed = false;
            if (ImGui::SmallButton(ICON_FA_PLUS " Attack")) {
                m.attacks.push_back({"Attack", "+0", "1d4 bludgeoning", "5 ft.", "", ""});
                changed = true;
            }
            ImGui::SetNextItemWidth(em * 12);
            changed |= ImGui::InputText("Name", &m.name);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 8);
            changed |= ImGui::InputText("Kind", &m.kind);
            ImGui::SetNextItemWidth(em * 5);
            if (ui::InputInt("AC", &m.armorClass, 0)) {
                m.armorClass = std::clamp(m.armorClass, 0, 50);
                changed = true;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 5);
            if (ui::InputInt("Max HP", &m.maxHp, 0)) {
                m.maxHp = std::clamp(m.maxHp, 1, 9999);
                m.hp = std::min(m.hp, m.maxHp);
                changed = true;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 5);
            if (ui::InputInt("Temp HP", &m.tempHp, 0)) {
                m.tempHp = std::clamp(m.tempHp, 0, 999);
                changed = true;
            }
            ImGui::SetNextItemWidth(em * 14);
            changed |= ImGui::InputText("Speed", &m.speed);
            changed |= ImGui::InputTextMultiline("Notes", &m.notes, ImVec2(-em * 4, em * 5));
            if (changed) markDirty(s);
        } else if (!m.notes.empty() && ImGui::TreeNode("Traits and notes")) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(m.notes.c_str());
            ImGui::PopTextWrapPos();
            ImGui::TreePop();
        }
        if (const dnd::Monster* monster = m.monster.empty() ? nullptr : FindMonster(m.monster))
            if (ImGui::TreeNode("Stat block")) {
                DrawMonsterCard(ctx, *monster, who);
                ImGui::TreePop();
            }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.companions.erase(c.companions.begin() + remove);
        markDirty(s);
    }
    DrawAddCompanion(s, c);
}

} // namespace MyApp::chars
