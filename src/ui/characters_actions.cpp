// Characters page: the Actions tab.

#include "core/text.h"
#include "ui/characters_page_internal.h"

#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <regex>
#include <set>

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

// D&D Beyond's "Actions in Combat" for each section (#492; the 2024 list on every sheet): the names in a row, each
// rule on hover.
void DrawCombatActions(int kind) {
    const Palette& p = palette();
    static const std::vector<std::pair<const char*, const char*>> actions = {
        {"Attack", "Make a weapon or unarmed attack."},
        {"Dash", "Move up to your speed again this turn."},
        {"Disengage", "Moving doesn't provoke opportunity attacks this turn."},
        {"Dodge", "Attacks against you have disadvantage and you have advantage on DEX saves until your next turn."},
        {"Grapple", "Use an Unarmed Strike to grab a creature within reach."},
        {"Help", "Give an ally advantage on their next check or attack."},
        {"Hide", "Make a DEX (Stealth) check to hide."},
        {"Influence", "Make a CHA or WIS check to sway a creature."},
        {"Magic", "Cast a spell, use a magic item or a magical feature."},
        {"Ready", "Choose an action and a trigger; use your reaction to take it when the trigger happens."},
        {"Search", "Make a WIS (Perception) or INT (Investigation) check."},
        {"Study", "Make an INT check to recall or work out something."},
        {"Utilize", "Use an object that needs an action."}};
    static const std::vector<std::pair<const char*, const char*>> bonus = {
        {"Two-Weapon Fighting", "When you take the Attack action with a Light weapon, make one extra attack with a "
                                "different Light weapon as a bonus action."}};
    static const std::vector<std::pair<const char*, const char*>> reaction = {
        {"Opportunity Attack", "When a creature you can see leaves your reach, make one melee attack against it."}};
    static const std::vector<std::pair<const char*, const char*>> other = {
        {"Interact with an Object", "Interact with one object for free during your move or action."}};
    const auto& list = kind == 1 ? actions : kind == 2 ? bonus : kind == 3 ? reaction : other;
    ImGui::TextColored(p.text, "Actions in Combat");
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string label = std::string(list[i].first) + (i + 1 < list.size() ? "," : "");
        if (i > 0) ui::FlowSameLine(ImGui::CalcTextSize(label.c_str()).x);
        ImGui::TextColored(p.textMuted, "%s", label.c_str());
        ui::Tooltip(list[i].second);
    }
}

int findFeatureIndex(const dnd::Character& c, const std::string& name) {
    const std::string want = dnd::toLower(dnd::trim(name));
    for (std::size_t i = 0; i < c.features.size(); ++i)
        if (dnd::toLower(dnd::trim(c.features[i].name)) == want) return static_cast<int>(i);
    return -1;
}

// The resource whose pips go on an entry: the one named like it, or one no entry is named exactly like (Channel
// Divinity's pips go on Channel Divinity, not on each of its options) (#492).
int entryResource(const dnd::Character& c, const std::string& name, const std::string& text) {
    const int r = dnd::featureResource(c, {name, "", text});
    if (r < 0) return -1;
    const std::string resource = dnd::toLower(dnd::trim(c.resources[static_cast<std::size_t>(r)].name));
    if (resource == dnd::toLower(dnd::trim(name))) return r;
    for (const auto& a : c.actions)
        if (dnd::toLower(dnd::trim(a.name)) == resource) return -1;
    for (const auto& f : c.features)
        if (dnd::toLower(dnd::trim(f.name)) == resource) return -1;
    return r;
}

// D&D Beyond's short texts carry markdown emphasis and [action] tags: plain text for ImGui.
std::string plainProse(const std::string& text) {
    static const std::regex tags(R"(\[/?[a-z]+\]|\*)");
    return std::regex_replace(text, tags, "");
}

