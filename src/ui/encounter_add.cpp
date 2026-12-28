// Encounter page: adding combatants (monsters from the bestiary, vault stat blocks, the add form, saved encounters).

#include "ui/encounter_page_internal.h"

#include "core/ability_scores.h"
#include "core/bestiary.h"
#include "core/campaign.h"
#include "core/dice_roller.h"
#include "core/difficulty.h"
#include "core/effect_table.h"
#include "core/encounter.h"
#include "core/loot.h"
#include "core/note.h"
#include "core/player_view.h"
#include "core/reorganize.h" // detectWorldFolder
#include "core/statblock.h"
#include "core/storage.h"
#include "core/talespire.h"
#include "core/talespire_follow.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/markdown_view.h"
#include "ui/monsters.h"
#include "ui/shortcuts.h"
#include "ui/symbiote.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp::enc {

// Vault note for a combatant: "Medire Thorne" or "Goblin 2" -> the "Goblin" note.
const dnd::VaultNote* noteFor(const dnd::Combatant& c) {
    VaultStore& vault = vaultStore();
    if (!vault.ready()) return nullptr;
    if (const auto* n = vault.index().resolve(c.name)) return n;
    std::string base = c.name;
    while (!base.empty() && std::isdigit(static_cast<unsigned char>(base.back()))) base.pop_back();
    base = dnd::trim(base);
    return base.empty() || base == c.name ? nullptr : vault.index().resolve(base);
}

void addStatblock(const dnd::Statblock& sb, int count, dnd::Rng* rollWith) {
    dnd::Encounter& e = state().encounter;
    std::string formula = sb.hitDice;
    formula.erase(std::remove(formula.begin(), formula.end(), ' '), formula.end());
    const auto hitDice = rollWith ? dnd::DiceExpression::parse(formula) : std::nullopt;
    for (int i = 1; i <= count; ++i) {
        dnd::Combatant c;
        c.name = count > 1 ? sb.name + " " + std::to_string(i) : sb.name;
        c.initiativeModifier = sb.initiativeModifier;
        c.xp = dnd::xpForChallenge(sb.challenge);
        c.conSave = dnd::abilityModifier(sb.stats[2]);
        c.maxHp = c.hp = hitDice ? std::max(1, hitDice->roll(*rollWith).total) : sb.hitPoints;
        c.armorClass = sb.armorClass;
        e.add(c);
    }
    e.sortByInitiative();
    Toast("Added " + (count > 1 ? std::to_string(count) + "x " : std::string()) + sb.name + " to the encounter",
          ToastKind::Success);
}

// Adds `count` copies of a bestiary monster: average HP, or rolled from its hit dice.
void addMonster(ToolContext& ctx, const dnd::Monster& m, int count, bool rollHp) {
    dnd::Encounter& e = state().encounter;
    const auto hitDice = rollHp ? dnd::DiceExpression::parse(m.hitDice) : std::nullopt;
    std::string rolled;
    for (int i = 1; i <= count; ++i) {
        dnd::Combatant c;
        c.name = count > 1 ? m.name + " " + std::to_string(i) : m.name;
        c.initiativeModifier = m.initiativeBonus;
        c.maxHp = m.hitPoints;
        if (hitDice) {
            c.maxHp = std::max(1, hitDice->roll(ctx.rng).total);
            rolled += (rolled.empty() ? "" : ", ") + std::to_string(c.maxHp);
        }
        c.hp = c.maxHp;
        c.armorClass = m.armorClass;
        c.monster = m.key();
        c.xp = m.xp;
        c.conSave = MonsterSaveBonus(m, 2);
        c.legendaryActions = m.legendaryActions;
        c.legendaryResistances = m.legendaryResistances;
        e.add(c);
    }
    if (m.hasLair && e.addLair("Lair actions") > 0)
        Toast(ICON_FA_DUNGEON "  " + m.name +
                  " has lair actions: added at initiative 20 (remove it if the fight "
                  "isn't in its lair)",
              ToastKind::Info);
    e.sortByInitiative();
    Toast("Added " + (count > 1 ? std::to_string(count) + "x " : std::string()) + m.name +
              (rolled.empty() ? "" : " (HP " + rolled + ")"),
          ToastKind::Success);
}

