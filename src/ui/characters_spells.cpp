// Characters page: the Spells tab and the Manage spells sidebar.

#include "ui/characters_page_internal.h"

#include "core/text.h"
#include "ui/monsters.h"
#include "ui/reference_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>

namespace MyApp::chars {

// The first dice of a spell's text: "{@damage 8d6}" / "{@dice 1d8}" -> "8d6".
std::string firstDice(const std::vector<dnd::EntryNode>& nodes) {
    for (const auto& n : nodes) {
        for (const char* tag : {"{@damage ", "{@dice "}) {
            const auto at = n.text.find(tag);
            if (at != std::string::npos) {
                const auto start = at + std::string(tag).size();
                const auto end = n.text.find_first_of("|}", start);
                if (end != std::string::npos) return n.text.substr(start, end - start);
            }
        }
        if (auto inner = firstDice(n.children); !inner.empty()) return inner;
    }
    return "";
}

bool mentions(const std::vector<dnd::EntryNode>& nodes, const char* text) {
    for (const auto& n : nodes)
        if (dnd::containsIgnoreCase(n.text, text) || mentions(n.children, text)) return true;
    return false;
}

// Logs the cast and rolls its attack and first dice (the slot is already spent).
void castRolls(const dnd::Character& c, const dnd::CharacterSpell& spell, int slotLevel,
               std::vector<std::string>* playerRolls) {
    const std::string cast = spell.name + (slotLevel > 0 ? " (level " + std::to_string(slotLevel) + ")" : "");
    PushHistory(kPage, ICON_FA_WAND_SPARKLES, "Spell", c.name + " casts " + cast);
    if (playerRolls) {
        playerRolls->push_back("Cast " + cast);
        LogCombatEvent(c.name + " casts " + cast);
    }
    const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell));
    if (!entry) return;
    if (mentions(entry->body, "spell attack")) roll(c, spell.name + " attack", d20(c.spellAttackBonus()), playerRolls);
    // Upcasting and cantrip scaling: Fireball with a 4th-level slot rolls 9d6, Fire Bolt at level 5 2d10.
    if (const std::string dice =
            dnd::scaledSpellDice(firstDice(entry->body), dnd::spellScaling(dnd::nodesMarkdown(entry->body)),
                                 spell.level, slotLevel > 0 ? slotLevel : spell.level, c.level());
        !dice.empty())
        roll(c, spell.name, dice, playerRolls);
}

void castSpell(SheetState& s, dnd::Character& c, const dnd::CharacterSpell& spell, int slotLevel, int freeIndex) {
    if (freeIndex >= 0) { // without a slot: spends one of its uses or one from its resource
        const bool limited = dnd::spellUsesLeft(c, spell) >= 0;
        if (!dnd::castWithoutSlot(c, static_cast<std::size_t>(freeIndex))) {
            Toast("No uses of " + spell.name + " left", ToastKind::Warning);
            return;
        }
        if (limited) markDirty(s);
        slotLevel = spell.level;
    } else if (slotLevel > 0) {
        if (!dnd::spendSpellSlot(c, slotLevel)) {
            Toast("No level " + std::to_string(slotLevel) + " slots left", ToastKind::Warning);
            return;
        }
        markDirty(s);
    }
    if (spellRow(s, c, spell.name, dnd::spellEdition(c, spell)).concentration && c.concentration != spell.name) {
        if (!c.concentration.empty()) Toast(c.name + " stops concentrating on " + c.concentration, ToastKind::Info);
        dnd::endConcentration(c);
        c.concentration = spell.name;
        markDirty(s);
    }
    offerEffects(s, c, spell.name);
    castRolls(c, spell, slotLevel);
}