// The pips of a resource under an entry, with its rest; marks it shown.
void DrawEntryUses(SheetState& s, dnd::Character& c, int r, std::vector<bool>& shownResources) {
    const Palette& p = palette();
    if (r < 0) return;
    auto& res = c.resources[static_cast<std::size_t>(r)];
    shownResources[static_cast<std::size_t>(r)] = true;
    const int usedBefore = res.used;
    DrawResourcePips(s, res.max, res.used, "pips");
    if (res.used > usedBefore) offerEffects(s, c, res.name);
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%s", res.shortRest ? "Short rest" : "Long rest");
}

// An entry's name: opens its feature (or attack) details when it has one.
void DrawEntryName(SheetState& s, const dnd::Character& c, const std::string& name, bool special) {
    const Palette& p = palette();
    const int feat = findFeatureIndex(c, name);
    const bool open =
        feat >= 0 && s.detailKind == "feature" && s.detailName == c.features[static_cast<std::size_t>(feat)].name;
    ImGui::PushStyleColor(ImGuiCol_Text, p.text);
    if (ui::FitSelectable(name, open, ImGuiSelectableFlags_AllowOverlap,
                          ImVec2(std::min(ImGui::CalcTextSize(name.c_str()).x, ImGui::GetContentRegionAvail().x), 0))) {
        if (feat >= 0) {
            OpenDetails(s, "feature", c.features[static_cast<std::size_t>(feat)].name);
        } else {
            for (const auto& atk : c.attacks)
                if (dnd::toLower(dnd::trim(atk.name)) == dnd::toLower(dnd::trim(name))) {
                    OpenDetails(s, "attack", atk.name);
                    break;
                }
        }
    }
    ImGui::PopStyleColor();
    if (feat >= 0) ui::Tooltip("Details");
    if (special) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "(Special)");
    }
}

// One imported D&D Beyond action (#492): its name, its short text with the character's numbers filled in, and its
// uses as pips.
void DrawActionEntry(SheetState& s, dnd::Character& c, std::size_t index, std::vector<bool>& shownResources,
                     bool special) {
    const Palette& p = palette();
    const auto& a = c.actions[index];
    ImGui::PushID(static_cast<int>(index) + 4000);
    DrawEntryName(s, c, a.name, special);
    if (!a.text.empty()) ui::WrapText(p.text, plainProse(a.text));
    DrawEntryUses(s, c, entryResource(c, a.name, a.text), shownResources);
    ImGui::Spacing();
    ImGui::PopID();
}

bool isReadySpell(const dnd::Character& c, const dnd::CharacterSpell& sp) {
    return sp.level == 0 || sp.prepared || sp.alwaysPrepared || dnd::spellCasterKind(c, sp) == "known";
}

bool isAttackTableSpell(SheetState& s, const dnd::Character& c, const dnd::CharacterSpell& sp) {
    const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
    return row.found && !row.dice.empty() && (row.attack || !row.save.empty());
}

// One spell with uses of its own under Limited use (#492): its name, level and Cast.
void DrawActionSpell(SheetState& s, dnd::Character& c, std::size_t idx, std::vector<bool>& shownResources) {
    const Palette& p = palette();
    const auto& sp = c.spells[idx];
    const int ed = dnd::spellEdition(c, sp);
    ImGui::PushID(static_cast<int>(idx) + 5000);
    const bool open = s.detailKind == "spell" && s.detailName == sp.name && s.detailEdition == ed;
    if (ui::FitSelectable(
            sp.name, open, ImGuiSelectableFlags_AllowOverlap,
            ImVec2(std::min(ImGui::CalcTextSize(sp.name.c_str()).x, ImGui::GetContentRegionAvail().x), 0)))
        OpenDetails(s, "spell", sp.name, ed);
    ui::Tooltip("Spell details");
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%s", sp.level == 0 ? "Cantrip" : ("Level " + std::to_string(sp.level)).c_str());
    ImGui::SameLine();
    drawCastControl(s, c, idx);
    if (!sp.resource.empty()) {
        for (std::size_t r = 0; r < c.resources.size(); ++r)
            if (c.resources[r].name == sp.resource) shownResources[r] = true;
    }
    ImGui::PopID();
}