// Saves a combatant as a Fantasy Statblocks note (campaign's DnD Toolbox/Monsters, or "Monsters").
void saveAsStatblockNote(const dnd::Combatant& c, bool overwrite) {
    VaultStore& vault = vaultStore();
    if (!vault.ready()) return;
    std::string base = c.name;
    while (!base.empty() && std::isdigit(static_cast<unsigned char>(base.back()))) base.pop_back();
    base = dnd::trim(base).empty() ? c.name : dnd::trim(base);
    const std::string folder = LayoutFolder("monster");
    const std::string rel = folder + "/" + dnd::safeNoteName(base) + ".md";
    const std::string full = vault.index().absolutePath(rel);
    if (!overwrite && dnd::fileStamp(full).exists) {
        ui::RequestConfirm("Replace " + rel + "?", "A stat block note with that name already exists.", "Replace",
                           [c] { saveAsStatblockNote(c, true); }); // copy: runs after this frame
        return;
    }
    dnd::Statblock sb;
    sb.name = base;
    sb.armorClass = c.armorClass;
    sb.hitPoints = c.maxHp;
    sb.initiativeModifier = c.initiativeModifier;
    const std::string text =
        "---\ntags:\n  - monster\n  - dnd-toolbox/monster\n---\n# " + base + "\n\n" + dnd::statblockBlock(sb);
    std::string error;
    if (dnd::writeFileAtomic(full, text, &error)) {
        vault.refreshSoon();
        Toast("Saved " + rel, ToastKind::Success);
    } else {
        Toast("Couldn't save the stat block: " + error, ToastKind::Error);
    }
}

void DrawStatblockPicker(EncounterPageState& s, ToolContext& ctx) {
    VaultStore& vault = vaultStore();
    static std::vector<dnd::VaultStatblock> blocks;
    static int builtFor = -1;
    if (vault.ready() && builtFor != WorldViewGeneration()) {
        blocks = dnd::findStatblocks(vault.index());
        blocks.erase(std::remove_if(blocks.begin(), blocks.end(),
                                    [](const dnd::VaultStatblock& b) { return !InShownWorld(b.notePath); }),
                     blocks.end());
        builtFor = WorldViewGeneration();
    }
    ImGui::TextColored(palette().textMuted, "Monsters from ```statblock notes (Fantasy Statblocks)");
    ui::SearchBox("##sb_search", s.statblockSearch, "Filter", ImGui::GetFontSize() * 18);
    DrawAllWorldsSwitch();
    if (blocks.empty()) ImGui::TextColored(palette().textMuted, "No stat blocks found in the vault yet.");
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i].statblock;
        if (!dnd::containsIgnoreCase(b.name, s.statblockSearch)) continue;
        ImGui::PushID(static_cast<int>(i));
        const std::string label = b.name + "   AC " + std::to_string(b.armorClass) + "  HP " +
                                  std::to_string(b.hitPoints) + (b.challenge.empty() ? "" : "  CR " + b.challenge);
        if (ui::Selectable(label.c_str())) {
            addStatblock(b, s.monsterCount, s.rollHp ? &ctx.rng : nullptr);
            ImGui::CloseCurrentPopup();
        }
        ui::Tooltip(blocks[i].notePath.c_str());
        ImGui::PopID();
    }
}

