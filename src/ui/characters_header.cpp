// Characters page: the sheet header (HP, AC, speed, conditions, effects, experience), saves, scores, skills
// and proficiencies.

#include "ui/characters_page_internal.h"

#include "core/character_pdf.h"
#include "core/effect_table.h"
#include "core/own_background.h"
#include "core/text.h"
#include "core/themes.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/ddb_import_dialog.h"
#include "ui/fonts.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <filesystem>

namespace MyApp::chars {

// A condition's rules from the 5etools data ("" when it isn't loaded or has none).
const std::string& conditionRules(SheetState& s, const std::string& name, int edition) {
    const std::string key = name + "|" + std::to_string(edition);
    auto it = s.conditionText.find(key);
    if (it == s.conditionText.end()) {
        const dnd::RefEntry* entry = FindReferenceEntry(dnd::RefKind::Condition, name, edition);
        std::string text = entry ? dnd::nodesMarkdown(entry->body) : "";
        while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
        it = s.conditionText.emplace(key, text).first;
    }
    return it->second;
}

void conditionTooltip(SheetState& s, const std::string& name, int edition) {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return;
    const std::string& text = conditionRules(s, name, edition);
    if (text.empty()) return;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 26, 0));
    ImGui::BeginTooltip();
    ImGui::TextColored(palette().accent, "%s", name.c_str());
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void afterHpChange(SheetState& s, dnd::Character& c, const HpSnapshot& before, int damage) {
    markDirty(s);
    if (damage > 0 && !before.concentration.empty()) {
        if (dnd::checkConcentration(c)) {
            Toast(c.name + " lost concentration on " + before.concentration, ToastKind::Warning);
        } else {
            s.concCheckFor = c.name;
            s.concCheckDc = dnd::concentrationDc(damage);
            c.concentrationSaveDc = s.concCheckDc; // the player's page asks for the save too (#390)
        }
    }
    const int change = (c.hp + c.tempHp) - (before.hp + before.tempHp);
    if (change == 0 && c.tempHp == before.tempHp) return;
    const std::string what = c.tempHp != before.tempHp && c.hp == before.hp
                                 ? std::to_string(c.tempHp) + " temp HP"
                                 : (change > 0 ? "+" : "") + std::to_string(change) + " HP";
    Toast(c.name + ": " + what, ToastKind::Info, [before]() {
        SheetState& st = state();
        for (auto& ch : st.characters)
            if (ch.name == before.name) {
                ch.hp = before.hp;
                ch.tempHp = before.tempHp;
                ch.deathSaveSuccesses = before.successes;
                ch.deathSaveFailures = before.failures;
                ch.concentration = before.concentration;
                if (st.concCheckFor == ch.name) st.concCheckFor.clear();
                st.selected = ch.name;
                markDirty(st);
            }
    });
}

