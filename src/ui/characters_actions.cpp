// Characters page: the Actions tab.

#include "ui/characters_page_internal.h"

#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <regex>

namespace MyApp::chars {

// ---- Tabs ------------------------------------------------------------------------------------

// "1d8+3 slashing" -> "1d8+3" (the dice part of a damage text).
std::string damageFormula(const std::string& damage) {
    std::string out;
    for (char ch : damage) {
        if (std::isdigit(static_cast<unsigned char>(ch)) || ch == 'd' || ch == '+' || ch == '-')
            out.push_back(ch);
        else if (!out.empty())
            break;
    }
    return out;
}

void DrawResourcePips(SheetState& s, int max, int& used, const char* id) {
    // Round pips (D&D Beyond style): filled gold while left, an empty ring once spent; the hover eases in a ring.
    const Palette& p = palette();
    const float size = ImGui::GetFrameHeight() * 0.62f;
    const float lift = (ImGui::GetFrameHeight() - size) * 0.5f;
    float lineY = 0;
    ImGui::PushID(id);
    for (int i = 0; i < max; ++i) {
        // The pips wrap to a new line where the row runs out (#313).
        ui::FlowSameLine(size, i == 0 ? -1.0f : Px(4));
        if (i == 0 || ImGui::GetCursorPosY() > lineY + lift + 0.5f) lineY = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(lineY + lift);
        ImGui::PushID(i);
        const bool spent = i < used;
        if (ImGui::InvisibleButton("##pip", ImVec2(size, size))) {
            used = spent ? i : i + 1;
            markDirty(s);
        }
        const float hover = ui::Ease(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f);
        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 centre(a.x + size * 0.5f, a.y + size * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (spent)
            dl->AddCircle(centre, size * 0.42f, ImGui::GetColorU32(p.borderStrong), 0, Px(1.5f));
        else
            dl->AddCircleFilled(centre, size * 0.42f, ImGui::GetColorU32(p.accent));
        if (hover > 0.01f)
            dl->AddCircle(centre, size * 0.5f + Px(1),
                          ImGui::GetColorU32(ImVec4(p.accent.x, p.accent.y, p.accent.z, hover * 0.8f)), 0, Px(1.5f));
        ui::Tooltip(spent ? "Spent: click to get it back" : "Click to mark it used");
        ImGui::PopID();
    }
    ImGui::PopID();
}

// Saved rolls ("Sneak Attack: 3d6"); the player can add them from their page too.
void DrawCustomRolls(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    ui::SectionLabel("Saved rolls");
    int remove = -1;
    for (std::size_t i = 0; i < c.customRolls.size(); ++i) {
        auto& r = c.customRolls[i];
        ImGui::PushID(static_cast<int>(i));
        if (s.editing) {
            bool changed = false;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
            changed |= ImGui::InputTextWithHint("##name", "Name", &r.name);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
            changed |= ImGui::InputTextWithHint("##formula", "2d6+3", &r.formula);
            if (!r.formula.empty() && !dnd::DiceExpression::parse(r.formula)) {
                ImGui::SameLine();
                ImGui::TextColored(p.danger, ICON_FA_TRIANGLE_EXCLAMATION);
                ui::Tooltip("This formula doesn't roll");
            }
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            if (changed) markDirty(s);
        } else {
            if (ImGui::SmallButton((r.name + "##roll").c_str())) roll(c, r.name, r.formula);
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", r.formula.c_str());
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.customRolls.erase(c.customRolls.begin() + remove);
        markDirty(s);
    }
    if (c.customRolls.empty() && !s.editing) ImGui::TextColored(p.textMuted, "None.");
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add a roll")) {
        c.customRolls.push_back({"New roll", "1d6"});
        markDirty(s);
    }
}

// The standard actions anyone can take, in short (2024 adds Influence, Magic, Study and Utilize).
void DrawStandardActions(const dnd::Character& c) {
    const Palette& p = palette();
    static const std::pair<const char*, const char*> common[] = {
        {"Attack", "Make a weapon or unarmed attack."},
        {"Dash", "Move up to your speed again this turn."},
        {"Disengage", "Moving doesn't provoke opportunity attacks this turn."},
        {"Dodge", "Attacks against you have disadvantage and you have advantage on DEX saves until your next turn."},
        {"Help", "Give an ally advantage on their next check or attack."},
        {"Hide", "Make a DEX (Stealth) check to hide."},
        {"Ready", "Choose an action and a trigger; use your reaction to take it when the trigger happens."},
        {"Search", "Make a WIS (Perception) or INT (Investigation) check."}};
    static const std::pair<const char*, const char*> older[] = {
        {"Use an Object", "Use an object that needs an action."}};
    static const std::pair<const char*, const char*> newer[] = {
        {"Influence", "Make a CHA or WIS check to sway a creature."},
        {"Magic", "Cast a spell, use a magic item or a magical feature."},
        {"Study", "Make an INT check to recall or work out something."},
        {"Utilize", "Use an object that needs an action."}};
    if (!ImGui::TreeNodeEx("Actions in combat", ImGuiTreeNodeFlags_SpanAvailWidth)) return;
    const auto row = [&p](const std::pair<const char*, const char*>& a) {
        ImGui::TextUnformatted(a.first);
        ImGui::SameLine(ImGui::GetFontSize() * 7);
        ImGui::TextColored(p.textMuted, "%s", a.second);
    };
    for (const auto& a : common) row(a);
    if (c.edition == 2024)
        for (const auto& a : newer) row(a);
    else
        for (const auto& a : older) row(a);
    ImGui::TreePop();
}

// One feature on the Actions tab: its name, uses as pips (when a limited-use resource goes with it),
// a one-line summary, and the full text when opened. Marks the resource as shown.
void DrawActionFeature(SheetState& s, dnd::Character& c, std::size_t index, std::vector<bool>& shownResources) {
    const Palette& p = palette();
    const auto& f = c.features[index];
    ImGui::PushID(static_cast<int>(index));
    const bool open = s.detailKind == "feature" && s.detailName == f.name;
    ImGui::PushStyleColor(ImGuiCol_Text, p.text);
    if (ui::FitSelectable(f.name, open, ImGuiSelectableFlags_AllowOverlap,
                          ImVec2(std::min(ImGui::CalcTextSize(f.name.c_str()).x, ImGui::GetContentRegionAvail().x), 0)))
        OpenDetails(s, "feature", f.name);
    ImGui::PopStyleColor();
    ui::Tooltip("Details");
    if (const int r = dnd::featureResource(c, f); r >= 0) {
        auto& res = c.resources[static_cast<std::size_t>(r)];
        shownResources[static_cast<std::size_t>(r)] = true;
        const int usedBefore = res.used;
        DrawResourcePips(s, res.max, res.used, "pips");
        if (res.used > usedBefore) offerEffects(s, c, res.name);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s", res.shortRest ? "short rest" : "long rest");
    }
    if (const std::string line = dnd::featureSummary(f.text); !line.empty()) {
        ImGui::Indent();
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(p.textMuted, "%s", line.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Unindent();
    }
    ImGui::PopID();
}

// The Actions, Bonus actions and Reactions sections: features only (spells are in the attack table and
// on the Spells tab), plus the standard actions and Opportunity Attack.
void DrawActivationGroups(SheetState& s, dnd::Character& c, int filter, std::vector<bool>& shownResources) {
    const Palette& p = palette();
    static const std::tuple<int, dnd::Activation, const char*> groups[] = {
        {kAction, dnd::Activation::Action, "Actions"},
        {kBonus, dnd::Activation::BonusAction, "Bonus actions"},
        {kReaction, dnd::Activation::Reaction, "Reactions"}};
    for (const auto& [id, kind, title] : groups) {
        if (filter != kAll && filter != id) continue;
        std::vector<std::size_t> features;
        for (std::size_t i = 0; i < c.features.size(); ++i)
            if (dnd::activationOf(c.features[i].text) == kind) features.push_back(i);
        if (features.empty() && kind == dnd::Activation::BonusAction) {
            if (filter == id) ImGui::TextColored(p.textMuted, "No bonus actions.");
            continue;
        }
        ImGui::Spacing();
        ui::SectionLabel(title);
        ImGui::PushID(title);
        for (const std::size_t i : features) DrawActionFeature(s, c, i, shownResources);
        if (kind == dnd::Activation::Action) DrawStandardActions(c);
        if (kind == dnd::Activation::Reaction) {
            ImGui::Bullet();
            ImGui::TextUnformatted("Opportunity Attack");
            ImGui::SameLine();
            ui::WrapText(p.textMuted, "When a creature you can see leaves your reach, make one melee attack.");
        }
        ImGui::PopID();
    }
}

// A character's rolls on the sheet and their page, newest first, without the "Name: " prefix.
std::vector<std::string> characterRolls(const dnd::Character& c) {
    std::vector<std::string> out;
    const std::string prefix = c.name + ": ";
    for (const auto& e : History()) {
        if (out.size() >= 30) break;
        if (e.pageId == kPage && e.text.rfind(prefix, 0) == 0) out.push_back(e.text.substr(prefix.size()));
    }
    return out;
}

// An attack roll used one piece of ammunition: take it from the item, with Undo in the toast.
void UseAmmunition(SheetState& s, dnd::Character& c, std::size_t index) {
    auto& item = c.items[index];
    if (item.quantity <= 0) {
        Toast(c.name + " is out of " + item.name, ToastKind::Warning);
        return;
    }
    --item.quantity;
    ++item.spent;
    markDirty(s);
    const std::string name = c.name, itemName = item.name;
    Toast(itemName + ": " + std::to_string(item.quantity) + " left", ToastKind::Info, [name, itemName]() {
        SheetState& st = state();
        for (auto& ch : st.characters)
            if (ch.name == name)
                for (auto& it : ch.items)
                    if (it.name == itemName && it.spent > 0) {
                        ++it.quantity;
                        --it.spent;
                        markDirty(st);
                        return;
                    }
    });
}

void DrawActions(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const int filter = s.editing ? kAll : s.actionFilter;
    if (!s.editing) {
        static const char* names[] = {"All", "Attack", "Action", "Bonus action", "Reaction", "Other", "Limited use"};
        for (int i = 0; i < 7; ++i) {
            if (i > 0) ImGui::SameLine();
            ImGui::PushID(i);
            if (ui::Chip(names[i], i == filter ? p.accent : p.textMuted)) s.actionFilter = i;
            ImGui::PopID();
        }
        ImGui::Spacing();
    }
    if (c.wildShape && !s.editing && (filter == kAll || filter == kAttack)) { // the beast form's attacks
        ui::SectionLabel(("Wild Shape: " + c.wildShape->name).c_str());
        for (std::size_t k = 0; k < c.wildShape->attacks.size(); ++k) {
            const auto& a = c.wildShape->attacks[k];
            ImGui::PushID(static_cast<int>(k) + 900);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(a.name.c_str());
            ImGui::SameLine();
            if (!a.toHit.empty() && ImGui::SmallButton(a.toHit.c_str()))
                roll(c, a.name + " attack", d20(std::atoi(a.toHit.c_str())));
            ui::Tooltip(("Roll " + a.name + " attack" + kAdvantageTip).c_str());
            const std::string dice = a.damage.substr(0, a.damage.find(' '));
            if (!a.damage.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton((a.damage + "##wsd").c_str()) && !dice.empty())
                    roll(c, a.name + " damage", dice);
            }
            ImGui::PopID();
        }
        ImGui::Spacing();
    }
    // The attack table, D&D Beyond style: weapons and the ready spells that hit or force a save. The
    // Action / Bonus action / Reaction filters show the rows that take that action.
    const bool weapons = filter == kAll || filter == kAttack || filter == kAction;
    std::vector<std::size_t> attackSpells;
    if (!s.editing && filter <= kReaction)
        for (std::size_t i = 0; i < c.spells.size(); ++i) {
            const auto& sp = c.spells[i];
            if (sp.level > 0 && !sp.prepared && !sp.alwaysPrepared && dnd::spellCasterKind(c, sp) != "known") continue;
            const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
            if (!row.found || row.dice.empty() || (!row.attack && row.save.empty())) continue;
            const dnd::Activation a = dnd::activationOf(row.time);
            if (filter == kAction && a != dnd::Activation::Action) continue;
            if (filter == kBonus && a != dnd::Activation::BonusAction) continue;
            if (filter == kReaction && a != dnd::Activation::Reaction) continue;
            attackSpells.push_back(i);
        }
    if ((weapons || !attackSpells.empty()) && (s.editing || weapons || !attackSpells.empty()) &&
        ImGui::BeginTable("attacks", s.editing ? 6 : 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Attack", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Range", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Hit / DC", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Damage", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        if (s.editing) ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 1.6f);
        ImGui::TableHeadersRow();
        int remove = -1;
        // The worked-out attacks (Unarmed Strike...) follow the stored ones, read-only (#490).
        const std::vector<dnd::CharacterAttack> derived =
            s.editing ? std::vector<dnd::CharacterAttack>{} : dnd::derivedAttacks(c);
        for (std::size_t i = 0; weapons && i < c.attacks.size() + derived.size(); ++i) {
            const bool stored = i < c.attacks.size();
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            if (s.editing && stored) {
                auto& a = c.attacks[i];
                bool changed = false;
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##n", &a.name);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##r", &a.range);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##h", &a.toHit);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##d", &a.damage);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::InputText("##o", &a.notes);
                ImGui::TableNextColumn();
                if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
                if (changed) markDirty(s);
            } else {
                const dnd::CharacterAttack& a = stored ? c.attacks[i] : derived[i - c.attacks.size()];
                const bool reduction = dnd::reducesDamage(c, a);
                ImGui::TableNextColumn();
                if (ui::FitSelectable(
                        a.name, s.detailKind == "attack" && s.detailName == a.name, 0,
                        ImVec2(std::min(ImGui::CalcTextSize(a.name.c_str()).x, ImGui::GetContentRegionAvail().x), 0)))
                    OpenDetails(s, "attack", a.name);
                if (reduction) {
                    ui::FitTextColored(p.textMuted, "Damage reduction");
                } else if (a.toHit.rfind("DC", 0) != 0) {
                    const std::string mastery = dnd::attackMastery(c, a);
                    ui::FitTextColored(p.textMuted, mastery.empty() ? "Weapon" : "Weapon \xc2\xb7 Mastery: " + mastery);
                    if (!mastery.empty()) ui::Tooltip((mastery + ": " + dnd::masteryRule(mastery)).c_str());
                }
                ImGui::TableNextColumn();
                ui::FitTextColored(p.textMuted, a.range);
                ImGui::TableNextColumn();
                const bool isSave = a.toHit.rfind("DC", 0) == 0;
                const float em = ImGui::GetFontSize();
                const int ammo = c.trackAmmo ? dnd::ammunitionFor(c, a) : -1;
                if (!a.toHit.empty() && !isSave) {
                    if (ui::FramedButton(a.toHit.c_str(), "##hit", em * 2.6f)) {
                        roll(c, a.name + " attack", d20(std::atoi(a.toHit.c_str())));
                        if (ammo >= 0) UseAmmunition(s, c, static_cast<std::size_t>(ammo));
                    }
                    ui::Tooltip(("Roll " + a.name + " attack" + kAdvantageTip).c_str());
                } else {
                    ImGui::TextUnformatted(a.toHit.c_str());
                }
                ImGui::TableNextColumn();
                const std::string formula = damageFormula(a.damage);
                static const std::regex hasDice(R"(\d+d\d+)"); // "bludgeoning" alone has a d, no dice
                if (std::regex_search(formula, hasDice)) {
                    const std::string what = a.name + (reduction ? " reduction" : " damage");
                    if (ui::FramedButton(a.damage.c_str(), "##dmg")) roll(c, what, formula);
                    ui::Tooltip(("Roll " + what).c_str());
                    if (!reduction && dnd::critDue(characterRolls(c), a.name)) {
                        const std::string crit = dnd::critFormula(formula, s.critDouble);
                        ImGui::SameLine();
                        ImGui::PushStyleColor(ImGuiCol_Text, p.accent);
                        if (ImGui::SmallButton(ICON_FA_BURST " Crit")) roll(c, a.name + " damage (critical)", crit);
                        ImGui::PopStyleColor();
                        ui::Tooltip(("Natural 20: roll critical damage, " + crit +
                                     (s.critDouble ? " (double dice)" : " (max + roll)"))
                                        .c_str());
                    }
                } else {
                    ImGui::TextUnformatted(a.damage.c_str());
                }
                ImGui::TableNextColumn();
                ui::FitTextColored(p.textMuted, a.notes);
                if (c.trackAmmo && dnd::usesAmmunition(a)) {
                    if (ammo >= 0) {
                        const auto& item = c.items[static_cast<std::size_t>(ammo)];
                        ImGui::TextColored(item.quantity > 0 ? p.textMuted : p.danger, "%s: %d left", item.name.c_str(),
                                           item.quantity);
                    } else {
                        ImGui::TextColored(p.danger, "No ammunition in the inventory");
                    }
                }
            }
            ImGui::PopID();
        }
        const int spellAttack = c.spellAttackBonus();
        for (const std::size_t idx : attackSpells) {
            const auto& sp = c.spells[idx];
            const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
            const float em = ImGui::GetFontSize();
            ImGui::PushID(static_cast<int>(idx) + 2000);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ui::FitSelectable(
                    sp.name, false, 0,
                    ImVec2(std::min(ImGui::CalcTextSize(sp.name.c_str()).x, ImGui::GetContentRegionAvail().x), 0)))
                OpenDetails(s, "spell", sp.name, dnd::spellEdition(c, sp));
            ImGui::TextColored(p.textMuted, "%s",
                               sp.level == 0 ? "Cantrip" : ("Level " + std::to_string(sp.level)).c_str());
            ImGui::TableNextColumn();
            ui::FitTextColored(p.textMuted, row.range);
            ImGui::TableNextColumn();
            if (row.attack) {
                if (ui::FramedButton(signedText(spellAttack).c_str(), "##hit", em * 2.6f))
                    roll(c, sp.name + " attack", d20(spellAttack));
                ui::Tooltip(("Roll " + sp.name + " attack" + kAdvantageTip).c_str());
            } else {
                ImGui::Text("%s %d", row.save.c_str(), 8 + spellAttack);
            }
            ImGui::TableNextColumn();
            const std::string dice = dnd::scaledSpellDice(row.dice, row.scaling, sp.level, sp.level, c.level());
            if (ui::FramedButton(dice.c_str(), "##fx")) roll(c, sp.name, dice);
            if (!row.scaling.perSlot.empty())
                ui::Tooltip(
                    ("+" + row.scaling.perSlot + " for each slot level above " + std::to_string(sp.level)).c_str());
            ImGui::TableNextColumn();
            const dnd::Activation act = dnd::activationOf(row.time);
            std::string notes = act == dnd::Activation::BonusAction ? "Bonus action"
                                : act == dnd::Activation::Reaction  ? "Reaction"
                                                                    : "";
            if (row.concentration) notes += notes.empty() ? "Concentration" : ", concentration";
            if (!notes.empty()) ui::FitTextColored(p.textMuted, notes);
            drawCastControl(s, c, idx);
            ImGui::PopID();
        }
        ImGui::EndTable();
        if (remove >= 0) {
            c.attacks.erase(c.attacks.begin() + remove);
            markDirty(s);
        }
    }
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add an attack")) {
        c.attacks.push_back(
            {"New attack", signedText(c.proficiencyBonus() + c.modifier(dnd::Str)), "1d6", "5 ft.", ""});
        markDirty(s);
    }
    std::vector<bool> shownResources(c.resources.size(), false);
    if (!s.editing) DrawActivationGroups(s, c, filter, shownResources);
    if (!s.editing && (filter == kAll || filter == kOther || filter == kLimited)) {
        // Other: limited-use features and custom actions with no action of their own. Limited use: every
        // feature with uses.
        bool any = false;
        for (std::size_t i = 0; i < c.features.size(); ++i) {
            const auto& f = c.features[i];
            const bool limited = dnd::featureResource(c, f) >= 0;
            if (!limited && (filter == kLimited || f.source != "Custom")) continue;
            if (filter != kLimited && dnd::activationOf(f.text) != dnd::Activation::None) continue;
            if (!any) {
                ImGui::Spacing();
                ui::SectionLabel(filter == kLimited ? "Limited use" : "Other");
                any = true;
            }
            ImGui::PushID("other");
            DrawActionFeature(s, c, i, shownResources);
            ImGui::PopID();
        }
    }
    // Saved rolls come last, below the limited-use resources (#367).
    const auto savedRolls = [&] {
        ImGui::Spacing();
        DrawCustomRolls(s, c);
    };
    if (filter == kOther) savedRolls();
    if (filter != kAll && filter != kLimited) return;
    // The resources no feature above showed (or all of them while editing).
    bool header = false;
    int remove = -1;
    for (std::size_t i = 0; i < c.resources.size(); ++i) {
        auto& r = c.resources[i];
        if (!s.editing && shownResources[i]) continue;
        if (!header) {
            ImGui::Spacing();
            ui::SectionLabel(s.editing ? "Limited-use features" : "More limited uses");
            header = true;
        }
        ImGui::PushID(static_cast<int>(i));
        if (s.editing) {
            bool changed = false;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            changed |= ImGui::InputText("##name", &r.name);
            ImGui::SameLine();
            changed |= EditInt("Max", r.max, 1, 50, ImGui::GetFontSize() * 5);
            ImGui::SameLine();
            changed |= ImGui::Checkbox("Short rest", &r.shortRest);
            ImGui::SameLine();
            if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) remove = static_cast<int>(i);
            if (changed) markDirty(s);
        } else {
            ImGui::Text("%s", r.name.c_str());
            const int usedBefore = r.used;
            DrawResourcePips(s, r.max, r.used, "pips");
            if (r.used > usedBefore) offerEffects(s, c, r.name);
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", r.shortRest ? "short rest" : "long rest");
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        c.resources.erase(c.resources.begin() + remove);
        markDirty(s);
    }
    if (s.editing && !header) ui::SectionLabel("Limited-use features");
    if (s.editing && ImGui::SmallButton(ICON_FA_PLUS " Add a feature with uses")) {
        c.resources.push_back({"New feature", 1, 0, false});
        markDirty(s);
    }
    if (filter == kAll) savedRolls();
}

} // namespace MyApp::chars