// Monsters from the 5etools bestiary (edition from Settings).
void DrawBestiaryPicker(EncounterPageState& s, ToolContext& ctx) {
    const Palette& p = palette();
    const auto& monsters = MonstersForEdition();
    if (monsters.empty()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
        ui::WrapText(p.textMuted, "No monsters loaded. Run scripts/fetch_5etools.sh (it now downloads the "
                                  "bestiary too), then reload the data in Settings.");
        ImGui::PopTextWrapPos();
        return;
    }
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ui::SearchBox("##monster_search", s.monsterSearch, "Search monsters, e.g. goblin or cr 5",
                  ImGui::GetFontSize() * 30);
    const bool enter = ImGui::IsItemActive() &&
                       (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
    // "cr 5" / "cr 1/4" filters by challenge rating.
    std::string query = dnd::trim(s.monsterSearch), cr;
    if (dnd::toLower(query).rfind("cr ", 0) == 0) {
        cr = dnd::trim(query.substr(3));
        query.clear();
    }
    std::vector<const dnd::Monster*> matches;
    for (const auto* m : monsters) {
        if (!cr.empty() ? m->challenge != cr : !dnd::containsIgnoreCase(m->name, query)) continue;
        matches.push_back(m);
        if (matches.size() >= 300) break;
    }
    // Names that start with the search first ("goblin" -> Goblin, Goblin Boss, ... then Dum-Dum Goblin).
    if (!query.empty())
        std::stable_partition(matches.begin(), matches.end(), [&query](const dnd::Monster* m) {
            return dnd::toLower(m->name).rfind(dnd::toLower(query), 0) == 0;
        });
    if (enter && !matches.empty()) {
        addMonster(ctx, *matches.front(), s.monsterCount, s.rollHp);
        ImGui::CloseCurrentPopup();
        return;
    }
    const float fs = ImGui::GetFontSize();
    if (ImGui::BeginTable("##monsters", 5,
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit,
                          ImVec2(fs * 34, fs * 18))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("CR", ImGuiTableColumnFlags_WidthFixed, fs * 2.6f);
        ImGui::TableSetupColumn("AC", ImGuiTableColumnFlags_WidthFixed, fs * 2.2f);
        ImGui::TableSetupColumn("HP", ImGuiTableColumnFlags_WidthFixed, fs * 2.8f);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthFixed, fs * 4.0f);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(matches.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const dnd::Monster& m = *matches[static_cast<std::size_t>(i)];
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const bool selected = s.monsterSelected == m.key();
                if (ui::Selectable(m.name.c_str(), selected,
                                   ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick |
                                       ImGuiSelectableFlags_DontClosePopups)) {
                    s.monsterSelected = m.key();
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                        addMonster(ctx, m, s.monsterCount, s.rollHp);
                        ImGui::CloseCurrentPopup();
                    }
                }
                if (ImGui::IsItemHovered()) ui::ShowTooltip((m.sizeType + "\nDouble-click to add").c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(m.challenge.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%d", m.armorClass);
                ImGui::TableNextColumn();
                ImGui::Text("%d", m.hitPoints);
                ImGui::TableNextColumn();
                ui::SourceText(m.source, p.textMuted);
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    if (matches.size() >= 300) ImGui::TextColored(p.textMuted, "Showing the first 300 matches.");
    const dnd::Monster* selected = FindMonster(s.monsterSelected);
    ImGui::BeginDisabled(!selected);
    if (ui::PrimaryButton(ICON_FA_PLUS "  Add to encounter") && selected) {
        addMonster(ctx, *selected, s.monsterCount, s.rollHp);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    if (selected) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s: AC %d, HP %d (%s), init %+d", selected->name.c_str(), selected->armorClass,
                           selected->hitPoints, selected->hitDice.c_str(), selected->initiativeBonus);
    }
}

void DrawAddMonsterPopup(EncounterPageState& s, ToolContext& ctx) {
    if (!ImGui::BeginPopup("add_monster")) return;
    const char* tabs[] = {ICON_FA_DRAGON "  Bestiary", ICON_FA_SCROLL "  Vault stat blocks"};
    const bool vault = vaultStore().ready();
    if (!vault) s.monsterTab = 0;
    if (vault) {
        ui::SegmentedControl("monster_tab", tabs, 2, &s.monsterTab);
        ImGui::SameLine(0, 24);
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ui::InputInt("How many", &s.monsterCount);
    s.monsterCount = std::clamp(s.monsterCount, 1, 20);
    ImGui::SameLine(0, 16);
    int hpMode = s.rollHp ? 1 : 0;
    const char* modes[] = {"Average HP", ICON_FA_DICE "  Roll HP"};
    if (ui::SegmentedControl("hp_mode", modes, 2, &hpMode)) s.rollHp = hpMode == 1;
    ui::Tooltip("Average uses the stat block's HP; Roll rolls its hit dice for each monster");
    ImGui::Separator();
    if (s.monsterTab == 1)
        DrawStatblockPicker(s, ctx);
    else
        DrawBestiaryPicker(s, ctx);
    ImGui::EndPopup();
}

void DrawNotePanel(EncounterPageState& s, ToolContext& ctx) {
    if (s.notePanel.empty() || !vaultStore().ready()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    const dnd::VaultNote* note = vault.find(s.notePanel);
    if (!note) {
        s.notePanel.clear();
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26, ImGui::GetFontSize() * 30), ImGuiCond_FirstUseEver);
    bool open = true;
    const std::string title = std::string(ICON_FA_NOTE_STICKY "  ") + note->title + "###encounter_note";
    if (ImGui::Begin(title.c_str(), &open)) {
        if (ImGui::SmallButton(ICON_FA_BOOK_OPEN "  Open in Notes")) OpenNoteInBrowser(ctx, note->path);
        ImGui::Separator();
        MarkdownContext md;
        md.vault = &vault;
        md.notePath = note->path;
        md.rng = &ctx.rng;
        md.openNote = [&s](const std::string& path) { s.notePanel = path; };
        md.customBlock = [](const std::string& language, const std::string& code) {
            return language == "statblock" && DrawStatblockCard(code);
        };
        if (const auto text = vault.text(note->path)) RenderMarkdown(dnd::Note::parse(*text).body, md);
    }
    ImGui::End();
    if (!open) s.notePanel.clear();
}

// "Goblin 2" -> "Goblin 3"; "Ogre" -> "Ogre 2".
std::string nextName(const std::string& name) {
    std::size_t digits = name.size();
    while (digits > 0 && std::isdigit(static_cast<unsigned char>(name[digits - 1]))) --digits;
    if (digits < name.size() && digits > 0 && name[digits - 1] == ' ')
        return name.substr(0, digits) + std::to_string(std::stoi(name.substr(digits)) + 1);
    return name + " 2";
}

// The HP box: a plain number, or a dice formula. nullopt if it's neither.
std::optional<int> fixedHp(const std::string& text) {
    const std::string t = dnd::trim(text);
    if (t.empty() || t.size() > 6 ||
        !std::all_of(t.begin(), t.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)); }))
        return std::nullopt;
    return std::max(1, std::stoi(t));
}