// The fields of an effect, for "+ Effect" and an item's effect (`timed`: rounds, rest and concentration).
void EditEffectFields(dnd::CharacterEffect& e, bool timed) {
    const float w = ImGui::GetFontSize() * 14;
    const auto text = [&](const char* label, std::string& value, const char* hint) {
        ImGui::SetNextItemWidth(w);
        ImGui::InputTextWithHint(label, hint, &value);
    };
    const auto number = [&](const char* label, int& value, int step, int lo, int hi) {
        ImGui::SetNextItemWidth(w);
        ui::InputInt(label, &value, step);
        value = std::clamp(value, lo, hi);
    };
    text("Name", e.name, "Bless");
    text("Source", e.source, "Spell, Feature, Item, Custom");
    number("AC bonus", e.ac, 1, -20, 20);
    number("Speed (ft.)", e.speed, 5, -200, 200);
    number("Speed %", e.speedPercent, 50, 0, 400);
    text("Attack rolls", e.attack, "+1d4");
    text("Damage rolls", e.damage, "+1d6");
    text("Saving throws", e.save, "+1d4");
    text("Ability checks", e.check, "+2");
    text("Advantage on", e.advantage, "attacks, dex saves, checks");
    text("Disadvantage on", e.disadvantage, "attacks, saves");
    text("Resistance to", e.resist, "fire, cold");
    text("Notes", e.notes, "");
    if (ImGui::TreeNode("Ability scores")) {
        static const char* kNames[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
        for (std::size_t i = 0; i < 6; ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            ui::InputInt((std::string(kNames[i]) + " at least").c_str(), &e.abilitySet[i], 0);
            e.abilitySet[i] = std::clamp(e.abilitySet[i], 0, 30);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            ui::InputInt("bonus", &e.abilityBonus[i], 0);
            e.abilityBonus[i] = std::clamp(e.abilityBonus[i], -10, 10);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (!timed) return;
    number("Rounds", e.rounds, 1, 0, 14400);
    int until = e.until == "short" ? 1 : e.until == "long" ? 2 : 0;
    ImGui::SetNextItemWidth(w);
    if (ImGui::Combo("Ends", &until, "When removed\0On a short rest\0On a long rest\0"))
        e.until = until == 1 ? "short" : until == 2 ? "long" : "";
    ImGui::Checkbox("Ends with concentration on a spell of this name", &e.concentration);
}

// A duration in rounds as text: "7 rnd", "10 min", "8 h".
std::string roundsText(int rounds) {
    if (rounds >= 600 && rounds % 600 == 0) return std::to_string(rounds / 600) + " h";
    if (rounds >= 10 && rounds % 10 == 0) return std::to_string(rounds / 10) + " min";
    return std::to_string(rounds) + " rnd";
}

// After casting a spell or using a feature with a built-in effect: offer to apply it (not when it's already on).
void offerEffects(SheetState& s, const dnd::Character& c, const std::string& name) {
    auto found = dnd::builtInEffects(c, name);
    found.erase(std::remove_if(found.begin(), found.end(),
                               [&c](const dnd::CharacterEffect& e) {
                                   return std::any_of(c.effects.begin(), c.effects.end(),
                                                      [&e](const dnd::CharacterEffect& x) { return x.name == e.name; });
                               }),
                found.end());
    if (found.empty()) return;
    s.effectOfferFor = c.name;
    s.effectOffer = std::move(found);
}

// Active effects as chips (x ends one), and "+ Effect" for a custom one: a buff, a curse, a homebrew boon.
// On a row of chips and small buttons: starts a new line when the next one (with this label) won't fit.
void RoomFor(const std::string& label) {
    if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFontSize() * 2.2f)
        ImGui::NewLine();
}

void DrawEffects(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    int remove = -1;
    for (std::size_t i = 0; i < c.effects.size(); ++i) {
        bool closed = false;
        ImGui::PushID(1000 + static_cast<int>(i));
        const auto& e = c.effects[i];
        const std::string chip =
            ICON_FA_WAND_MAGIC_SPARKLES " " + e.name + (e.rounds > 0 ? " " + roundsText(e.rounds) : "");
        RoomFor(chip);
        ui::Chip(chip.c_str(), p.accent, true, &closed);
        ui::Tooltip(dnd::effectSummary(c.effects[i]).c_str());
        ImGui::PopID();
        if (closed) remove = static_cast<int>(i);
        ImGui::SameLine();
    }
    if (remove >= 0) {
        c.effects.erase(c.effects.begin() + remove);
        markDirty(s);
    }
    for (std::size_t i = 0; i < c.items.size(); ++i) { // items' always-on effects (edited in the inventory)
        const auto& item = c.items[i];
        if (!item.effect || !item.equipped || (item.needsAttunement && !item.attuned)) continue;
        ImGui::PushID(3000 + static_cast<int>(i));
        RoomFor(ICON_FA_WAND_MAGIC_SPARKLES " " + item.name);
        ui::Chip((ICON_FA_WAND_MAGIC_SPARKLES " " + item.name).c_str(), p.textMuted, false, nullptr);
        ui::Tooltip(
            (dnd::effectSummary(*item.effect) + "\nFrom an equipped item (change it in the inventory)").c_str());
        ImGui::PopID();
        ImGui::SameLine();
    }
    if (std::any_of(c.effects.begin(), c.effects.end(), [](const dnd::CharacterEffect& e) { return e.rounds > 0; })) {
        if (ImGui::SmallButton(ICON_FA_HOURGLASS_HALF)) ImGui::OpenPopup("pass_time");
        ui::Tooltip("Pass time: count down the effects' durations (outside combat; the encounter tracker counts "
                    "rounds on its own)");
        if (ImGui::BeginPopup("pass_time")) {
            const std::pair<const char*, int> steps[] = {
                {"1 round", 1}, {"1 minute", 10}, {"10 minutes", 100}, {"1 hour", 600}};
            for (const auto& [label, rounds] : steps)
                if (ui::Selectable(label)) {
                    for (const auto& name : dnd::passTime(c, rounds))
                        Toast(c.name + ": " + name + " ended", ToastKind::Info);
                    markDirty(s);
                }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
    }
    if (s.effectOfferFor == c.name && !s.effectOffer.empty()) {
        int apply = -1;
        for (std::size_t i = 0; i < s.effectOffer.size(); ++i) {
            ImGui::PushID(2000 + static_cast<int>(i));
            if (ImGui::SmallButton((ICON_FA_WAND_MAGIC_SPARKLES " Apply " + s.effectOffer[i].name).c_str()))
                apply = static_cast<int>(i);
            ui::Tooltip(dnd::effectSummary(s.effectOffer[i]).c_str());
            ImGui::PopID();
            ImGui::SameLine();
        }
        if (apply >= 0) {
            c.effects.push_back(s.effectOffer[static_cast<std::size_t>(apply)]);
            markDirty(s);
            s.effectOffer.clear();
        }
        if (ImGui::SmallButton("Not now")) s.effectOffer.clear();
        ImGui::SameLine();
    }
    // One button: a window with the common effects (one click applies) and a Custom tab.
    static dnd::CharacterEffect draft;
    RoomFor(ICON_FA_PLUS " Effect");
    if (ImGui::SmallButton(ICON_FA_PLUS " Effect")) {
        draft = dnd::CharacterEffect{};
        draft.source = "Custom";
        ImGui::OpenPopup("add_effect");
    }
    ui::Tooltip("Add an active effect: pick a common one (Bless, Haste, Rage...) or make your own");
    if (ImGui::BeginPopup("add_effect")) {
        const bool full = c.effects.size() >= 50;
        if (ImGui::BeginTabBar("##effect_tabs")) {
            if (ImGui::BeginTabItem("From the list")) {
                const auto table = dnd::effectTable(c);
                if (table.empty()) ImGui::TextColored(palette().textMuted, "No effects in the list.");
                ImGui::BeginChild("##effect_list", ImVec2(ImGui::GetFontSize() * 20, ImGui::GetFontSize() * 18));
                for (std::size_t i = 0; i < table.size(); ++i) {
                    ImGui::PushID(static_cast<int>(i));
                    std::string label = table[i].name;
                    label.append("  (").append(table[i].source).append(")");
                    ImGui::BeginDisabled(full);
                    if (ui::Selectable(label.c_str())) {
                        c.effects.push_back(table[i]);
                        markDirty(s);
                        Toast(c.name + ": " + table[i].name, ToastKind::Success);
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndDisabled();
                    ui::Tooltip(dnd::effectSummary(table[i]).c_str());
                    ImGui::PopID();
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Custom")) {
                EditEffectFields(draft, true);
                ImGui::BeginDisabled(draft.name.empty() || full);
                if (ui::Button(ICON_FA_PLUS " Add")) {
                    c.effects.push_back(draft);
                    markDirty(s);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndDisabled();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::EndPopup();
    }
}

// After damage while concentrating: the save to make, with Roll save and Lost it.
void DrawConcentrationCheck(SheetState& s, dnd::Character& c) {
    if (s.concCheckFor != c.name || c.concentration.empty()) return;
    const Palette& p = palette();
    ImGui::TextColored(p.warning, ICON_FA_BRAIN "  CON save DC %d to keep concentrating on %s", s.concCheckDc,
                       c.concentration.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Roll save")) {
        const int bonus = c.saveBonus(dnd::Con);
        roll(c, "Concentration (DC " + std::to_string(s.concCheckDc) + ")", d20(bonus), nullptr);
        s.concCheckFor.clear();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Lost it")) {
        Toast(c.name + " stops concentrating on " + c.concentration, ToastKind::Info);
        dnd::endConcentration(c);
        s.concCheckFor.clear();
        markDirty(s);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_XMARK "##conc")) s.concCheckFor.clear();
    ui::Tooltip("Dismiss");
}

// XP leveling: progress to the next level, Add XP, and a note once the next level is reached.
void DrawExperience(SheetState& s, dnd::Character& c, float dpi) {
    const Palette& p = palette();
    const int level = c.level();
    const int from = dnd::xpForLevel(level), to = dnd::xpForLevel(level + 1);
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, "Experience");
    ImGui::SameLine(0, 12 * dpi);
    char text[64];
    if (to > 0) {
        std::snprintf(text, sizeof(text), "%d / %d XP", c.experience, to);
        const float fraction =
            std::clamp(static_cast<float>(c.experience - from) / static_cast<float>(to - from), 0.0f, 1.0f);
        ImGui::ProgressBar(fraction, ImVec2(ImGui::GetFontSize() * 10, 0), text);
    } else {
        std::snprintf(text, sizeof(text), "%d XP (level 20)", c.experience);
        ImGui::TextUnformatted(text);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_PLUS " XP")) {
        s.xpAward = 0;
        ImGui::OpenPopup("add_xp");
    }
    ui::Tooltip("Add experience to this character (Award XP on the party overview gives it to everyone)");
    if (ImGui::BeginPopup("add_xp")) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ui::InputInt("##add_xp", &s.xpAward, 50, 500, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ui::PrimaryButton("Add") || enter) {
            c.experience = std::clamp(c.experience + s.xpAward, 0, 10000000);
            markDirty(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (const int reached = dnd::levelForXp(c.experience); reached > level) {
        ImGui::SameLine(0, 12 * dpi);
        ImGui::TextColored(p.accent, ICON_FA_ARROW_UP " Ready for level %d", reached > level + 1 ? reached : level + 1);
        ui::Tooltip("Level up on the player page, or add the level to the classes in Edit");
    }
}

// Opens a name's details in the sidebar (in place of the rolls); the same name again closes it.
void OpenDetails(SheetState& s, const std::string& kind, const std::string& name, int edition) {
    const bool same = s.detailKind == kind && s.detailName == name && s.detailEdition == edition;
    s.detailKind = same ? "" : kind;
    s.detailName = same ? "" : name;
    s.detailEdition = edition;
    s.detailLevel = 0;
    s.detailItem = -1;
    s.detailEditing = false;
    if (!same) s.manageSpells = false;
}
// Whether the last item was clicked on its top part (a tile's label): there it opens the details,
// below it rolls.
bool ClickedTop(float part = 0.36f) {
    if (!ImGui::IsItemClicked()) return false;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    return ImGui::GetIO().MousePos.y < a.y + (b.y - a.y) * part;
}
// Whether the last item was clicked left of `width` from its start (a row's name, not its number).
bool ClickedLeft(float width) {
    return ImGui::IsItemClicked() && ImGui::GetIO().MousePos.x < ImGui::GetItemRectMin().x + width;
}

void DrawCombatNumbers(SheetState& s, dnd::Character& c, float dpi) {
    const Palette& p = palette();
    const ImVec2 tile(ImGui::GetFontSize() * 5.2f, ImGui::GetFontSize() * 3.6f);
    // HP
    ImGui::BeginGroup();
    ui::SectionLabel("Hit points");
    if (ImGui::IsItemClicked()) OpenDetails(s, "rule", "Hit Points");
    // The numbers are on the bar; the label line only carries what the bar doesn't say.
    if (c.maxHpChange != 0 || c.tempHp > 0) {
        ScopedFont small(nullptr, ds::kTextCaption);
        if (c.maxHpChange != 0) {
            ImGui::SameLine();
            ImGui::TextColored(c.maxHpChange > 0 ? p.accent : p.danger, "%+d max", c.maxHpChange);
            ui::Tooltip("A temporary change to max HP (a long rest ends it)");
        }
        if (c.tempHp > 0) {
            ImGui::SameLine();
            ImGui::TextColored(p.info, "+%d temp", c.tempHp);
        }
    }
    const HpSnapshot before{c.name, c.hp, c.tempHp, c.deathSaveSuccesses, c.deathSaveFailures, c.concentration};
    if (c.wildShape) { // the form, with its own HP under 2014 rules
        ImGui::TextColored(palette().accent, ICON_FA_PAW " %s", c.wildShape->name.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Revert")) {
            dnd::endWildShape(c);
            markDirty(s);
        }
        ui::Tooltip("End Wild Shape and return to your normal form");
        if (c.wildShape && c.wildShape->ownHp) {
            if (const int delta = ui::HpBar("form_hp", c.wildShape->hp, c.wildShape->maxHp, ImGui::GetFontSize() * 10);
                delta != 0) {
                if (delta < 0)
                    dnd::damageCharacter(c, -delta);
                else
                    dnd::healCharacter(c, delta);
                afterHpChange(s, c, before, delta < 0 ? -delta : 0);
            }
        }
    }
    if (const int delta = ui::HpBar("sheet_hp", c.hp, c.currentMaxHp(), ImGui::GetFontSize() * 13, true, c.tempHp);
        delta != 0) {
        c.hp = std::clamp(c.hp + delta, 0, c.currentMaxHp());
        afterHpChange(s, c, before, delta < 0 ? -delta : 0);
    }
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
    ui::InputInt("##hp_amount", &s.hpAmount, 0);
    s.hpAmount = std::max(0, s.hpAmount);
    ImGui::SameLine();
    if (ui::Button("Damage")) {
        std::string defense;
        const int taken = dnd::damageAfterDefenses(c, s.hpAmount, "", &defense);
        if (!defense.empty())
            Toast(c.name + ": " + defense + " (" + std::to_string(s.hpAmount) + " → " + std::to_string(taken) + ")",
                  ToastKind::Info);
        dnd::damageCharacter(c, taken); // temp HP, then a 2014 Wild Shape form's own HP
        afterHpChange(s, c, before, taken);
    }
    ui::FlowSameLine(ImGui::CalcTextSize("Heal").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button("Heal")) {
        dnd::healCharacter(c, s.hpAmount);
        afterHpChange(s, c, before, 0);
    }
    ui::FlowSameLine(ImGui::CalcTextSize("Temp").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button("Temp")) {
        c.tempHp = std::max(c.tempHp, s.hpAmount);
        afterHpChange(s, c, before, 0);
    }
    ui::FlowSameLine(ImGui::CalcTextSize("Max HP").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button("Max HP")) {
        s.maxHpChange = c.maxHpChange;
        ImGui::OpenPopup("max_hp_change");
    }
    ui::Tooltip("A temporary change to max HP, like Aid or a max HP reduction");
    if (ImGui::BeginPopup("max_hp_change")) {
        ui::WrapText(p.textMuted, "Temporary change to max HP (Aid: +5, a reduction: -8).\nA long rest ends it.");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ui::InputInt("##max_change", &s.maxHpChange, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "max %d", std::max(1, c.maxHp + s.maxHpChange));
        if (ui::PrimaryButton("Apply") || enter) {
            dnd::setMaxHpChange(c, s.maxHpChange);
            markDirty(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(c.maxHpChange == 0);
        if (ui::Button("End it")) {
            dnd::setMaxHpChange(c, 0);
            markDirty(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    if (s.editing) {
        bool changed = EditInt("Max HP", c.maxHp, 1, 999);
        if (changed) c.hp = std::min(c.hp, c.currentMaxHp());
        changed |= EditInt("Temp HP", c.tempHp, 0, 999);
        if (changed) markDirty(s);
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, 24 * dpi);
    // Below the HP block when fewer than two tiles fit beside it.
    if (ImGui::GetContentRegionAvail().x < tile.x * 2 + ImGui::GetStyle().ItemSpacing.x) ImGui::NewLine();

    // Tiles, wrapping to more rows beside the HP block when the sheet is narrow.
    ImGui::BeginGroup();
    bool firstTile = true;
    const auto tileButton = [&](const char* id, const char* label, const std::string& value, const char* sub,
                                const std::string& what, const std::string& formula, const char* rule,
                                ui::TileShape shape = ui::TileShape::Framed) {
        if (!firstTile) ui::FlowSameLine(tile.x);
        firstTile = false;
        ui::StatTile(id, label, value.c_str(), sub, tile, false, shape);
        if (!formula.empty()) { // the number rolls, the label opens the details
            if (ClickedTop())
                OpenDetails(s, "rule", rule);
            else if (ImGui::IsItemClicked())
                roll(c, what, formula);
            ui::Tooltip(("Roll " + what + (formula.find("d20") != std::string::npos ? kAdvantageTip : "") +
                         "\nClick the name for the details")
                            .c_str());
        } else if (ImGui::IsItemClicked()) {
            OpenDetails(s, "rule", rule);
        }
    };
    const int armorClass = dnd::effectiveArmorClass(c);
    tileButton("t_ac", "AC", std::to_string(armorClass), armorClass != c.armorClass ? "with effects" : "", "", "",
               "Armor Class", ui::TileShape::Shield);
    if (armorClass != c.armorClass && ImGui::IsItemHovered()) ImGui::SetTooltip("AC %d without effects", c.armorClass);
    tileButton("t_init", "Initiative", signedText(c.initiative()), "click to roll", "initiative", d20(c.initiative()),
               "Initiative");
    const int speed = dnd::currentSpeed(c);
    tileButton("t_speed", "Speed", std::to_string(speed), speed != c.speed ? "ft. *" : "ft.", "", "", "Speed");
    if (speed != c.speed && ImGui::IsItemHovered())
        ImGui::SetTooltip("Exhaustion and effects: %d ft. normally", c.speed);
    tileButton("t_prof", "Proficiency", signedText(c.proficiencyBonus()), "", "", "", "Proficiency Bonus");
    // Inspiration, like D&D Beyond (#375): a d20, dim without it and gold with it. A click toggles it; the name opens
    // the rule.
    {
        ui::FlowSameLine(tile.x);
        const bool on = c.inspiration;
        const char* name = c.edition == 2024 ? "Heroic Inspiration" : "Inspiration";
        ui::StatTile("t_insp", "", "", nullptr, tile, on, ui::TileShape::Framed);
        const ImVec2 a = ImGui::GetItemRectMin();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float pad = ImGui::GetFontSize() * 0.3f, base = ImGui::GetStyle().FontSizeBase;
        ImGui::PushFont(fonts().ui, base * 0.85f);
        const float labelW = std::min(ImGui::CalcTextSize(name).x, tile.x - pad * 2);
        ui::DrawFittedText(dl, ImVec2(a.x + (tile.x - labelW) * 0.5f, a.y + tile.y * 0.08f), a.x + tile.x - pad,
                           ImGui::GetColorU32(p.textMuted), name);
        ImGui::PopFont();
        ImGui::PushFont(fonts().ui, base * 1.9f);
        const ImVec2 iconSize = ImGui::CalcTextSize(ICON_FA_DICE_D20);
        dl->AddText(ImVec2(a.x + (tile.x - iconSize.x) * 0.5f, a.y + tile.y * 0.34f),
                    ImGui::GetColorU32(on ? p.accent : ui::WithAlpha(p.textMuted, 0.6f)), ICON_FA_DICE_D20);
        ImGui::PopFont();
        if (ClickedTop()) {
            OpenDetails(s, "rule", "Inspiration");
        } else if (ImGui::IsItemClicked()) {
            c.inspiration = !c.inspiration;
            markDirty(s);
        }
        ui::Tooltip((std::string(on ? "Has " : "No ") + dnd::toLower(name) +
                     (on ? ": click when it's used" : ": click to give it") + "\nClick the name for the rule")
                        .c_str());
    }
    ImGui::EndGroup();
    if (s.editing) {
        bool changed = EditInt("AC", c.armorClass, 0, 40);
        ImGui::SameLine();
        changed |= EditInt("Speed", c.speed, 0, 200);
        int init = c.initiative();
        ImGui::SameLine();
        if (EditInt("Initiative", init, -10, 20)) {
            c.initiativeOverride = init;
            changed = true;
        }
        if (changed) markDirty(s);
    }
}

// Inspiration, exhaustion, conditions and effects, death saves, hit dice (and experience).
void DrawPlayState(SheetState& s, dnd::Character& c, float dpi) {
    const Palette& p = palette();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
    {
        ImGui::BeginGroup();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.exhaustion > 0 ? p.warning : p.textMuted, "Exhaustion %d", c.exhaustion);
        if (ImGui::IsItemClicked()) OpenDetails(s, "rule", "Exhaustion");
        ImGui::SameLine(0, 4);
        ImGui::BeginDisabled(c.exhaustion <= 0);
        if (ImGui::SmallButton("-##exh")) {
            --c.exhaustion;
            markDirty(s);
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0, 2);
        ImGui::BeginDisabled(c.exhaustion >= 6);
        if (ImGui::SmallButton("+##exh")) {
            ++c.exhaustion;
            markDirty(s);
        }
        ImGui::EndDisabled();
        ImGui::EndGroup();
        ui::Tooltip(c.exhaustion > 0 ? dnd::exhaustionEffects(c).c_str()
                                     : "Exhaustion level (a long rest removes one)");
        ImGui::SameLine(0, 18 * dpi);
    }
    if (!c.concentration.empty()) {
        bool closed = false;
        ui::Chip((ICON_FA_BRAIN " " + c.concentration).c_str(), p.info, true, &closed);
        ui::Tooltip("Concentrating (casting another concentration spell, 0 HP or being incapacitated ends it)");
        if (closed) {
            dnd::endConcentration(c);
            markDirty(s);
        }
        ImGui::SameLine();
    }
    int removeCondition = -1;
    for (std::size_t i = 0; i < c.conditions.size(); ++i) {
        bool closed = false;
        ImGui::PushID(static_cast<int>(i));
        RoomFor(c.conditions[i]);
        if (ui::Chip(c.conditions[i].c_str(), p.warning, true, &closed) && !closed)
            OpenDetails(s, "condition", c.conditions[i]);
        conditionTooltip(s, c.conditions[i], c.edition);
        ImGui::PopID();
        if (closed) removeCondition = static_cast<int>(i);
        ImGui::SameLine();
    }
    if (removeCondition >= 0) {
        c.conditions.erase(c.conditions.begin() + removeCondition);
        markDirty(s);
    }
    RoomFor(ICON_FA_PLUS " Condition");
    if (ImGui::SmallButton(ICON_FA_PLUS " Condition")) ImGui::OpenPopup("add_condition");
    if (ImGui::BeginPopup("add_condition")) {
        for (const char* name : dnd::kConditionNames)
            if (std::find(c.conditions.begin(), c.conditions.end(), name) == c.conditions.end() &&
                ui::Selectable(name)) {
                c.conditions.emplace_back(name);
                const std::string spell = c.concentration;
                if (dnd::checkConcentration(c)) Toast(c.name + " lost concentration on " + spell, ToastKind::Warning);
                markDirty(s);
            }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    DrawEffects(s, c);
    DrawConcentrationCheck(s, c);
    // Defenses (D&D Beyond's box): resistances (with effects' and items'), immunities, vulnerabilities.
    {
        const auto join = [](const std::vector<std::string>& list) {
            std::string out;
            for (const auto& v : list) out += (out.empty() ? "" : ", ") + v;
            return out;
        };
        std::string text;
        if (const auto r = dnd::characterDefenses(c, 0); !r.empty()) text += "Resist " + join(r);
        if (!c.immunities.empty())
            text += (text.empty() ? "" : "  \xc2\xb7  ") + std::string("Immune ") + join(c.immunities);
        if (!c.vulnerabilities.empty())
            text += (text.empty() ? "" : "  \xc2\xb7  ") + std::string("Vulnerable ") + join(c.vulnerabilities);
        if (!text.empty()) {
            ImGui::TextColored(p.info, ICON_FA_SHIELD_HALVED "  %s", text.c_str());
            ui::Tooltip("Defenses against damage types (the Damage button takes the amount as entered)");
        }
    }
    if (c.hp == 0) {
        ImGui::SameLine(0, 18 * dpi);
        ImGui::TextColored(p.danger, "Death saves");
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            ImGui::PushID(i);
            bool on = i < c.deathSaveSuccesses;
            if (ImGui::Checkbox("##ok", &on)) {
                c.deathSaveSuccesses = on ? i + 1 : i;
                markDirty(s);
            }
            ImGui::PopID();
        }
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "/");
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            ImGui::PushID(10 + i);
            bool on = i < c.deathSaveFailures;
            if (ImGui::Checkbox("##fail", &on)) {
                c.deathSaveFailures = on ? i + 1 : i;
                markDirty(s);
            }
            ImGui::PopID();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Roll")) roll(c, "death save", d20(0));
    }
    // Hit dice: click a pip to mark it used or back, Reset brings them all back (rests do it too).
    if (!c.classes.empty()) {
        ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.textMuted, "Hit dice");
        bool anyUsed = false;
        for (std::size_t i = 0; i < c.classes.size(); ++i) {
            auto& k = c.classes[i];
            ImGui::SameLine(0, 12 * dpi);
            ImGui::TextUnformatted(
                (c.classes.size() > 1 ? k.name + " d" + std::to_string(k.hitDie) : "d" + std::to_string(k.hitDie))
                    .c_str());
            ImGui::SameLine();
            DrawResourcePips(s, k.level, k.hitDiceUsed, ("hd" + std::to_string(i)).c_str());
            anyUsed |= k.hitDiceUsed > 0;
        }
        ImGui::SameLine(0, 12 * dpi);
        ImGui::BeginDisabled(!anyUsed);
        if (ImGui::SmallButton("Reset##hit_dice")) {
            for (auto& k : c.classes) k.hitDiceUsed = 0;
            markDirty(s);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Bring back every hit die (without resting)");
    }
    if (s.xpLeveling) DrawExperience(s, c, dpi);
}

// Saving throws in their own card: a filled circle for proficiency, click to roll.
void DrawSaves(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    const float em = ImGui::GetFontSize();
    ImGui::Spacing();
    ui::BeginCard("saves", "Saving throws");
    if (ImGui::BeginTable("saves_table", 3, ImGuiTableFlags_SizingStretchSame)) {
        for (std::size_t i = 0; i < 6; ++i) {
            const auto a = static_cast<dnd::Ability>(i);
            ImGui::TableNextColumn();
            ImGui::PushID(static_cast<int>(i));
            bool proficient = c.saveProficient[i];
            if (s.editing) {
                if (ImGui::Checkbox("##saveprof", &proficient)) {
                    c.saveProficient[i] = proficient;
                    markDirty(s);
                }
                ui::Tooltip("Proficient in this saving throw");
                ImGui::SameLine();
            } else {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const ImVec2 centre(at.x + em * 0.35f, at.y + ImGui::GetTextLineHeight() / 2 + 1);
                ImDrawList* draw = ImGui::GetWindowDrawList();
                if (proficient)
                    draw->AddCircleFilled(centre, em * 0.22f, ImGui::GetColorU32(p.accent));
                else
                    draw->AddCircle(centre, em * 0.22f, ImGui::GetColorU32(p.textMuted), 0, 1.2f);
                ImGui::Dummy(ImVec2(em * 0.7f, 0));
                ImGui::SameLine(0, em * 0.3f);
            }
            const std::string label = std::string(names[i]) + "  " + signedText(c.saveBonus(a));
            ImGui::PushStyleColor(ImGuiCol_Text, proficient ? p.text : p.textMuted);
            const bool clicked = ui::Selectable(label.c_str(), false, 0, ImVec2(em * 4.5f, 0));
            if (ClickedLeft(ImGui::CalcTextSize(names[i]).x + em * 0.3f))
                OpenDetails(s, "rule", std::string("Save:") + names[i]);
            else if (clicked && !dnd::saveNotesFor(c, static_cast<int>(i)).empty() && !ImGui::GetIO().KeyShift &&
                     !ImGui::GetIO().KeyCtrl)
                ImGui::OpenPopup("save_note"); // Danger Sense and the like: offer advantage
            else if (clicked)
                roll(c, std::string(names[i]) + " save", d20(c.saveBonus(a)));
            ImGui::PopStyleColor();
            if (ImGui::BeginPopup("save_note")) {
                for (const auto& note : dnd::saveNotesFor(c, static_cast<int>(i)))
                    ImGui::TextColored(p.info, ICON_FA_SHIELD_HALVED "  %s", note.c_str());
                const int bonus = c.saveBonus(a) - s.d20Penalty;
                const std::string b = bonus != 0 ? signedText(bonus) : "";
                if (ui::Button("Advantage")) {
                    roll(c, std::string(names[i]) + " save (advantage)", "2d20kh1" + b);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ui::Button("Normal")) {
                    roll(c, std::string(names[i]) + " save", "1d20" + b);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ui::Button("Disadvantage")) {
                    roll(c, std::string(names[i]) + " save (disadvantage)", "2d20kl1" + b);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ui::Tooltip(
                (std::string("Click the number: saving throw") + kAdvantageTip + "\nClick the name: details").c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    for (const auto& note : c.saveNotes) ImGui::TextColored(p.info, ICON_FA_SHIELD_HALVED "  %s", note.c_str());
    if (s.editing) EditList(s, "Saving throw notes", c.saveNotes);
    ui::EndCard();
}

// The senses box, like D&D Beyond's: each passive score in a box at the start of its row, the character's other
// senses (darkvision...) under them, the title at the bottom. Click a row for the rule.
void DrawSenses(SheetState& s, const dnd::Character& c, float width) {
    const Palette& p = palette();
    ui::BeginCard("senses", nullptr, nullptr, 0.0f, width);
    const std::pair<const char*, int> rows[] = {{"PASSIVE PERCEPTION", c.passivePerception()},
                                                {"PASSIVE INVESTIGATION", c.passiveInvestigation()},
                                                {"PASSIVE INSIGHT", 10 + c.skillBonus("Insight")}};
    const float em = ImGui::GetFontSize(), rowHeight = em * 1.8f, box = em * 2.4f;
    for (const auto& [name, value] : rows) {
        ImGui::PushID(name);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("##sense", ImVec2(w, rowHeight));
        const float h = ui::Ease(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f);
        if (ImGui::IsItemClicked()) { // its own rule: "Passive Insight"
            std::string rule = name;
            for (std::size_t i = 1; i < rule.size(); ++i)
                if (rule[i - 1] != ' ') rule[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(rule[i])));
            OpenDetails(s, "rule", rule);
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float round = rowHeight * 0.5f;
        // The label's pill starts under the box, so the box sits on its rounded end.
        draw->AddRectFilled(ImVec2(at.x + box * 0.5f, at.y + Px(2)), ImVec2(at.x + w, at.y + rowHeight - Px(2)),
                            ImGui::GetColorU32(ui::Mix(p.surfaceSunken, p.surfaceHover, h)), round);
        draw->AddRect(ImVec2(at.x + box * 0.5f, at.y + Px(2)), ImVec2(at.x + w, at.y + rowHeight - Px(2)),
                      ImGui::GetColorU32(p.border), round);
        draw->AddRectFilled(at, ImVec2(at.x + box, at.y + rowHeight), ImGui::GetColorU32(p.surfaceRaised), round);
        draw->AddRect(at, ImVec2(at.x + box, at.y + rowHeight), ImGui::GetColorU32(p.borderStrong), round, 0, 1.5f);
        const std::string number = std::to_string(value);
        {
            ScopedFont font(fonts().bold, 1.0f);
            const ImVec2 size = ImGui::CalcTextSize(number.c_str());
            draw->AddText(ImVec2(at.x + (box - size.x) * 0.5f, at.y + (rowHeight - size.y) * 0.5f),
                          ImGui::GetColorU32(p.text), number.c_str());
        }
        {
            ScopedFont font(fonts().bold, ds::kTextCaption);
            const float x = at.x + box + Px(ds::kSpace2);
            ui::DrawFittedText(draw, ImVec2(x, at.y + (rowHeight - ImGui::GetFontSize()) * 0.5f),
                               at.x + w - Px(ds::kSpace3), ImGui::GetColorU32(p.text), name);
        }
        ui::Tooltip((std::string(name) + ": " + number + "\nClick for the rule").c_str());
        ImGui::PopID();
        ImGui::Dummy(ImVec2(0, Px(2)));
    }
    std::string other;
    for (const auto& v : c.senses) other += (other.empty() ? "" : ", ") + v;
    if (other.empty()) other = "No other senses";
    {
        // Centered when it fits on a line, else wrapped.
        const float w = ImGui::GetContentRegionAvail().x, tw = ImGui::CalcTextSize(other.c_str()).x;
        if (tw < w) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - tw) * 0.5f);
        ui::WrapText(c.senses.empty() ? p.textMuted : p.text, other);
    }
    {
        ScopedFont heading(fonts().heading, 1.05f);
        const char* title = "Senses";
        const float w = ImGui::GetContentRegionAvail().x, tw = ImGui::CalcTextSize(title).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (w - tw) * 0.5f));
        ImGui::TextUnformatted(title);
    }
    ui::EndCard();
}

void DrawScores(SheetState& s, dnd::Character& c) {
    const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    const ImVec2 tile(ImGui::GetFontSize() * 4.6f, ImGui::GetFontSize() * 3.6f);
    for (std::size_t i = 0; i < 6; ++i) {
        const auto a = static_cast<dnd::Ability>(i);
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginGroup();
        const std::string mod = signedText(c.modifier(a));
        ui::StatTile("score", names[i], mod.c_str(), std::to_string(c.score(a)).c_str(), tile);
        if (ClickedTop())
            OpenDetails(s, "rule", std::string("Ability:") + names[i]);
        else if (ImGui::IsItemClicked())
            roll(c, std::string(names[i]) + " check", d20(c.modifier(a)));
        ui::Tooltip(
            (std::string("Click the number: ability check") + kAdvantageTip + "\nClick the name: details").c_str());
        if (s.editing) {
            ImGui::SetNextItemWidth(tile.x);
            if (ui::InputInt("##score", &c.abilities[i], 0)) {
                c.abilities[i] = std::clamp(c.abilities[i], 1, 30);
                markDirty(s);
            }
            ui::Tooltip("The score (base plus species, background and improvements)");
            // D&D Beyond's Other modifier and Override score (#379).
            ImGui::SetNextItemWidth(tile.x);
            if (ui::InputInt("##other", &c.abilityOther[i], 0)) {
                c.abilityOther[i] = std::clamp(c.abilityOther[i], -20, 20);
                markDirty(s);
            }
            ui::Tooltip("Other modifier: added to the score (0 = none)");
            ImGui::SetNextItemWidth(tile.x);
            if (ui::InputInt("##override", &c.abilityOverride[i], 0)) {
                c.abilityOverride[i] = std::clamp(c.abilityOverride[i], 0, 30);
                markDirty(s);
            }
            ui::Tooltip("Override score: the score, whatever else applies (0 = none)");
        }
        ImGui::EndGroup();
        ImGui::PopID();
        if (i < 5) ui::FlowSameLine(tile.x);
    }
}

// Under the HP block and the AC... tiles: the play state rows and the ability scores, with the Senses box beside
// them in the room under the tiles (as on D&D Beyond); in a narrow sheet the box comes after the scores. Then the
// saving throws.
void DrawStatusAndScores(SheetState& s, dnd::Character& c, float dpi) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float em = ImGui::GetFontSize(), gap = Px(ds::kSpace4);
    const float scores = em * 4.6f * 6 + st.ItemSpacing.x * 5;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float minBox = em * 15, maxBox = em * 19;
    if (avail >= scores + gap + minBox) {
        const float box = std::min(maxBox, avail - scores - gap);
        // The left column is a child of fixed width, so the rows wrap before the box.
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::BeginChild("status_column", ImVec2(scores, 0), ImGuiChildFlags_AutoResizeY,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PopStyleVar();
        DrawPlayState(s, c, dpi);
        ImGui::Spacing();
        DrawScores(s, c);
        ImGui::EndChild();
        ImGui::SameLine(0, gap);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + em * 0.2f);
        DrawSenses(s, c, box);
    } else {
        DrawPlayState(s, c, dpi);
        ImGui::Spacing();
        DrawScores(s, c);
        ImGui::Spacing();
        DrawSenses(s, c, std::min(avail, maxBox));
    }
    ImGui::Spacing();
    DrawSaves(s, c);
}

void DrawSkills(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    if (!ImGui::BeginTable("skills", 3, ImGuiTableFlags_SizingStretchSame)) return;
    const auto& skills = dnd::characterSkills();
    for (std::size_t i = 0; i < skills.size(); ++i) {
        if (i % 6 == 0) ImGui::TableNextColumn();
        const auto& info = skills[i];
        const int level = c.skillLevel(info.name), half = c.skillHalf(info.name);
        ImGui::PushID(info.name);
        if (s.editing) {
            // None, half (this skill), proficient, expertise.
            const char* levels[] = {"-", "\xc2\xbd", "P", "E"};
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 3.4f);
            int lv = level > 0 ? level + 1 : 0;
            for (const auto& [n, k] : c.halfSkills)
                if (n == info.name && level == 0) lv = 1;
            if (ImGui::Combo("##lvl", &lv, levels, 4)) {
                const auto named = [&info](const auto& sk) { return sk.first == info.name; };
                c.skills.erase(std::remove_if(c.skills.begin(), c.skills.end(), named), c.skills.end());
                c.halfSkills.erase(std::remove_if(c.halfSkills.begin(), c.halfSkills.end(), named), c.halfSkills.end());
                if (lv == 1) c.halfSkills.emplace_back(info.name, 1);
                if (lv >= 2) c.skills.emplace_back(info.name, lv - 1);
                markDirty(s);
            }
            ImGui::SameLine();
        }
        // Room on the left for D&D Beyond's mark: filled proficient, ringed expertise, half-filled half.
        const std::string label = std::string("     ") + info.name + "  " + signedText(c.skillBonus(info.name));
        ImGui::PushStyleColor(ImGuiCol_Text, level > 0 || half > 0 ? p.text : p.textMuted);
        const bool clicked = ui::Selectable(label.c_str());
        if (ClickedLeft(ImGui::CalcTextSize((std::string("     ") + info.name).c_str()).x))
            OpenDetails(s, "rule", std::string("Skill:") + info.name);
        else if (clicked)
            roll(c, info.name, d20(c.skillBonus(info.name)));
        ui::Tooltip((std::string(level == 2   ? "Expertise. "
                                 : level == 1 ? "Proficient. "
                                 : half       ? "Half proficiency. "
                                              : "") +
                     "Click the number: roll it. Click the name: details")
                        .c_str());
        ImGui::PopStyleColor();
        {
            const float em = ImGui::GetFontSize(), r = em * 0.2f;
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            const ImVec2 mark(a.x + em * 0.55f, (a.y + b.y) / 2);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImU32 accent = ImGui::GetColorU32(p.accent);
            if (level >= 1) draw->AddCircleFilled(mark, r, accent);
            if (level == 2) draw->AddCircle(mark, r + em * 0.14f, accent, 0, 1.5f);
            if (level == 0 && half > 0) {
                draw->PathArcTo(mark, r, 3.14159265f * 0.5f, 3.14159265f * 1.5f);
                draw->PathFillConvex(accent);
                draw->AddCircle(mark, r, accent, 0, 1.2f);
            }
            if (level == 0 && half == 0) draw->AddCircle(mark, r, ImGui::GetColorU32(p.textMuted), 0, 1.2f);
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (s.editing && ImGui::Checkbox("Jack of All Trades (half proficiency on other checks)", &c.jackOfAllTrades))
        markDirty(s);
}

// Proficiencies & Training, like D&D Beyond's panel: always on the main sheet (edited on the Features tab).
void DrawProficiencies(const dnd::Character& c) {
    const Palette& p = palette();
    ui::BeginCard("proficiencies_training", "Proficiencies & Training");
    if (ImGui::BeginTable("prof", 2, ImGuiTableFlags_SizingStretchSame)) {
        const auto line = [&p](const char* label, const std::vector<std::string>& list) {
            ImGui::TableNextColumn();
            ImGui::TextColored(p.textMuted, "%s", label);
            std::string text;
            for (const auto& v : list) text += (text.empty() ? "" : ", ") + v;
            if (text.empty())
                ImGui::TextColored(p.textMuted, "None");
            else
                ImGui::TextWrapped("%s", text.c_str());
        };
        line("Armor", c.armorProficiencies);
        line("Weapons", c.weaponProficiencies);
        line("Tools", c.toolProficiencies);
        line("Languages", c.languages);
        ImGui::EndTable();
    }
    // 2024 Weapon Mastery: the weapons picked and their properties (edited on the Features tab).
    if (const int limit = dnd::masteryLimit(c); c.edition == 2024 && (limit > 0 || !c.masteries.empty())) {
        ImGui::TextColored(p.textMuted, "Weapon Mastery (%d / %d):", static_cast<int>(c.masteries.size()), limit);
        if (c.masteries.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "none picked");
        }
        for (std::size_t i = 0; i < c.masteries.size(); ++i) {
            const std::string& w = c.masteries[i];
            const std::string property = dnd::weaponMasteryProperty(w);
            ImGui::SameLine();
            std::string shown = w;
            if (!property.empty()) shown.append(" (").append(property).append(")");
            if (i + 1 < c.masteries.size()) shown += ",";
            ImGui::TextUnformatted(shown.c_str());
            if (!property.empty()) ui::Tooltip((property + ": " + dnd::masteryRule(property)).c_str());
        }
    }
    ui::EndCard();
}

// The header bar: portrait, name and class line; rests and the sheet's tools on the right.

// Moves a vault note to the vault's .trash folder (like Obsidian's "move to Obsidian trash").
bool moveNoteToVaultTrash(const std::string& relativePath, std::string* error) {
    namespace fs = std::filesystem;
    const fs::path vault = fs::u8path(settings().vaultPath);
    const fs::path from = vault / fs::u8path(relativePath);
    const fs::path trash = vault / ".trash";
    std::error_code ec;
    fs::create_directories(trash, ec);
    fs::path to = trash / from.filename();
    for (int n = 2; fs::exists(to, ec) && n < 1000; ++n)
        to = trash / fs::u8path(from.stem().u8string() + " " + std::to_string(n) + from.extension().u8string());
    fs::rename(from, to, ec);
    if (ec) {
        fs::copy_file(from, to, ec);
        if (!ec) fs::remove(from, ec);
    }
    if (ec && error) *error = ec.message();
    return !ec;
}

// Removing a character: the file, and (if asked) its PC note to the vault's .trash.
void DrawRemoveCharacter(SheetState& s, const dnd::Character& c) {
    if (!ImGui::BeginPopupModal("Remove character###remove_character", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const Palette& p = palette();
    CampaignStore& store = campaigns();
    const dnd::VaultNoteRef* note = nullptr;
    for (const auto& ref : store.pcNotes)
        if (!c.pcNote.empty() && ref.title == c.pcNote) note = &ref;
    ImGui::Text("Remove %s?", c.name.c_str());
    ImGui::TextColored(p.textMuted, "Deletes the character file.");
    if (note)
        ImGui::Checkbox(("Also move the PC note (" + note->relativePath + ") to the vault's .trash").c_str(),
                        &s.removePcNote);
    else
        s.removePcNote = false;
    ImGui::Spacing();
    if (ui::DangerButton("Remove")) {
        std::string error;
        if (s.removePcNote && note && !moveNoteToVaultTrash(note->relativePath, &error))
            Toast("Couldn't move the PC note: " + error, ToastKind::Error);
        else if (s.removePcNote && note)
            Toast("Moved " + note->relativePath + " to the vault's .trash", ToastKind::Info);
        dnd::PartyMember m;
        m.file = c.file;
        store.campaign->removeMember(m);
        store.reload();
        vaultStore().refreshSoon();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// The sheet's look (#425), as the player's Look card has it: a theme ("" = the app's) and custom accent and background.
void DrawLookEditor(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    ui::SectionLabel("Look");
    ui::WrapText(p.textMuted,
                 "How " + c.name + "'s sheet looks, here and on the player's page. Players can change it too.");
    ImGui::Spacing();
    if (ui::ThemeSwatches("look_theme", c.lookTheme, "The app's theme")) markDirty(s);
    ImGui::Spacing();
    ui::SectionLabel("Frame");
    if (ui::FrameSwatches("look_frame", c.lookFrame)) markDirty(s);
    ImGui::Spacing();
    // The background picture (#427): None, then each bundled picture as a small preview.
    ui::SectionLabel("Background picture");
    {
        const float w = ImGui::GetFontSize() * 8.5f, h = ImGui::GetFontSize() * 3.6f;
        int i = 0;
        const auto tile = [&](const std::string& id, const char* name) {
            if (i) ui::FlowSameLine(w);
            ImGui::PushID(i++);
            const bool clicked = ImGui::InvisibleButton("##pic", ImVec2(w, h));
            ImGui::PopID();
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float r = Px(ds::kRadiusMd);
            const Texture pic = id.empty()                   ? Texture{}
                                : dnd::isOwnBackgroundId(id) ? SheetPicture(c)
                                                             : BackgroundTexture(id);
            if (pic.valid()) {
                const float scale = std::max(w / static_cast<float>(pic.width), h / static_cast<float>(pic.height));
                const float u = w / (static_cast<float>(pic.width) * scale),
                            v = h / (static_cast<float>(pic.height) * scale);
                draw->AddImageRounded(pic.id, a, b, ImVec2((1 - u) * 0.5f, (1 - v) * 0.5f),
                                      ImVec2((1 + u) * 0.5f, (1 + v) * 0.5f), IM_COL32_WHITE, r);
            } else {
                draw->AddRectFilled(a, b, ImGui::GetColorU32(p.surfaceRaised), r);
            }
            const float band = ImGui::GetFontSize() * 1.4f;
            draw->AddRectFilled(ImVec2(a.x, b.y - band), b, ImGui::GetColorU32(ui::WithAlpha(p.background, 0.78f)), r,
                                ImDrawFlags_RoundCornersBottom);
            ui::DrawFittedText(draw, ImVec2(a.x + Px(6.0f), b.y - band + (band - ImGui::GetFontSize()) * 0.5f),
                               b.x - Px(6.0f), ImGui::GetColorU32(p.text), name);
            const bool selected = c.lookImage == id;
            draw->AddRect(a, b, ImGui::GetColorU32(selected ? p.accent : p.border), r, 0, Px(selected ? 2.5f : 1.0f));
            if (ImGui::IsItemHovered()) ui::Tooltip(name);
            if (clicked && !selected) {
                c.lookImage = id;
                markDirty(s);
            }
        };
        tile("", "None");
        for (const auto& bg : dnd::backgrounds()) tile(bg.id, bg.name);
        if (dnd::isOwnBackgroundId(c.lookImage)) tile(c.lookImage, "Their own picture"); // uploaded on the page (#428)
    }
    ImGui::Spacing();
    const dnd::ThemeDef& base = dnd::themeOrDefault(c.lookTheme.empty() ? settings().theme : c.lookTheme);
    const auto colorRow = [&](const char* label, std::string& value, std::uint32_t themeColor) {
        ImGui::PushID(label);
        std::uint32_t now = themeColor;
        dnd::parseHexColor(value, now);
        float rgb[3] = {static_cast<float>((now >> 16) & 0xff) / 255.0f, static_cast<float>((now >> 8) & 0xff) / 255.0f,
                        static_cast<float>(now & 0xff) / 255.0f};
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(ImGui::GetFontSize() * 7);
        if (ImGui::ColorEdit3("##color", rgb, ImGuiColorEditFlags_NoInputs)) {
            const auto byte = [](float v) {
                return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255));
            };
            value = dnd::hexColor(byte(rgb[0]) << 16 | byte(rgb[1]) << 8 | byte(rgb[2]));
            markDirty(s);
        }
        ImGui::SameLine();
        if (value.empty()) {
            ImGui::TextDisabled("the theme's");
        } else if (ui::Button("Use the theme's")) {
            value.clear();
            markDirty(s);
        }
        ImGui::PopID();
    };
    colorRow("Accent", c.lookAccent, base.accent);
    colorRow("Background", c.lookBackground, base.bg);
    std::uint32_t accent = base.accent, bg = base.bg;
    dnd::parseHexColor(c.lookAccent, accent);
    dnd::parseHexColor(c.lookBackground, bg);
    if (dnd::contrastRatio(accent, bg) < 3.0)
        ui::WrapText(p.warning, "The accent is hard to see on this background: pick a lighter or darker one.");
}

void DrawSheetHeader(SheetState& s, dnd::Character& c, std::size_t index) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    const float d = em * 3.2f;
    // When the whole name doesn't fit beside the tools (even with the rests as icons), the tools move to a row of
    // their own under the class line. Measured with the icon-only rests, so the choice doesn't flicker.
    const float labels = ImGui::CalcTextSize("  Short rest").x + ImGui::CalcTextSize("  Long rest").x;
    static bool compact = false;
    static float measured = 0; // the tools' width last frame (kept in the header's own storage, read inside it)
    // The tools' width on the name's row, with the usual spacing: stacked they draw tighter and may wrap, and
    // deciding with that narrower width flipped the header between the two layouts every frame (#346, #434).
    static float loose = 0;
    static bool looseWords = false; // whether `loose` was measured with the rests' words (#434)
    float nameWidth = 0;
    {
        ScopedFont heading(fonts().heading, 1.6f);
        nameWidth = ImGui::CalcTextSize(c.name.c_str()).x;
    }
    const float room = ImGui::GetContentRegionAvail().x - Px(28) - d - em * 1.9f;
    // Back on one row only with an em to spare: right at the edge the estimates from the two layouts differ by a
    // fraction of a pixel, which flipped it every frame too.
    static bool wasStacked = false;
    // The room beside the tools, from where the name and the header's right edge were last frame (inside the header,
    // so its padding counts; the estimate above is for the first frame).
    static float lastBeside = 0;
    const float beside = lastBeside > 0 ? lastBeside - em : room;
    const bool stacked =
        loose > 0 && nameWidth > beside - (loose - (looseWords ? labels : 0.0f)) - (wasStacked ? em : 0.0f);
    wasStacked = stacked;
    static int toolRows = 1; // the stacked tools' rows last frame
    const float extraRows = (toolRows - 1) * (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y);
    ui::BeginHeaderBar("sheet_header", stacked ? d + em * 3.6f + extraRows : em * 5.0f);
    // Portrait (initials without one).
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 centre(at.x + d / 2, at.y + d / 2);
    draw->AddCircleFilled(centre, d / 2, ImGui::GetColorU32(p.surfaceRaised));
    const std::string portrait = dnd::portraitPath(c);
    const Texture image = portrait.empty() ? Texture{} : LoadTexture(portrait);
    if (image.valid() && image.width > 0 && image.height > 0) {
        // Fill the circle: crop the longer side.
        const float aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
        const ImVec2 uv0(aspect > 1 ? (1 - 1 / aspect) / 2 : 0, aspect < 1 ? (1 - aspect) / 2 : 0);
        const ImVec2 uv1(1 - uv0.x, 1 - uv0.y);
        draw->AddImageRounded(image.id, at, ImVec2(at.x + d, at.y + d), uv0, uv1, IM_COL32_WHITE, d / 2);
    }
    draw->AddCircle(centre, d / 2, ImGui::GetColorU32(p.accent), 0, 1.5f);
    std::string initials;
    for (std::size_t i = 0; i < c.name.size() && initials.size() < 2; ++i)
        if ((i == 0 || c.name[i - 1] == ' ') && std::isalpha(static_cast<unsigned char>(c.name[i])))
            initials += static_cast<char>(std::toupper(static_cast<unsigned char>(c.name[i])));
    if (!image.valid()) {
        ScopedFont heading(fonts().heading, 1.3f);
        const ImVec2 size = ImGui::CalcTextSize(initials.c_str());
        draw->AddText(ImVec2(centre.x - size.x / 2, centre.y - size.y / 2), ImGui::GetColorU32(p.accent),
                      initials.c_str());
    }
    ImGui::Dummy(ImVec2(d, d));
    ImGui::SameLine(0, em * 0.9f);
    // The tools sit on the name's row at the right; the name and class line end in "..." before them.
    const ImGuiStyle& st = ImGui::GetStyle();
    const float right = ImGui::GetWindowWidth() - st.WindowPadding.x;
    const float nameX = ImGui::GetCursorPosX();
    lastBeside = right - nameX;
    const float textWidth =
        stacked ? right - ImGui::GetCursorPosX() : std::max(em * 6, right - measured - em - ImGui::GetCursorPosX());
    // The class line is below the tools' row, so it may run the header's full width.
    const float lineWidth = std::max(textWidth, right - ImGui::GetCursorPosX());
    ImGui::BeginGroup();
    {
        ScopedFont heading(fonts().heading, 1.6f);
        ui::FitText(c.name, textWidth);
    }
    ImGui::Dummy(ImVec2(0, em * 0.35f)); // room between the name row (with the buttons) and the class line
    // classLine already has the level for one class: "Warlock (The Fathomless) 4".
    std::string line =
        c.classes.size() > 1 ? "Level " + std::to_string(c.level()) + " " + c.classLine() : c.classLine();
    if (!c.species.empty()) line += " \xc2\xb7 " + c.species;
    if (!c.background.empty()) line += " \xc2\xb7 " + c.background;
    if (!c.player.empty()) line += " \xc2\xb7 played by " + c.player;
    ui::FitTextColored(p.textMuted, line, lineWidth);
    if (!c.descriptions.empty()) { // D&D Beyond's write-ups of the species, class and subclass
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::IsItemClicked()) OpenDetails(s, "about", "Species and class");
    }
    if (s.dirty) ImGui::TextColored(p.textMuted, "Saving...");
    ImGui::EndGroup();

    // Right side: rests, then the tools, measured as drawn. The rests show their words when the whole name still
    // fits beside them, else their icons only (#434): the name comes first, whatever its length. On a row of their
    // own (stacked) they only need the row's width. Back to words only with an em to spare, so it doesn't flicker.
    if (measured > 0) {
        const float withWords = measured + (compact ? labels : 0.0f) + (compact ? em : 0.0f);
        compact = stacked ? withWords > right - st.WindowPadding.x : withWords > right - nameX - nameWidth - em;
    }
    const char* shortLabel = compact ? ICON_FA_MUG_HOT "##short" : ICON_FA_MUG_HOT "  Short rest";
    const char* longLabel = compact ? ICON_FA_BED "##long" : ICON_FA_BED "  Long rest";
    // On the name's row, so a long class line below never runs under them.
    ImGui::SetCursorPos(ImVec2(0, stacked ? st.WindowPadding.y + d + em * 0.5f : st.WindowPadding.y));
    // Tighter buttons than the page's, so the row fits beside the name (the header is redesigned in #329).
    // Narrowest (stacked, icons only): tighter still.
    const bool tightest = stacked && compact;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(em * (tightest ? 0.35f : 0.5f), ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em * 0.4f, ImGui::GetStyle().ItemSpacing.y));
    ui::BeginRightAligned("sheet_tools", stacked ? st.WindowPadding.x : d + em * 7);
    // Stacked, the tools wrap to more rows when even the icons don't fit the width (zoomed in), and the header
    // grows to hold them.
    const float icon = ImGui::GetFrameHeight();
    const auto next = [stacked](float width, float spacing = -1.0f) {
        if (stacked)
            ui::FlowSameLine(width, spacing);
        else
            ImGui::SameLine(0, spacing);
    };
    if (ui::Button(shortLabel)) ImGui::OpenPopup("short_rest");
    ui::Tooltip("Short rest: spend hit dice, then pact slots and short-rest features come back");
    if (ImGui::BeginPopup("short_rest")) {
        ui::WrapText(p.textMuted, "Click the hit dice to spend (each heals the die + CON), then take the rest.");
        for (std::size_t i = 0; i < c.classes.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            DrawHitDiceBoxes(c, i);
            ImGui::PopID();
        }
        DrawSlotRecovery(s, c);
        ImGui::Spacing();
        if (ui::PrimaryButton("Take short rest")) {
            SpendChosenHitDice(c);
            dnd::shortRest(c);
            markDirty(s);
            s.partyEvents.push_back(c.name + " took a short rest");
            Toast(c.name + " took a short rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::Button("Reset")) ResetChosenHitDice(c);
        ImGui::EndPopup();
    }
    next(ui::ButtonWidth(longLabel));
    if (ui::Button(longLabel)) ImGui::OpenPopup("long_rest");
    ui::Tooltip("Long rest: HP, slots, features and hit dice");
    if (ImGui::BeginPopup("long_rest")) {
        ImGui::TextColored(p.textMuted, "Hit dice back on this long rest:");
        const auto take = [&](bool all) {
            dnd::longRest(c, all);
            markDirty(s);
            s.partyEvents.push_back(c.name + " took a long rest");
            Toast(c.name + " took a long rest", ToastKind::Success);
            ImGui::CloseCurrentPopup();
        };
        // The character's own rules first.
        const bool newer = c.edition == 2024;
        if (ui::PrimaryButton(newer ? "All of them (2024)" : "Half of them (2014)")) take(newer);
        ImGui::SameLine();
        if (ui::Button(newer ? "Half of them (2014)" : "All of them (2024)")) take(!newer);
        ImGui::EndPopup();
    }
    next(icon, st.ItemSpacing.x * (tightest ? 1 : 3));
    if (ui::IconButton(ICON_FA_DICE, s.feedOpen ? "Hide the roll feed" : "Show the roll feed", s.feedOpen))
        s.feedOpen = !s.feedOpen;
    next(icon);
    if (ui::IconButton(s.editing ? ICON_FA_CHECK : ICON_FA_PEN, s.editing ? "Done editing" : "Edit the sheet",
                       s.editing))
        s.editing = !s.editing;
    next(icon);
    if (ui::IconButton(ICON_FA_CAMERA, "Snapshots: save the character as it is now, compare or restore later",
                       !c.snapshots.empty())) {
        c.snapshots = dnd::listSnapshots(c);
        ImGui::OpenPopup("snapshots");
    }
    if (ImGui::BeginPopup("snapshots")) {
        DrawSnapshots(s, c, index);
        ImGui::EndPopup();
    }
    next(icon);
    if (!c.ddbId.empty()) { // imported: bring the sheet back in line with D&D Beyond (#300)
        const bool busy = DdbReimportBusy();
        ImGui::BeginDisabled(busy);
        if (ui::IconButton(ICON_FA_ARROWS_ROTATE, busy ? "Asking D&D Beyond..."
                                                       : "Reimport from D&D Beyond: replace the sheet with the "
                                                         "character as it is there now")) {
            const std::string name = c.name, id = c.ddbId;
            const int manage = dnd::manageChangesSinceImport(c);
            ui::RequestConfirm("Reimport " + name + " from D&D Beyond?",
                               "The sheet (abilities, classes, items, spells, features, HP, slots and conditions) "
                               "is replaced by the D&D Beyond version. The player's link, portrait, notes, journal, "
                               "DM notes, saved rolls and companions stay. The current sheet is saved as a snapshot "
                               "first, so it can be restored. D&D Beyond only shares characters set to Public." +
                                   (manage > 0 ? "\n\n" + dnd::manageChangesWarning(manage) : std::string()),
                               "Reimport", [name, id] { StartDdbReimport(name, id); });
        }
        ImGui::EndDisabled();
        next(icon);
    }
    // The character's PC note in the vault (#486).
    const dnd::VaultNoteRef* pcNote = nullptr;
    if (!c.pcNote.empty())
        for (const auto& ref : campaigns().pcNotes)
            if (ref.title == c.pcNote) pcNote = &ref;
    if (pcNote) {
        if (ui::IconButton(ICON_FA_BOOK_OPEN, ("View note: open " + pcNote->title + " in Notes").c_str())) {
            SelectNoteForBrowser(pcNote->relativePath);
            RequestPage("notes");
        }
        next(icon);
    }
    ImGui::BeginDisabled(s.pdfPicker.busy() || !FilePicker::available());
    if (ui::IconButton(ICON_FA_FILE_PDF, "Export PDF: the sheet as a printable PDF (the DM's notes stay out)")) {
        s.pdfCharacter = c.name;
        s.pdfPicker.saveFile("Export " + c.name + " as a PDF", c.name + ".pdf",
                             std::vector<std::string>{"PDF", "*.pdf"});
    }
    ImGui::EndDisabled();
    if (std::string target; s.pdfPicker.done(target)) {
        if (!target.empty() && c.name == s.pdfCharacter) {
            if (std::filesystem::u8path(target).extension().empty()) target += ".pdf";
            std::string error;
            if (dnd::writeFileAtomic(target, dnd::characterSheetPdf(c), &error)) {
                Toast("Saved " + c.name + "'s sheet as " + target, ToastKind::Success);
                OpenExternal(target);
            } else {
                Toast("Couldn't save the PDF: " + error, ToastKind::Error);
            }
        }
    }
    next(icon);
    if (ui::IconButton(ICON_FA_SLIDERS, "Character settings: optional rules for this character",
                       !(c.settings == dnd::CharacterSettings{})))
        ImGui::OpenPopup("character_settings");
    if (ImGui::BeginPopup("character_settings")) {
        if (DrawCharacterSettings(c)) markDirty(s);
        ImGui::EndPopup();
    }
    next(icon);
    if (ui::IconButton(ICON_FA_LINK, "Player link: the player's own page for this character", !c.playerToken.empty()))
        ImGui::OpenPopup("player_link");
    if (ImGui::BeginPopup("player_link")) {
        DrawPlayerLink(s, c);
        ImGui::EndPopup();
    }
    if (!c.playerChanges.empty()) {
        next(icon);
        const std::string tip = "Player changes (" + std::to_string(c.playerChanges.size()) +
                                "): what the player changed on their page, with Undo";
        if (ui::IconButton(ICON_FA_CLOCK_ROTATE_LEFT, tip.c_str(), true)) ImGui::OpenPopup("player_changes");
    }
    if (ImGui::BeginPopup("player_changes")) {
        ui::WrapText(p.textMuted, "Changes the player made, newest first. Undo puts those fields back.");
        ImGui::Separator();
        std::optional<std::size_t> undo;
        const float width = ImGui::GetFontSize() * 30;
        for (std::size_t i = c.playerChanges.size(); i-- > 0;) {
            const auto& change = c.playerChanges[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TextColored(p.textMuted, "%s", change.time.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_FA_ROTATE_LEFT " Undo")) undo = i;
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
            ImGui::TextUnformatted(change.summary.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Separator();
            ImGui::PopID();
        }
        if (undo) {
            const std::string summary = c.playerChanges[*undo].summary;
            if (dnd::undoPlayerChange(c, *undo)) {
                saveNow(s, c, index);
                Toast("Undid: " + summary, ToastKind::Success);
            }
            if (c.playerChanges.empty()) ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    next(icon);
    if (ui::IconButton(ICON_FA_PALETTE, "Look: this sheet's theme and colors (the player can change them too)"))
        ImGui::OpenPopup("sheet_look");
    static int lookRequest = 0; // a few frames: the tool row's measuring pass doesn't show the popup
    if (SheetLookToOpen()) {
        SheetLookToOpen() = false;
        lookRequest = 10;
    }
    if (lookRequest > 0) { // asks for a few frames (another popup may still be closing)
        --lookRequest;
        ImGui::OpenPopup("sheet_look", ImGuiPopupFlags_NoReopen);
    }
    ImGui::SetNextWindowSize(ImVec2(std::min(em * 47, ImGui::GetMainViewport()->WorkSize.x * 0.9f), 0));
    if (ImGui::BeginPopup("sheet_look")) {
        DrawLookEditor(s, c);
        ImGui::EndPopup();
    }
    next(icon);
    if (ui::IconButton(ICON_FA_TRASH, "Remove this character")) {
        s.removePcNote = false;
        ImGui::OpenPopup("Remove character###remove_character");
    }
    ui::EndRightAligned();
    const float rowStep = icon + ImGui::GetStyle().ItemSpacing.y;
    toolRows = stacked ? std::max(1, static_cast<int>(std::lround(
                                         (ImGui::GetItemRectSize().y + ImGui::GetStyle().ItemSpacing.y) / rowStep)))
                       : 1;
    measured = ui::RightAlignedWidth("sheet_tools");
    // Taken on the name's row only: on a row of their own the tools may wrap, and the group's width is then one
    // line's, which made the header think the name fit beside them and flip back each frame (#434).
    if (!stacked || loose <= 0) {
        loose = measured;
        looseWords = !compact;
    }
    ImGui::PopStyleVar(2);
    DrawRemoveCharacter(s, c);
    ui::EndHeaderBar();
}

} // namespace MyApp::chars