// Editing a spell's slotless casts: its own uses and rest, or a limited-use feature it spends from.
void drawSpellUsesPopup(SheetState& s, dnd::Character& c, dnd::CharacterSpell& spell) {
    if (!ImGui::BeginPopup("spell_uses")) return;
    ImGui::TextDisabled("Casting %s without a slot", spell.name.c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    if (ui::InputInt("Own uses", &spell.uses)) {
        spell.uses = std::clamp(spell.uses, 0, 99);
        spell.used = std::min(spell.used, spell.uses);
        if (spell.uses > 0) spell.resource.clear();
        markDirty(s);
    }
    if (spell.uses > 0 && ImGui::Checkbox("Back on a short rest", &spell.shortRest)) markDirty(s);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::BeginCombo("Or spends from", spell.resource.empty() ? "Nothing" : spell.resource.c_str())) {
        if (ui::Selectable("Nothing", spell.resource.empty())) {
            spell.resource.clear();
            markDirty(s);
        }
        for (const auto& r : c.resources)
            if (ui::Selectable(r.name.c_str(), spell.resource == r.name)) {
                spell.resource = r.name;
                spell.uses = spell.used = 0;
                markDirty(s);
            }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Neither: casting it without a slot is unlimited.");
    ImGui::EndPopup();
}

bool hasSlotLevel(const dnd::Character& c, int level) {
    return level >= 1 && level <= 9 &&
           (c.slotsMax[static_cast<std::size_t>(level - 1)] > 0 || (c.pactLevel == level && c.pactSlots > 0));
}

void drawCastControl(SheetState& s, dnd::Character& c, std::size_t idx, int at) {
    auto& spell = c.spells[idx];
    if (spell.level == 0) {
        if (ImGui::SmallButton("Cast")) castSpell(s, c, spell, 0);
        return;
    }
    at = std::max(at, spell.level);
    // Casting without a slot (its own uses or a linked resource) only on the spell's own level's row.
    const int poolLeft = at == spell.level ? dnd::spellUsesLeft(c, spell) : -1;
    if (at != spell.level) {
    } else if (spell.uses > 0) {
        for (int u = 0; u < spell.uses; ++u) {
            ImGui::PushID(u);
            bool on = u >= spell.used;
            if (ImGui::Checkbox("##use", &on)) {
                spell.used = on ? u : u + 1;
                markDirty(s);
            }
            ui::Tooltip(spell.shortRest ? "Uses without a slot, back on a short rest"
                                        : "Uses without a slot, back on a long rest");
            ImGui::PopID();
            ImGui::SameLine(0, 2);
        }
        ImGui::SameLine();
    } else if (const dnd::CharacterResource* r = dnd::spellResource(c, spell)) {
        ImGui::TextDisabled("%s %d/%d", r->name.c_str(), r->max - r->used, r->max);
        ui::Tooltip("Casts without a slot spend from this");
        ImGui::SameLine();
    }
    const auto freeButton = [&](const char* label) {
        ImGui::BeginDisabled(poolLeft == 0);
        if (ImGui::SmallButton(label)) castSpell(s, c, spell, 0, static_cast<int>(idx));
        ImGui::EndDisabled();
        ui::Tooltip(("Cast without a spell slot (" + std::to_string(poolLeft) + " left)").c_str());
    };
    if (!hasSlotLevel(c, at)) { // no slot of this level (a spell from a feat or species): without one
        if (poolLeft >= 0) {
            freeButton("Cast");
            return;
        }
        ImGui::BeginDisabled();
        ImGui::SmallButton("Cast");
        ImGui::EndDisabled();
        ui::Tooltip(("No level " + std::to_string(at) + " spell slots").c_str());
        return;
    }
    const auto i = static_cast<std::size_t>(at - 1);
    const int left = c.slotsMax[i] - c.slotsUsed[i] + (c.pactLevel == at ? c.pactSlots - c.pactUsed : 0);
    ImGui::BeginDisabled(left <= 0);
    if (ImGui::SmallButton("Cast")) castSpell(s, c, spell, at);
    ImGui::EndDisabled();
    ui::Tooltip(("Spends a level " + std::to_string(at) + " spell slot (" + std::to_string(left) + " left)").c_str());
    if (poolLeft >= 0) {
        ImGui::SameLine();
        freeButton("Free");
    }
}

// The spells table's columns for one spell (cached; empty until the 5etools data has it).
const SheetState::SpellRow& spellRow(SheetState& s, const dnd::Character& c, const std::string& name, int edition) {
    if (edition == 0) edition = c.edition;
    const std::string key = name + "|" + std::to_string(edition);
    auto it = s.spellRows.find(key);
    if (it != s.spellRows.end() && it->second.found) return it->second;
    SheetState::SpellRow row;
    if (const dnd::RefEntry* e = FindReferenceEntry(dnd::RefKind::Spell, name, edition)) {
        row.found = true;
        for (const auto& [k, v] : e->facts) {
            if (k == "Casting Time") row.time = v;
            if (k == "Range") row.range = v;
            if (k == "Duration") {
                row.duration = v;
                row.concentration = v.find("Concentration") != std::string::npos;
            }
            if (k == "Components") row.components = v;
        }
        if (const auto r = e->filters.find("ritual"); r != e->filters.end()) row.ritual = r->second == "Yes";
        if (const auto school = e->filters.find("school"); school != e->filters.end()) row.school = school->second;
        row.attack = mentions(e->body, "spell attack");
        static const std::pair<const char*, const char*> saves[] = {
            {"Strength saving throw", "STR"},     {"Dexterity saving throw", "DEX"},
            {"Constitution saving throw", "CON"}, {"Intelligence saving throw", "INT"},
            {"Wisdom saving throw", "WIS"},       {"Charisma saving throw", "CHA"}};
        for (const auto& [text, ability] : saves)
            if (row.save.empty() && mentions(e->body, text)) row.save = ability;
        row.dice = firstDice(e->body);
        row.scaling = dnd::spellScaling(dnd::nodesMarkdown(e->body));
    }
    return s.spellRows[key] = row;
}

// "V, S, M (a pinch of salt)" -> "V S M" (the material's text has commas too: only the parts' first letters).
std::string componentsShort(const SheetState::SpellRow& row) {
    std::string shortForm;
    std::size_t at = 0;
    while (at < row.components.size()) {
        const char letter = row.components[at];
        const bool part =
            (letter == 'V' || letter == 'S' || letter == 'M') &&
            (at + 1 == row.components.size() || row.components[at + 1] == ',' || row.components[at + 1] == ' ');
        if (part) shortForm += (shortForm.empty() ? "" : " ") + std::string(1, letter);
        if (letter == 'M') break; // the material comes last (before R, which isn't shown)
        const auto comma = row.components.find(", ", at);
        if (comma == std::string::npos) break;
        at = comma + 2;
    }
    return shortForm;
}

// What DrawSpellBadges takes on a line after other text.
float spellBadgesWidth(const SheetState::SpellRow& row) {
    const float gap = ImGui::GetFontSize() * 0.5f;
    float width = 0;
    if (row.concentration) width += gap + ImGui::CalcTextSize("[C]").x;
    if (row.ritual) width += gap + ImGui::CalcTextSize("[R]").x;
    const std::string components = componentsShort(row);
    if (!components.empty()) width += gap + ImGui::CalcTextSize(components.c_str()).x;
    return width;
}

// Concentration and Ritual badges and the components (the material on hover).
void DrawSpellBadges(const SheetState::SpellRow& row, bool sameLine) {
    const Palette& p = palette();
    const auto badge = [&](const char* text, const ImVec4& color, const char* tip) {
        if (sameLine) ui::FlowSameLine(ImGui::CalcTextSize(text).x, ImGui::GetFontSize() * 0.5f);
        sameLine = true;
        ImGui::TextColored(color, "%s", text);
        ui::Tooltip(tip);
    };
    if (row.concentration) badge("[C]", p.info, "Concentration");
    if (row.ritual) badge("[R]", p.accent, "Ritual: can be cast in 10 more minutes without a slot");
    const std::string shortForm = componentsShort(row);
    if (!shortForm.empty()) badge(shortForm.c_str(), p.textMuted, ("Components: " + row.components).c_str());
}

// View mode: a table per level with its slots in the header row.
void DrawSpellTable(SheetState& s, dnd::Character& c, ToolContext& /*ctx*/) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const int attack = c.spellAttackBonus();
    const ImGuiID castKey = ui::MeasureKey("##cast_column"); // the Cast column, sized to what it holds (#312)
    if (!c.spellcastingAbility.empty()) {
        ImGui::TextColored(p.textMuted, "Spell attack");
        ImGui::SameLine();
        if (ui::FramedButton(signedText(attack).c_str(), "##spellattack", em * 2.6f))
            roll(c, "Spell attack", d20(attack));
        ui::Tooltip((std::string("Roll a spell attack") + kAdvantageTip).c_str());
        ImGui::SameLine(0, em);
        ImGui::TextColored(p.textMuted, "Save DC");
        ImGui::SameLine();
        ImGui::Text("%d", 8 + attack);
        ImGui::SameLine(0, em);
        ImGui::TextColored(p.textMuted, "Ability %s", upper(c.spellcastingAbility).c_str());
    }
    if (c.spells.size() > 8) {
        if (!c.spellcastingAbility.empty()) ui::FlowSameLine(em * 14, em * 2);
        ui::SearchBox("##spellsearch", s.spellSearch, "Search spells...", em * 14);
    }
    if (!c.spells.empty() || !c.spellcastingAbility.empty()) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_BOOK_OPEN " Manage spells"), em * 2);
        if (ui::Button(ICON_FA_BOOK_OPEN " Manage spells")) {
            s.manageSpells = !s.manageSpells;
            s.detailKind.clear();
        }
        ui::Tooltip("Prepare, learn and remove spells from the class lists (both editions), like D&D Beyond");
    }
    if (!c.spells.empty()) {
        const char* label = ICON_FA_PRINT " Print cards";
        ui::FlowSameLine(ui::ButtonWidth(label));
        ImGui::BeginDisabled(!CanPrintCards());
        if (ui::Button(label)) ImGui::OpenPopup("print_spell_cards");
        ImGui::EndDisabled();
        ui::Tooltip("The spells as printable cards (PDF), 2.5 x 3.5 in, nine to a page");
        if (ImGui::BeginPopup("print_spell_cards")) {
            const auto ready = [&c](const dnd::CharacterSpell& sp) {
                return sp.level == 0 || sp.prepared || sp.alwaysPrepared || dnd::spellCasterKind(c, sp) == "known";
            };
            const auto count = static_cast<int>(std::count_if(c.spells.begin(), c.spells.end(), ready));
            int pick = -1;
            if (ImGui::MenuItem(("All spells (" + std::to_string(c.spells.size()) + ")").c_str())) pick = 0;
            if (ImGui::MenuItem(("Prepared only (" + std::to_string(count) + ")").c_str(), nullptr, false, count > 0))
                pick = 1;
            ui::Tooltip("Cantrips, prepared and always-prepared spells (all of a known caster's spells)");
            if (pick >= 0) {
                std::vector<const dnd::CharacterSpell*> list;
                for (const auto& sp : c.spells)
                    if (pick == 0 || ready(sp)) list.push_back(&sp);
                std::stable_sort(list.begin(), list.end(), [](const auto* a, const auto* b) {
                    return a->level != b->level ? a->level < b->level : dnd::toLower(a->name) < dnd::toLower(b->name);
                });
                std::vector<dnd::PrintCard> cards;
                cards.reserve(list.size());
                for (const auto* sp : list)
                    cards.push_back(dnd::cardFromCharacterSpell(
                        c, *sp, FindReferenceEntry(dnd::RefKind::Spell, sp->name, dnd::spellEdition(c, *sp))));
                PrintCards(std::move(cards), c.name + " spells");
            }
            ImGui::EndPopup();
        }
    }
    // Only what can be cast: cantrips, prepared and always-prepared spells, a known caster's spells.
    // The rest (a Wizard's unprepared spellbook) lives in Manage spells.
    const auto shown = [&s, &c](const dnd::CharacterSpell& sp) {
        const bool ready = sp.level == 0 || sp.prepared || sp.alwaysPrepared || dnd::spellCasterKind(c, sp) == "known";
        return ready && (s.spellSearch.empty() || dnd::containsIgnoreCase(sp.name, s.spellSearch));
    };
    std::vector<int> levels;
    levels.reserve(c.spells.size() + 9);
    for (const auto& sp : c.spells)
        if (shown(sp)) levels.push_back(sp.level);
    for (int i = 0; i < 9; ++i)
        if (c.slotsMax[static_cast<std::size_t>(i)] > 0 || (c.pactSlots > 0 && c.pactLevel == i + 1))
            levels.push_back(i + 1);
    std::sort(levels.begin(), levels.end());
    levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
    for (const int level : levels) {
        ImGui::PushID(level);
        ImGui::Spacing();
        ui::SectionLabel(level == 0 ? "Cantrips" : ("Level " + std::to_string(level)).c_str());
        if (level > 0) {
            const auto i = static_cast<std::size_t>(level - 1);
            if (c.slotsMax[i] > 0) {
                ImGui::SameLine(em * 6);
                DrawResourcePips(s, c.slotsMax[i], c.slotsUsed[i], "slots");
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "slots");
            }
            if (c.pactSlots > 0 && c.pactLevel == level) {
                ImGui::SameLine(0, em);
                DrawResourcePips(s, c.pactSlots, c.pactUsed, "pact");
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, "pact");
            }
        }
        // Its own spells, then (#495) each lower-level spell that gets stronger with a higher slot, as D&D Beyond
        // lists them: the dice scaled to this level, and Cast spends this level's slot.
        std::vector<std::size_t> rows;
        for (std::size_t idx = 0; idx < c.spells.size(); ++idx)
            if (c.spells[idx].level == level && shown(c.spells[idx])) rows.push_back(idx);
        if (level > 0 && hasSlotLevel(c, level))
            for (std::size_t idx = 0; idx < c.spells.size(); ++idx) {
                const auto& sp = c.spells[idx];
                if (sp.level > 0 && sp.level < level && shown(sp) &&
                    spellRow(s, c, sp.name, dnd::spellEdition(c, sp)).scaling.upcast)
                    rows.push_back(idx);
            }
        const bool any = !rows.empty();
        if (any && ImGui::BeginTable("spells", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.4f);
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthStretch, 1.1f);
            ImGui::TableSetupColumn("Range", ImGuiTableColumnFlags_WidthStretch, 1.1f);
            ImGui::TableSetupColumn("Hit / DC", ImGuiTableColumnFlags_WidthStretch, 0.9f);
            ImGui::TableSetupColumn("Effect", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ui::MeasuredWidth(castKey, em * 3.2f));
            ImGui::TableHeadersRow();
            for (const std::size_t idx : rows) {
                auto& spell = c.spells[idx];
                const bool up = spell.level < level, legacy = dnd::spellEdition(c, spell) == 2014 && c.edition == 2024;
                const auto& row = spellRow(s, c, spell.name, dnd::spellEdition(c, spell));
                ImGui::PushID(static_cast<int>(idx));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const int spellEd = dnd::spellEdition(c, spell);
                const bool open = s.detailKind == "spell" && s.detailName == spell.name && s.detailEdition == spellEd &&
                                  std::max(s.detailLevel, spell.level) == level;
                if (ui::FitSelectable(spell.name + "##name", open, ImGuiSelectableFlags_AllowOverlap)) {
                    // Another level's row of the open spell switches its level; its own row closes it.
                    if (s.detailKind != "spell" || s.detailName != spell.name || s.detailEdition != spellEd || open)
                        OpenDetails(s, "spell", spell.name, spellEd);
                    s.detailLevel = level;
                }
                bool line = false;
                if (up) {
                    ui::FitTextColored(p.textMuted, "Upcast from level " + std::to_string(spell.level));
                    if (!row.scaling.higher.empty()) ui::Tooltip(row.scaling.higher.c_str());
                } else if (!spell.source.empty() || !row.school.empty()) {
                    const float legacyWidth = legacy ? ImGui::CalcTextSize("\xc2\xb7 Legacy").x + em * 0.5f : 0.0f;
                    ui::FitTextColored(p.textMuted,
                                       row.school + (row.school.empty() || spell.source.empty() ? "" : " \xc2\xb7 ") +
                                           spell.source,
                                       ImGui::GetContentRegionAvail().x - legacyWidth - spellBadgesWidth(row));
                    line = true;
                }
                if (legacy && !up) {
                    if (line) ImGui::SameLine(0, em * 0.5f);
                    ImGui::TextColored(p.textMuted, "\xc2\xb7 Legacy");
                    ui::Tooltip("A 2014 spell (D&D Beyond calls these Legacy)");
                    line = true;
                }
                if (!up) DrawSpellBadges(row, line);
                ImGui::TableNextColumn();
                ui::FitTextColored(p.textMuted, row.time);
                ImGui::TableNextColumn();
                ui::FitTextColored(p.textMuted, dnd::spellRangeWithFeats(c, row.range, row.attack));
                ImGui::TableNextColumn();
                const int spAttack = dnd::spellAttackBonusFor(c, spell);
                if (row.attack) {
                    if (ui::FramedButton(signedText(spAttack).c_str(), "##hit", em * 2.6f))
                        roll(c, spell.name + " attack", d20(spAttack));
                } else if (!row.save.empty()) {
                    ImGui::Text("%s %d", row.save.c_str(), 8 + spAttack);
                }
                ImGui::TableNextColumn();
                if (!row.dice.empty()) {
                    const std::string dice =
                        dnd::scaledSpellDice(row.dice, row.scaling, spell.level, std::max(level, 1), c.level());
                    if (ui::FramedButton(dice.c_str(), "##fx"))
                        roll(c, spell.name + (up ? " (level " + std::to_string(level) + ")" : ""), dice);
                }
                ImGui::TableNextColumn();
                {
                    std::string notes = row.duration;
                    if (notes.rfind("Concentration, up to ", 0) == 0) notes = "C, " + notes.substr(21);
                    if (!spell.notes.empty()) notes += (notes.empty() ? "" : " \xc2\xb7 ") + spell.notes;
                    ui::FitTextColored(p.textMuted, notes); // one line; the full notes on hover
                }
                ImGui::TableNextColumn();
                ui::BeginMeasured();
                drawCastControl(s, c, idx, level);
                ui::EndMeasured(castKey);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        ImGui::PopID();
    }
    if (c.spells.empty()) ImGui::TextColored(p.textMuted, "No spells.");
}