// D&D Beyond's Spells line in a section: each ready spell cast that way, by name and level, its details on a click.
void DrawSectionSpells(SheetState& s, const dnd::Character& c, const std::vector<std::size_t>& spells) {
    const Palette& p = palette();
    ImGui::TextColored(p.text, "Spells");
    for (std::size_t k = 0; k < spells.size(); ++k) {
        const auto& sp = c.spells[spells[k]];
        const int ed = dnd::spellEdition(c, sp);
        static const char* const ords[] = {"Cantrip", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th", "9th"};
        const std::string level =
            std::string("(") + ords[std::clamp(sp.level, 0, 9)] + ")" + (k + 1 < spells.size() ? "," : "");
        const float width = ImGui::CalcTextSize(sp.name.c_str()).x + ImGui::CalcTextSize(level.c_str()).x +
                            ImGui::GetStyle().ItemSpacing.x;
        if (k > 0) ui::FlowSameLine(width);
        ImGui::PushID(static_cast<int>(spells[k]) + 6000);
        if (ui::FitSelectable(
                sp.name, s.detailKind == "spell" && s.detailName == sp.name, 0,
                ImVec2(std::min(ImGui::CalcTextSize(sp.name.c_str()).x, ImGui::GetContentRegionAvail().x), 0)))
            OpenDetails(s, "spell", sp.name, ed);
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s", level.c_str());
        ImGui::PopID();
    }
}

// One feature on the Actions tab: its name, a one-line summary (the full text in its details) and its uses.
void DrawActionFeature(SheetState& s, dnd::Character& c, std::size_t index, std::vector<bool>& shownResources,
                       bool special) {
    const Palette& p = palette();
    const auto& f = c.features[index];
    ImGui::PushID(static_cast<int>(index));
    DrawEntryName(s, c, f.name, special);
    if (const std::string line = dnd::featureSummary(f.text); !line.empty()) ui::WrapText(p.text, plainProse(line));
    DrawEntryUses(s, c, entryResource(c, f.name, f.text), shownResources);
    ImGui::Spacing();
    ImGui::PopID();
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

// An attack table, D&D Beyond style (#492): the stored attack rows given (editable while editing), the worked-out
// ones (Unarmed Strike...) and the ready spells that hit or force a save.
void DrawAttackTable(SheetState& s, dnd::Character& c, const char* id, const std::vector<std::size_t>& visibleStored,
                     const std::vector<dnd::CharacterAttack>& derived, const std::vector<std::size_t>& visibleDerived,
                     const std::vector<std::size_t>& attackSpells) {
    const Palette& p = palette();
    if (ImGui::BeginTable(id, s.editing ? 6 : 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Attack", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Range", ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableSetupColumn("Hit / DC", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Damage", ImGuiTableColumnFlags_WidthStretch, 2.4f);
        ImGui::TableSetupColumn("Notes", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        if (s.editing) ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 1.6f);
        ImGui::TableHeadersRow();
        int remove = -1;
        for (std::size_t k = 0; k < visibleStored.size() + visibleDerived.size(); ++k) {
            const bool stored = k < visibleStored.size();
            const std::size_t i = stored ? visibleStored[k] : visibleDerived[k - visibleStored.size()];
            ImGui::PushID(stored ? static_cast<int>(i) : static_cast<int>(c.attacks.size() + i));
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
                const dnd::CharacterAttack& a = stored ? c.attacks[i] : derived[i];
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
                    const bool unarmed = dnd::toLower(a.notes).find("martial arts") != std::string::npos ||
                                         dnd::toLower(a.name).find("unarmed") != std::string::npos;
                    const std::string kindText = unarmed ? "Unarmed" : "Weapon";
                    ui::FitTextColored(p.textMuted,
                                       mastery.empty() ? kindText : kindText + " \xc2\xb7 Mastery: " + mastery);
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
                    ui::FitText(a.toHit);
                }
                ImGui::TableNextColumn();
                const std::string formula = damageFormula(a.damage);
                static const std::regex hasDice(R"(\d+d\d+)"); // "bludgeoning" alone has a d, no dice
                if (std::regex_search(formula, hasDice)) {
                    const std::string what = a.name + (reduction ? " reduction" : " damage");
                    if (ui::FramedButton(a.damage.c_str(), "##dmg")) roll(c, what, formula);
                    ui::Tooltip(("Roll " + what).c_str());
                    if (!a.versatile.empty()) {
                        const std::string vFormula = damageFormula(a.versatile);
                        if (std::regex_search(vFormula, hasDice)) {
                            ui::FlowSameLine(ImGui::CalcTextSize(a.versatile.c_str()).x +
                                             ImGui::GetStyle().FramePadding.x * 2);
                            if (ui::FramedButton(a.versatile.c_str(), "##vdmg"))
                                roll(c, a.name + " damage (two-handed)", vFormula);
                            ui::Tooltip(("Two-handed (Versatile): roll " + a.name + " damage").c_str());
                        }
                    }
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
                // The section says when it's used: the notes don't repeat it.
                static const std::regex when(R"(^(Bonus action|Reaction)(;\s*|,\s*|$))", std::regex::icase);
                ui::FitTextColored(p.textMuted, std::regex_replace(a.notes, when, ""));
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
        for (const std::size_t idx : attackSpells) {
            const auto& sp = c.spells[idx];
            const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
            const int spellAttack = dnd::spellAttackBonusFor(c, sp);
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
}

void DrawActions(SheetState& s, dnd::Character& c) {
    const Palette& p = palette();
    const int filter = s.editing ? kAll : s.actionFilter;
    if (!s.editing) {
        static const char* names[] = {"All", "Attack", "Action", "Bonus action", "Reaction", "Other", "Limited use"};
        for (int i = 0; i < 7; ++i) {
            if (i > 0)
                ui::FlowSameLine(ImGui::CalcTextSize(names[i]).x + ImGui::GetStyle().FramePadding.x * 4); // wraps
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
    const std::vector<dnd::CharacterAttack> derived =
        s.editing ? std::vector<dnd::CharacterAttack>{} : dnd::derivedAttacks(c);
    if (s.editing) { // one table of every stored attack, to edit
        std::vector<std::size_t> all(c.attacks.size());
        for (std::size_t i = 0; i < all.size(); ++i) all[i] = i;
        DrawAttackTable(s, c, "attacks", all, derived, {}, {});
        if (ImGui::SmallButton(ICON_FA_PLUS " Add an attack")) {
            c.attacks.push_back(
                {"New attack", signedText(c.proficiencyBonus() + c.modifier(dnd::Str)), "1d6", "5 ft.", "", ""});
            markDirty(s);
        }
    }
    // D&D Beyond's sections (#492): Actions, Bonus Actions, Reactions and Other, each with its attack table, its
    // Actions in Combat, the ready spells cast that way, then the actions' and features' short texts. Attack shows
    // the attack tables alone. A D&D Beyond sheet lists its own actions: features aren't guessed from their text then
    // (custom ones still are).
    std::set<std::string> actionNames;
    for (const auto& a : c.actions) actionNames.insert(dnd::toLower(dnd::trim(a.name)));
    const bool imported = !c.actions.empty();
    std::vector<bool> shownResources(c.resources.size(), false);
    bool anyAttack = false;
    static const std::tuple<int, int, const char*> sections[] = {
        {kAction, 1, "Actions"}, {kBonus, 2, "Bonus Actions"}, {kReaction, 3, "Reactions"}, {kOther, 0, "Other"}};
    for (const auto& [id, kind, title] : sections) {
        if (s.editing || (filter != kAll && filter != kAttack && filter != id)) continue;
        std::vector<std::size_t> stored, derivedRows, attackSpells, spells;
        for (std::size_t i = 0; kind && i < c.attacks.size(); ++i)
            if (dnd::attackActivation(c.attacks[i]) == kind && !dnd::weaponUnequipped(c, c.attacks[i]))
                stored.push_back(i);
        for (std::size_t i = 0; kind && i < derived.size(); ++i)
            if (dnd::attackActivation(derived[i]) == kind) derivedRows.push_back(i);
        for (std::size_t i = 0; i < c.spells.size(); ++i) {
            const auto& sp = c.spells[i];
            if (!isReadySpell(c, sp)) continue;
            const auto& row = spellRow(s, c, sp.name, dnd::spellEdition(c, sp));
            if (!row.found || static_cast<int>(dnd::activationOf(row.time)) != kind) continue;
            spells.push_back(i);
            if (kind && isAttackTableSpell(s, c, sp)) attackSpells.push_back(i);
        }
        const bool rows = !stored.empty() || !derivedRows.empty() || !attackSpells.empty();
        if (filter == kAttack && !rows) continue;
        ImGui::Spacing();
        const int perAction = dnd::attacksPerAction(c);
        ui::SectionLabel(
            kind == 1 && perAction > 1
                ? (std::string(title) + " \xc2\xb7 Attacks per Action: " + std::to_string(perAction)).c_str()
                : title);
        ImGui::PushID(title);
        if (rows) {
            DrawAttackTable(s, c, "attacks", stored, derived, derivedRows, attackSpells);
            anyAttack = true;
        }
        if (filter != kAttack) {
            DrawCombatActions(kind);
            ImGui::Spacing();
            if (!spells.empty()) {
                DrawSectionSpells(s, c, spells);
                ImGui::Spacing();
            }
            for (std::size_t i = 0; i < c.actions.size(); ++i)
                if (c.actions[i].activation == kind) DrawActionEntry(s, c, i, shownResources, kind == 0);
            for (std::size_t i = 0; i < c.features.size(); ++i) {
                const auto& f = c.features[i];
                if (actionNames.count(dnd::toLower(dnd::trim(f.name))) || (imported && f.source != "Custom")) continue;
                const int act = static_cast<int>(dnd::activationOf(f.text));
                if (kind ? act != kind : act != 0 || (dnd::featureResource(c, f) < 0 && f.source != "Custom")) continue;
                DrawActionFeature(s, c, i, shownResources, kind == 0);
            }
        }
        ImGui::PopID();
    }
    if (filter == kAttack && !anyAttack && (!c.wildShape || c.wildShape->attacks.empty()))
        ImGui::TextColored(p.textMuted, "No attacks.");
    if (!s.editing && filter == kLimited) { // every action, feature and spell with uses
        ImGui::Spacing();
        ui::SectionLabel("Limited use");
        for (std::size_t i = 0; i < c.spells.size(); ++i) {
            const auto& sp = c.spells[i];
            if (isReadySpell(c, sp) && (sp.uses > 0 || !sp.resource.empty())) DrawActionSpell(s, c, i, shownResources);
        }
        for (std::size_t i = 0; i < c.actions.size(); ++i)
            if (entryResource(c, c.actions[i].name, c.actions[i].text) >= 0)
                DrawActionEntry(s, c, i, shownResources, false);
        for (std::size_t i = 0; i < c.features.size(); ++i) {
            const auto& f = c.features[i];
            if (actionNames.count(dnd::toLower(dnd::trim(f.name))) || (imported && f.source != "Custom")) continue;
            if (entryResource(c, f.name, f.text) >= 0) DrawActionFeature(s, c, i, shownResources, false);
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