bool validHp(const std::string& text) {
    return fixedHp(text) || dnd::DiceExpression::parse(dnd::trim(text)).has_value();
}

void addFromForm(EncounterPageState& s, dnd::Rng& rng) {
    AddForm& f = s.form;
    const int count = f.isPlayer ? 1 : f.quantity;
    const std::optional<int> fixed = fixedHp(f.hp);
    const auto formula = fixed ? std::nullopt : dnd::DiceExpression::parse(dnd::trim(f.hp));
    if (!fixed && !formula) return;
    std::string rolled;
    for (int i = 1; i <= count; ++i) {
        dnd::Combatant c;
        c.name = count > 1 ? f.name + " " + std::to_string(i) : f.name;
        c.initiativeModifier = f.initiativeModifier;
        c.maxHp = c.hp = fixed ? *fixed : std::max(1, formula->roll(rng).total);
        if (!fixed) rolled += (rolled.empty() ? "" : ", ") + std::to_string(c.hp);
        c.armorClass = f.armorClass;
        c.isPlayer = f.isPlayer;
        s.encounter.add(std::move(c));
    }
    s.encounter.sortByInitiative();
    if (!fixed) Toast("Rolled " + dnd::trim(f.hp) + " HP for " + f.name + ": " + rolled, ToastKind::Info);
    f.name.clear();
}

void removeWithUndo(EncounterPageState& s, int id) {
    const int index = s.encounter.indexOf(id);
    if (index < 0) return;
    const dnd::Combatant copy = s.encounter.combatants()[static_cast<std::size_t>(index)];
    s.encounter.remove(id);
    OfferUndo("Removed " + copy.name, [&s, copy, index] {
        const int newId = s.encounter.add(copy);
        const int last = static_cast<int>(s.encounter.combatants().size()) - 1;
        s.encounter.move(s.encounter.indexOf(newId), std::min(index, last));
    });
}

// Adds a saved template's monsters with fresh HP (rolled if "Roll HP" is chosen in the picker).
void addTemplate(EncounterPageState& s, ToolContext& ctx, const dnd::SavedEncounter& t) {
    int added = 0;
    for (dnd::Combatant c : dnd::templateCombatants(t.combatants)) {
        if (c.isLair) {
            s.encounter.addLair(c.name);
            continue;
        }
        if (s.rollHp)
            if (const dnd::Monster* m = FindMonster(c.monster))
                if (const auto dice = dnd::DiceExpression::parse(m->hitDice))
                    c.maxHp = c.hp = std::max(1, dice->roll(ctx.rng).total);
        s.encounter.add(c);
        ++added;
    }
    s.encounter.sortByInitiative();
    logEvent(s, "Added template " + t.name);
    Toast("Added " + std::to_string(added) + " combatants from \"" + t.name + "\"", ToastKind::Success);
}

void DrawTemplatePopup(EncounterPageState& s, ToolContext& ctx) {
    if (!ImGui::BeginPopup("add_template")) return;
    const auto& encounters = campaigns().encounters;
    bool any = false;
    for (std::size_t i = 0; i < encounters.size(); ++i) {
        const auto& t = encounters[i];
        if (t.status != "template") continue;
        any = true;
        ImGui::PushID(static_cast<int>(i));
        int xp = 0;
        for (const auto& c : t.combatants) xp += c.xp;
        const std::string label = t.name + "   (" + std::to_string(t.combatants.size()) + " combatants" +
                                  (xp > 0 ? ", " + std::to_string(xp) + " XP" : "") + ")";
        if (ui::Selectable(label.c_str())) {
            addTemplate(s, ctx, t);
            ImGui::CloseCurrentPopup();
        }
        ImGui::PopID();
    }
    if (!any) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
        ImGui::TextColored(palette().textMuted, "No templates yet. Use \"Save to campaign\" with \"As a template\" "
                                                "to save the current monsters.");
        ImGui::PopTextWrapPos();
    }
    ImGui::EndPopup();
}

} // namespace MyApp::enc