void DrawSpells(SheetState& s, dnd::Character& c, ToolContext& ctx) {
    if (!s.editing) {
        DrawSpellTable(s, c, ctx);
        return;
    }
    const Palette& p = palette();
    const int attack = c.spellAttackBonus();
    if (!c.spellcastingAbility.empty())
        ImGui::Text("Spell attack %s  \xc2\xb7  Save DC %d  \xc2\xb7  Ability %s", signedText(attack).c_str(),
                    8 + attack, upper(c.spellcastingAbility).c_str());
    if (s.editing) {
        const char* abilities[] = {"None", "STR", "DEX", "CON", "INT", "WIS", "CHA"};
        int current = 0;
        for (std::size_t i = 0; i < 6; ++i)
            if (c.spellcastingAbility == dnd::kAbilityKeys[i]) current = static_cast<int>(i) + 1;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ImGui::Combo("Spellcasting ability", &current, abilities, 7)) {
            c.spellcastingAbility = current == 0 ? "" : dnd::kAbilityKeys[static_cast<std::size_t>(current - 1)];
            markDirty(s);
        }
    }
    // Slots
    for (std::size_t i = 0; i < 9; ++i) {
        if (s.editing) {
            ImGui::PushID(static_cast<int>(i));
            if (EditInt(("Level " + std::to_string(i + 1) + " slots").c_str(), c.slotsMax[i], 0, 9)) markDirty(s);
            ImGui::PopID();
            continue;
        }
        if (c.slotsMax[i] == 0) continue;
        ImGui::Text("Level %zu", i + 1);
        DrawResourcePips(s, c.slotsMax[i], c.slotsUsed[i], ("slot" + std::to_string(i)).c_str());
        ImGui::SameLine(0, 18);
    }
    if (c.pactSlots > 0 && !s.editing) {
        ImGui::Text("Pact (level %d)", c.pactLevel);
        DrawResourcePips(s, c.pactSlots, c.pactUsed, "pact");
    }
    if (!s.editing) ImGui::NewLine();

    // Spells by level
    std::vector<int> order(c.spells.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&c](int a, int b) {
        return c.spells[static_cast<std::size_t>(a)].level < c.spells[static_cast<std::size_t>(b)].level;
    });
    int lastLevel = -1, remove = -1;
    for (int idx : order) {
        auto& spell = c.spells[static_cast<std::size_t>(idx)];
        if (spell.level != lastLevel) {
            lastLevel = spell.level;
            ImGui::Spacing();
            ui::SectionLabel(spell.level == 0 ? "Cantrips" : ("Level " + std::to_string(spell.level)).c_str());
        }
        ImGui::PushID(idx);
        // Same columns for every row: a compact "prepared" box (a blank for cantrips), name, class, Cast.
        const float rowX = ImGui::GetCursorPosX();
        const float em = ImGui::GetFontSize();
        if (spell.level > 0 && dnd::spellCasterKind(c, spell) != "known") {
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
            if (ImGui::Checkbox("##prep", &spell.prepared)) markDirty(s);
            ImGui::PopStyleVar();
            ui::Tooltip(spell.alwaysPrepared ? "Always prepared" : "Prepared");
        } else {
            ImGui::Dummy(ImVec2(em, em));
        }
        ImGui::SameLine(rowX + em * 1.6f);
        const bool open = s.openSpell == spell.name;
        if (ui::Selectable((spell.name + "##name").c_str(), open, 0, ImVec2(em * 14, 0)))
            s.openSpell = open ? "" : spell.name;
        ImGui::SameLine(rowX + em * 16.2f);
        ImGui::TextColored(p.textMuted, "%s", spell.source.c_str());
        ImGui::SameLine(rowX + em * 24);
        drawCastControl(s, c, static_cast<std::size_t>(idx));
        if (s.editing) {
            if (spell.level > 0) {
                ImGui::SameLine();
                if (ui::SmallIconButton(ICON_FA_HOURGLASS_HALF, "##uses")) ImGui::OpenPopup("spell_uses");
                ui::Tooltip("Uses without a slot (from a feat or species)");
                drawSpellUsesPopup(s, c, spell);
            }
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = idx;
        }
        if (open) {
            ImGui::Indent();
            if (const dnd::RefEntry* entry =
                    FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell))) {
                if (!entry->subtitle.empty()) ImGui::TextColored(p.textMuted, "%s", entry->subtitle.c_str());
                for (const auto& [k, v] : entry->facts) ImGui::TextWrapped("%s: %s", k.c_str(), v.c_str());
                DrawEntryNodes(ctx, entry->body, c.name);
            } else {
                ui::WrapText(p.textMuted, "No details: load the 5etools data in Settings (or it's homebrew).");
            }
            ImGui::Unindent();
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.spells.erase(c.spells.begin() + remove);
        markDirty(s);
    }
    if (c.spells.empty()) ImGui::TextColored(p.textMuted, "No spells.");
    if (s.editing) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const bool enter = ImGui::InputTextWithHint("##newspell", "Add a spell by name", &s.newSpell,
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ui::Button("Add") || enter) && !dnd::trim(s.newSpell).empty()) {
            dnd::CharacterSpell spell;
            spell.name = dnd::trim(s.newSpell);
            if (const dnd::RefEntry* e =
                    FindReferenceEntry(dnd::RefKind::Spell, spell.name, dnd::spellEdition(c, spell))) {
                spell.name = e->name;
                const auto it = e->filters.find("level");
                if (it != e->filters.end()) spell.level = std::atoi(it->second.c_str());
            }
            spell.prepared = true;
            c.spells.push_back(spell);
            s.newSpell.clear();
            markDirty(s);
        }
    }
}

// Manage spells, D&D Beyond style, in place of the rolls column: the slots; per class the spells on the
// sheet (prepared / known / spellbook, with Unprepare or Delete) and the class list in both editions
// (2014 spells tagged Legacy, with a filter) to Prepare, Learn or copy into the spellbook. A spell's
// name opens its details.
void DrawManageSpells(SheetState& s, dnd::Character& c, ToolContext& ctx, float width) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    ui::BeginPanel("manage_spells", ImVec2(width, 0));
    ui::SectionLabel(ICON_FA_BOOK_OPEN "  Manage spells");
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_XMARK, "Close (back to the rolls)")) s.manageSpells = false;
    std::string slots;
    for (std::size_t i = 0; i < 9; ++i)
        if (c.slotsMax[i] > 0)
            slots += std::to_string(i + 1) + ": " + std::to_string(c.slotsMax[i] - c.slotsUsed[i]) + "/" +
                     std::to_string(c.slotsMax[i]) + "   ";
    if (c.pactSlots > 0)
        slots += "Pact " + std::to_string(c.pactLevel) + ": " + std::to_string(c.pactSlots - c.pactUsed) + "/" +
                 std::to_string(c.pactSlots);
    if (!slots.empty()) ImGui::TextColored(p.textMuted, "Spell slots  %s", slots.c_str());
    static const std::pair<int, const char*> editions[] = {{0, "Both"}, {2024, "2024"}, {2014, "2014 (Legacy)"}};
    for (const auto& [ed, label] : editions) {
        if (ed != 0) ImGui::SameLine();
        ImGui::PushID(ed);
        if (ui::Chip(label, s.manageEdition == ed ? p.accent : p.textMuted)) s.manageEdition = ed;
        ImGui::PopID();
    }
    ui::SearchBox("##managesearch", s.manageQuery, "Search spells...", -1);
    const dnd::ReferenceData* data = LoadedReference();
    if (!data) {
        ui::WrapText(p.textMuted, "Load the 5etools data in Settings for the class spell lists.");
        ui::EndPanel();
        return;
    }
    if (s.classListsAt != data->entries.size()) {
        s.classLists.clear();
        s.classListsAt = data->entries.size();
    }
    const auto listOf = [&](int ed, const std::string& cls) -> const std::vector<dnd::ClassSpell>& {
        const std::string key = std::to_string(ed) + "|" + dnd::toLower(cls);
        auto it = s.classLists.find(key);
        if (it == s.classLists.end()) it = s.classLists.emplace(key, dnd::classSpells(*data, cls, ed)).first;
        return it->second;
    };
    int top = c.pactSlots > 0 ? c.pactLevel : 0;
    for (int l = 1; l <= 9; ++l)
        if (c.slotsMax[static_cast<std::size_t>(l - 1)] > 0) top = std::max(top, l);
    const auto matches = [&s](const std::string& name) {
        return s.manageQuery.empty() || dnd::containsIgnoreCase(name, s.manageQuery);
    };
    bool changed = false;
    // One row: name (opens the details), level, Legacy; then the buttons the caller draws, in a group the caller ends
    // with ui::EndMeasured(manageButtons) (the room for them is the widest group drawn, #312). measure false: the
    // caller draws text there instead and fits it to the room left.
    const ImGuiID manageButtons = ui::MeasureKey("##manage_buttons");
    const auto row = [&](const std::string& id, const std::string& name, int level, int ed, bool measure = true) {
        const std::string key = std::to_string(ed) + "|" + name;
        const bool open = s.manageDetails == key;
        ImGui::PushID(id.c_str());
        // The whole row up to the buttons opens the details; name, then level and Legacy, muted.
        const float x0 = ImGui::GetCursorPosX();
        const float buttons =
            std::max(x0 + em * 6, ImGui::GetContentRegionMax().x - ui::MeasuredWidth(manageButtons, em * 5.6f));
        const ImVec2 start = ImGui::GetCursorScreenPos();
        if (ui::Selectable("##n", open, ImGuiSelectableFlags_AllowOverlap, ImVec2(buttons - x0 - em * 0.4f, 0)))
            s.manageDetails = open ? "" : key;
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(start);
        ImGui::TextUnformatted(name.c_str());
        ImGui::SameLine(0, em * 0.4f);
        ImGui::TextColored(p.textMuted, "%s%s", level == 0 ? "(Cantrip)" : ("(" + std::to_string(level) + ")").c_str(),
                           ed == 2014 ? " Legacy" : "");
        ImGui::SameLine(buttons);
        if (measure) ui::BeginMeasured();
        return open;
    };
    const auto details = [&](const std::string& name, int ed) {
        ImGui::Indent();
        if (const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Spell, name, ed)) {
            if (!entry->subtitle.empty()) ImGui::TextColored(p.textMuted, "%s", entry->subtitle.c_str());
            for (const auto& [k, v] : entry->facts) ImGui::TextWrapped("%s: %s", k.c_str(), v.c_str());
            DrawEntryNodes(ctx, entry->body, c.name);
        } else {
            ImGui::TextColored(p.textMuted, "No details.");
        }
        ImGui::Unindent();
    };
    const auto findSpell = [&c](const std::string& name, int ed) {
        return std::find_if(c.spells.begin(), c.spells.end(), [&](const dnd::CharacterSpell& x) {
            return dnd::equalsIgnoreCase(x.name, name) && dnd::spellEdition(c, x) == ed;
        });
    };
    int removeAt = -1;
    std::vector<std::string> classNames;
    classNames.reserve(c.classes.size());
    for (const auto& k : c.classes) classNames.push_back(dnd::toLower(k.name));
    ImGui::BeginChild("manage_body", ImVec2(0, 0));
    for (const auto& k : c.classes) {
        const std::string kind = dnd::casterKind(k.name);
        std::vector<dnd::ClassSpell> list;
        if (s.manageEdition != 2014)
            for (const auto& x : listOf(2024, k.name))
                if (x.edition == 2024) list.push_back(x);
        if (s.manageEdition != 2024)
            for (const auto& x : listOf(2014, k.name)) list.push_back(x);
        std::sort(list.begin(), list.end(), [](const dnd::ClassSpell& a, const dnd::ClassSpell& b) {
            return a.level != b.level ? a.level < b.level : a.name != b.name ? a.name < b.name : a.edition > b.edition;
        });
        const auto ofClass = [&](const dnd::CharacterSpell& x) {
            if (c.classes.size() == 1)
                return x.source.empty() || dnd::equalsIgnoreCase(x.source, k.name) ||
                       std::find(classNames.begin(), classNames.end(), dnd::toLower(x.source)) != classNames.end();
            return dnd::equalsIgnoreCase(x.source, k.name);
        };
        std::vector<std::size_t> mine;
        for (std::size_t i = 0; i < c.spells.size(); ++i)
            if (ofClass(c.spells[i])) mine.push_back(i);
        if (list.empty() && mine.empty()) continue;
        int leveled = 0, prepared = 0;
        for (const std::size_t i : mine)
            if (c.spells[i].level > 0 && !c.spells[i].alwaysPrepared) {
                ++leveled;
                prepared += c.spells[i].prepared ? 1 : 0;
            }
        const int count = kind == "known" ? leveled : prepared;
        const int limit = dnd::classSpellLimit(*data, c, k);
        // At the prepared limit, Prepare is off until one is unprepared (#363).
        const bool full = kind != "known" && limit >= 0 && count >= limit;
        const std::string fullWhy = "You have " + std::to_string(count) + " of " + std::to_string(limit) +
                                    " spells prepared: unprepare one first";
        const auto prepareButton = [&](const char* label) {
            ImGui::BeginDisabled(full);
            const bool clicked = ImGui::SmallButton(label);
            ImGui::EndDisabled();
            if (full && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", fullWhy.c_str());
            return clicked;
        };
        ImGui::PushID(k.name.c_str());
        ImGui::Spacing();
        ui::SectionLabel(k.name.c_str());
        // The player's page adds cantrips and a known caster's spells only on a level-up (#364); the DM adds
        // any here, outside the rules.
        ui::WrapText(
            p.textMuted,
            (std::string(kind == "known"       ? "Knows a set number of spells: learns new ones on a level-up."
                         : kind == "spellbook" ? "Copies spells into the spellbook, prepares from it after a long rest."
                         : kind == "prepared"  ? "Prepares any spell on the class list after a long rest."
                                               : "Learns new spells on a level-up.") +
             " Cantrips come with level-ups. The player's page follows that; Learn and Delete here are outside the "
             "rules."));
        std::string title = std::string(kind == "known"       ? "Known spells"
                                        : kind == "spellbook" ? "Spellbook"
                                                              : "Prepared spells") +
                            " (" + std::to_string(count) + (limit >= 0 ? " / " + std::to_string(limit) : "") + ")";
        if (kind == "spellbook") title += " \xc2\xb7 " + std::to_string(leveled) + " in the book";
        if (limit >= 0 && count > limit) ImGui::PushStyleColor(ImGuiCol_Text, p.warning);
        const bool sheetOpen = ImGui::CollapsingHeader((title + "###sheet").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (limit >= 0 && count > limit) ImGui::PopStyleColor();
        if (sheetOpen) {
            std::sort(mine.begin(), mine.end(), [&c](std::size_t a, std::size_t b) {
                return c.spells[a].level != c.spells[b].level ? c.spells[a].level < c.spells[b].level
                                                              : c.spells[a].name < c.spells[b].name;
            });
            for (const std::size_t i : mine) {
                auto& sp = c.spells[i];
                if (!matches(sp.name)) continue;
                const int ed = dnd::spellEdition(c, sp);
                const bool open = row("m" + std::to_string(i), sp.name, sp.level, ed);
                if (sp.alwaysPrepared) {
                    ImGui::TextColored(p.textMuted, "Always");
                } else if (sp.level == 0 || kind == "known" || kind.empty()) {
                    if (ImGui::SmallButton("Delete")) removeAt = static_cast<int>(i);
                } else if (kind == "spellbook") {
                    if (sp.prepared ? ImGui::SmallButton("Unprepare") : prepareButton("Prepare")) {
                        sp.prepared = !sp.prepared;
                        changed = true;
                    }
                    ImGui::SameLine();
                    if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) removeAt = static_cast<int>(i);
                    ui::Tooltip("Remove from the spellbook");
                } else if (ImGui::SmallButton("Unprepare")) {
                    removeAt = static_cast<int>(i);
                }
                ui::EndMeasured(manageButtons);
                ImGui::PopID();
                if (open) details(sp.name, ed);
            }
            if (mine.empty()) ImGui::TextColored(p.textMuted, "None yet.");
        }
        const char* addTitle = kind == "known"       ? "Learn spells"
                               : kind == "spellbook" ? "Add to the spellbook"
                                                     : "Prepare spells";
        if (!list.empty() && ImGui::CollapsingHeader((std::string(addTitle) + " (" + k.name + " list)###list").c_str(),
                                                     s.manageQuery.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
            int level = -1;
            for (std::size_t n = 0; n < list.size(); ++n) {
                const auto& x = list[n];
                if (x.level > top || !matches(x.name)) continue;
                if (x.level != level) {
                    level = x.level;
                    ImGui::TextColored(p.textMuted, "%s",
                                       level == 0 ? "CANTRIPS" : ("LEVEL " + std::to_string(level)).c_str());
                }
                const auto it = findSpell(x.name, x.edition);
                const bool open = row("l" + std::to_string(n), x.name, x.level, x.edition);
                const auto add = [&](bool prep) {
                    dnd::CharacterSpell spell;
                    spell.name = x.name;
                    spell.level = x.level;
                    spell.source = k.name;
                    spell.edition = x.edition == c.edition ? 0 : x.edition;
                    spell.prepared = prep && x.level > 0;
                    c.spells.push_back(spell);
                    changed = true;
                };
                if (it != c.spells.end() && it->alwaysPrepared) {
                    ImGui::TextColored(p.textMuted, "Always");
                } else if (it != c.spells.end()) {
                    if (kind == "spellbook" && x.level > 0) {
                        if (it->prepared ? ImGui::SmallButton("Unprepare") : prepareButton("Prepare")) {
                            it->prepared = !it->prepared;
                            changed = true;
                        }
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Text, p.danger);
                        if (ImGui::SmallButton(x.level == 0 || kind == "known" ? "Delete" : "Unprepare"))
                            removeAt = static_cast<int>(it - c.spells.begin());
                        ImGui::PopStyleColor();
                    }
                } else if (x.level == 0 || kind == "known" || kind.empty()) {
                    if (ImGui::SmallButton("Learn")) add(true);
                    ui::Tooltip("Outside the rules: players learn this only on a level-up");
                } else if (kind == "spellbook") {
                    if (ImGui::SmallButton("+ Book")) add(false);
                    ui::Tooltip("Copy it into the spellbook");
                } else if (prepareButton("Prepare")) {
                    add(true);
                }
                ui::EndMeasured(manageButtons);
                ImGui::PopID();
                if (open) details(x.name, x.edition);
            }
        }
        ImGui::PopID();
    }
    // Spells from feats, species and items.
    bool otherHeader = false;
    for (std::size_t i = 0; i < c.spells.size(); ++i) {
        const auto& sp = c.spells[i];
        if (sp.source.empty() ||
            std::find(classNames.begin(), classNames.end(), dnd::toLower(sp.source)) != classNames.end() ||
            !matches(sp.name))
            continue;
        if (!otherHeader) {
            ImGui::Spacing();
            ui::SectionLabel("From features");
            otherHeader = true;
        }
        const int ed = dnd::spellEdition(c, sp);
        const bool open = row("o" + std::to_string(i), sp.name, sp.level, ed, false);
        ui::FitTextColored(p.textMuted, sp.alwaysPrepared ? "Always" : sp.source);
        ImGui::PopID();
        if (open) details(sp.name, ed);
    }
    ImGui::EndChild();
    if (removeAt >= 0) {
        c.spells.erase(c.spells.begin() + removeAt);
        changed = true;
    }
    if (changed) markDirty(s);
    ui::EndPanel();
}

} // namespace MyApp::chars
