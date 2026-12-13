// Encounter page: the initiative tracker's rows (status, conditions, HP, death saves, the row menu, drag to reorder).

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
#include "ui/vault_store.h"
#include "ui/widgets.h"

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

constexpr const char* kConditionIcons[] = {ICON_FA_EYE_SLASH,
                                           ICON_FA_HEART,
                                           ICON_FA_EAR_DEAF,
                                           ICON_FA_FACE_TIRED,
                                           ICON_FA_GHOST,
                                           ICON_FA_HAND_FIST,
                                           ICON_FA_BAN,
                                           ICON_FA_USER_SECRET,
                                           ICON_FA_BOLT,
                                           ICON_FA_GEM,
                                           ICON_FA_SKULL_CROSSBONES,
                                           ICON_FA_PERSON_FALLING,
                                           ICON_FA_LINK,
                                           ICON_FA_FACE_DIZZY,
                                           ICON_FA_BED};
static_assert(std::size(kConditionIcons) == dnd::kConditionNames.size());

constexpr const char* kRowPayload = "DND_COMBATANT_ROW";

// Small status widgets after a combatant's name: concentration, reaction, legendary actions
// and resistances.
void DrawCombatStatus(EncounterPageState& s, dnd::Combatant& c, bool slotPips) {
    const Palette& p = palette();
    (void)s;
    if (c.concentrating) {
        ImGui::SameLine();
        if (ui::IconButton(ICON_FA_BRAIN,
                           ("Concentrating" + (c.concentrationNote.empty() ? "" : " on " + c.concentrationNote) +
                            "\nClick to end concentration")
                               .c_str(),
                           true))
            c.concentrating = false;
    }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Text, c.reactionUsed ? ui::WithAlpha(p.textMuted, 0.5f) : p.info);
    if (ImGui::SmallButton(c.reactionUsed ? ICON_FA_BOLT "##react_used" : ICON_FA_BOLT "##react"))
        c.reactionUsed = !c.reactionUsed;
    ImGui::PopStyleColor();
    ui::Tooltip(c.reactionUsed ? "Reaction used (resets at the start of its turn). Click to undo."
                               : "Reaction available. Click when it's used.");
    if (c.isPlayer && slotPips) // not in narrow tables (#479): they're on the character sheet
        if (dnd::PartyMember* member = campaigns().active() ? FindPartyMember(c.name) : nullptr;
            member && member->hasSpellSlots()) {
            ImGui::SameLine(0, 10);
            if (DrawSlotPips(*member)) UpdatePartyMember(*member);
        }
    if (c.legendaryActions > 0) {
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "LA");
        for (int i = 0; i < c.legendaryActions; ++i) {
            ImGui::SameLine(0, 2);
            ImGui::PushID(i);
            const bool used = i < c.legendaryActionsUsed;
            ImGui::PushStyleColor(ImGuiCol_Text, used ? ui::WithAlpha(p.textMuted, 0.5f) : p.accent);
            if (ImGui::SmallButton(used ? ICON_FA_CIRCLE "##la" : ICON_FA_CIRCLE_DOT "##la"))
                c.legendaryActionsUsed = used ? i : i + 1;
            ImGui::PopStyleColor();
            ui::Tooltip("Legendary actions: click to spend (they reset at the start of its turn)");
            ImGui::PopID();
        }
    }
    if (c.legendaryResistances > 0) {
        ImGui::SameLine(0, 8);
        const int left = c.legendaryResistances - c.legendaryResistancesUsed;
        const std::string label = "LR " + std::to_string(left) + "/" + std::to_string(c.legendaryResistances) + "##lr";
        if (ImGui::SmallButton(label.c_str()) && left > 0) ++c.legendaryResistancesUsed;
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && c.legendaryResistancesUsed > 0)
            --c.legendaryResistancesUsed;
        ui::Tooltip("Legendary resistances left today. Click to use one, right-click to give one back.");
    }
}

// Concentration checks waiting for a result.
void DrawConcentrationChecks(EncounterPageState& s, ToolContext& ctx) {
    const Palette& p = palette();
    for (std::size_t i = 0; i < s.checks.size();) {
        const auto check = s.checks[i];
        dnd::Combatant* c = s.encounter.find(check.id);
        if (!c || !c->concentrating) {
            s.checks.erase(s.checks.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ImGui::PushID(check.id);
        ui::BeginCard("concentration_check");
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.warning, ICON_FA_BRAIN);
        ImGui::SameLine();
        ImGui::Text("%s took damage: DC %d Constitution save to keep concentration%s", c->name.c_str(), check.dc,
                    c->concentrationNote.empty() ? "" : (" on " + c->concentrationNote).c_str());
        bool resolved = false, failed = false;
        const std::string roll =
            std::string(ICON_FA_DICE_D20 "  Roll (") + (c->conSave >= 0 ? "+" : "") + std::to_string(c->conSave) + ")";
        // The buttons stay together: on the text's line when all three fit, else on the next.
        const float pad = ImGui::GetStyle().FramePadding.x * 2, gap = ImGui::GetStyle().ItemSpacing.x;
        ui::FlowSameLine(ImGui::CalcTextSize(roll.c_str()).x + ImGui::CalcTextSize(ICON_FA_CHECK "  Passed").x +
                         ImGui::CalcTextSize(ICON_FA_XMARK "  Failed").x + pad * 3 + gap * 2);
        if (ui::PrimaryButton(roll.c_str())) {
            const auto expr = dnd::DiceExpression::parse("1d20" + std::string(c->conSave >= 0 ? "+" : "") +
                                                         std::to_string(c->conSave));
            const auto r = expr->roll(ctx.rng);
            failed = r.total < check.dc;
            resolved = true;
            const std::string text = c->name + " concentration save: " + r.breakdown + (failed ? " - lost" : " - kept");
            PushHistory("encounter", ICON_FA_BRAIN, "Concentration", text);
            Toast(ICON_FA_BRAIN "  " + text, failed ? ToastKind::Warning : ToastKind::Success);
        }
        ImGui::SameLine();
        if (ui::Button(ICON_FA_CHECK "  Passed")) resolved = true;
        ImGui::SameLine();
        if (ui::DangerButton(ICON_FA_XMARK "  Failed")) resolved = failed = true;
        if (resolved)
            logEvent(s, c->name + (failed ? " loses concentration" : " keeps concentration") +
                            (c->concentrationNote.empty() ? "" : " on " + c->concentrationNote));
        if (failed) c->concentrating = false;
        ui::EndCard();
        ImGui::PopID();
        if (resolved)
            s.checks.erase(s.checks.begin() + static_cast<std::ptrdiff_t>(i));
        else
            ++i;
        ImGui::Spacing();
    }
}

void DrawConditionsCell(EncounterPageState& s, dnd::Combatant& c, bool compact) {
    const Palette& p = palette();
    for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i) {
        if (!c.hasCondition(i)) continue;
        bool closed = false;
        const dnd::ConditionTimer* timer = c.timerFor(i);
        std::string label =
            compact ? std::string(kConditionIcons[i]) : std::string(kConditionIcons[i]) + " " + dnd::kConditionNames[i];
        if (timer) label += " " + std::to_string(timer->rounds);
        label += std::string("##") + dnd::kConditionNames[i];
        if (ui::Chip(label.c_str(), p.warning, true, &closed) && !closed)
            OpenReferenceLink(std::string("condition:") + dnd::kConditionNames[i] + "|");
        if (ImGui::IsItemHovered()) {
            std::string tip = std::string(dnd::kConditionNames[i]) + " (click for the rules)";
            if (timer) {
                const dnd::Combatant* anchor = s.encounter.find(timer->anchorId);
                tip += "\n" + std::to_string(timer->rounds) + (timer->rounds == 1 ? " round" : " rounds") +
                       " left, counted at the " + (timer->atEnd ? "end" : "start") + " of " +
                       (anchor && anchor->id != c.id ? anchor->name + "'s" : "its own") + " turn";
            }
            ui::ShowTooltip(tip.c_str());
        }
        if (closed) {
            c.clearCondition(i);
            logEvent(s, c.name + " is no longer " + dnd::toLower(dnd::kConditionNames[i]));
        }
        ImGui::SameLine();
    }
    // Effects (Bless on allies, Bane on enemies), counted down at the start of its turn.
    int removeEffect = -1;
    for (std::size_t i = 0; i < c.effects.size(); ++i) {
        const auto& e = c.effects[i];
        bool closed = false;
        const std::string label = std::string(ICON_FA_WAND_MAGIC_SPARKLES) + (compact ? "" : " " + e.name) +
                                  (e.rounds > 0 ? " " + std::to_string(e.rounds) : "") + "##fx" + std::to_string(i);
        ui::Chip(label.c_str(), p.accent, true, &closed);
        ui::Tooltip(dnd::effectSummary(e).c_str());
        if (closed) removeEffect = static_cast<int>(i);
        ImGui::SameLine();
    }
    if (removeEffect >= 0) {
        logEvent(s, c.name + ": " + c.effects[static_cast<std::size_t>(removeEffect)].name + " ended");
        c.effects.erase(c.effects.begin() + removeEffect);
    }
    if (ui::IconOnlyButton(ICON_FA_PLUS, "##cond")) {
        s.durationRounds = 0;
        s.durationAnchor = c.id;
        s.durationAtEnd = 1;
        ImGui::OpenPopup("conditions");
    }
    ui::Tooltip("Add or remove conditions");
    if (ImGui::BeginPopup("conditions")) {
        // Duration for conditions switched on here.
        ui::SectionLabel("Duration for new conditions");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ui::InputInt("rounds", &s.durationRounds);
        s.durationRounds = std::clamp(s.durationRounds, 0, 100);
        ui::Tooltip("0 = until removed");
        if (s.durationRounds > 0) {
            const char* when[] = {"Start of turn", "End of turn"};
            ui::SegmentedControl("when", when, 2, &s.durationAtEnd);
            const dnd::Combatant* anchor = s.encounter.find(s.durationAnchor);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
            if (ImGui::BeginCombo("of", anchor ? anchor->name.c_str() : c.name.c_str())) {
                for (const auto& other : s.encounter.combatants()) {
                    if (other.isLair) continue;
                    if (ui::Selectable(other.name.c_str(), other.id == s.durationAnchor)) s.durationAnchor = other.id;
                }
                ImGui::EndCombo();
            }
            ui::Tooltip(
                "Whose turn counts down the duration, e.g. the caster for \"until the start of your next turn\"");
        }
        ImGui::Separator();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        if (ImGui::BeginCombo("##effect", ICON_FA_WAND_MAGIC_SPARKLES " Add an effect")) {
            static const dnd::Character kAnyone; // the table at its base values (Rage +2, Bladesong AC 1)
            for (const auto& e : dnd::effectTable(kAnyone))
                if (ui::Selectable((e.name + " (" + e.source + ")").c_str())) {
                    c.effects.push_back(e);
                    logEvent(s, c.name + ": " + e.name);
                }
            ImGui::EndCombo();
        }
        ui::Tooltip("Bless, Bane, Haste, Shield of Faith...: shown on its row, AC included, counted down each turn");
        {
            static std::string custom;
            static int customAc = 0, customRounds = 10;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
            ImGui::InputTextWithHint("##customfx", "Custom effect", &custom);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
            ui::InputInt("AC##cfx", &customAc, 0);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
            ui::InputInt("rounds##cfx", &customRounds, 0);
            customAc = std::clamp(customAc, -20, 20);
            customRounds = std::clamp(customRounds, 0, 14400);
            ImGui::SameLine();
            ImGui::BeginDisabled(custom.empty());
            if (ImGui::SmallButton(ICON_FA_PLUS "##cfxadd")) {
                dnd::CharacterEffect e;
                e.name = custom;
                e.source = "Custom";
                e.ac = customAc;
                e.rounds = customRounds;
                c.effects.push_back(e);
                logEvent(s, c.name + ": " + custom);
                custom.clear();
            }
            ImGui::EndDisabled();
        }
        ImGui::Separator();
        for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i) {
            bool on = c.hasCondition(i);
            const std::string label = std::string(kConditionIcons[i]) + "  " + dnd::kConditionNames[i];
            if (ImGui::Checkbox(label.c_str(), &on)) {
                if (!on) {
                    c.clearCondition(i);
                    logEvent(s, c.name + " is no longer " + dnd::toLower(dnd::kConditionNames[i]));
                } else {
                    c.toggleCondition(i);
                    logEvent(s, c.name + " is " + dnd::toLower(dnd::kConditionNames[i]) +
                                    (s.durationRounds > 0 ? " (" + std::to_string(s.durationRounds) + " rounds)" : ""));
                    if (s.durationRounds > 0)
                        c.timers.push_back(
                            {i, s.durationRounds, s.durationAnchor ? s.durationAnchor : c.id, s.durationAtEnd == 1});
                }
            }
        }
        ImGui::EndPopup();
    }
}

// Players' damage from their pages: Apply (with the target's resistances) or Dismiss.
void DrawPendingDamage(EncounterPageState& s) {
    const Palette& p = palette();
    int done = -1;
    for (std::size_t i = 0; i < s.pendingDamage.size(); ++i) {
        const PendingDamage& d = s.pendingDamage[i];
        dnd::Combatant* target = s.encounter.find(d.targetId);
        ImGui::PushID(static_cast<int>(i) + 7000);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.accent, ICON_FA_HAND_FIST);
        ImGui::SameLine();
        ImGui::Text("%s: %d%s%s damage to %s", d.who.c_str(), d.amount, d.type.empty() ? "" : " ", d.type.c_str(),
                    target ? target->name.c_str() : "(gone)");
        ImGui::SameLine();
        ImGui::BeginDisabled(!target);
        if (ui::PrimaryButton("Apply")) {
            const bool wasDown = target->isDefeated();
            dealDamage(s, *target, d.amount, d.type);
            if (!wasDown && target->isDefeated() && !target->isPlayer) RecordKill(d.who);
            logEvent(s, d.who + " deals " + std::to_string(d.amount) + (d.type.empty() ? "" : " " + d.type) +
                            " damage to " + target->name);
            done = static_cast<int>(i);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Apply it, with the monster's resistances, immunities and vulnerabilities to the type");
        ImGui::SameLine();
        if (ui::Button("Dismiss")) done = static_cast<int>(i);
        ImGui::PopID();
    }
    if (done >= 0) s.pendingDamage.erase(s.pendingDamage.begin() + done);
    if (!s.pendingDamage.empty()) ImGui::Spacing();
}

// Logs what a death save change did ("is stable", "dies", ...), comparing with the state before.
void logDeathSaves(EncounterPageState& s, const dnd::Combatant& before, const dnd::Combatant& c) {
    if (c.hp > 0 && before.hp <= 0)
        logEvent(s, c.name + " rolls a natural 20 and is back up with 1 HP");
    else if (c.isDead() && !before.isDead())
        logEvent(s, c.name + " dies");
    else if (c.isStable() && !before.isStable())
        logEvent(s, c.name + " is stable");
    else if (c.deathSuccesses != before.deathSuccesses || c.deathFailures != before.deathFailures)
        logEvent(s, c.name + " death saves: " + std::to_string(c.deathSuccesses) + " successes, " +
                        std::to_string(c.deathFailures) + " failures");
}

// Three clickable pips. Returns the new count (clicking the last filled pip clears it), or -1.
int DeathPips(const char* id, int count, const ImVec4& color, const char* tooltip) {
    const Palette& p = palette();
    int result = -1;
    ImGui::PushID(id);
    const float radius = ImGui::GetFontSize() * 0.27f;
    const ImVec2 size(radius * 2 + 4, ImGui::GetFrameHeight());
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(i);
        if (i > 0) ImGui::SameLine(0, 0);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("pip", size)) result = count == i + 1 ? i : i + 1;
        const bool hovered = ImGui::IsItemHovered();
        ui::Tooltip(tooltip);
        const ImVec2 center(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (i < count) dl->AddCircleFilled(center, radius, ImGui::GetColorU32(color));
        dl->AddCircle(center, radius, ImGui::GetColorU32(hovered ? p.text : color), 0, 1.5f);
        ImGui::PopID();
    }
    ImGui::PopID();
    return result;
}

// Death saves for a PC at 0 HP, recorded from the table: pips, plus Nat 20 / Nat 1 shortcuts.
void DrawDeathSaves(EncounterPageState& s, dnd::Combatant& c, bool compact) {
    const Palette& p = palette();
    const dnd::Combatant before = c; // NOLINT(performance-unnecessary-copy-initialization): compared after edits
    // Compact rows (stat block open) have room for the pips only.
    if (!compact) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.success, ICON_FA_HEART);
        ui::Tooltip("Death save successes (3 = stable)");
        ImGui::SameLine(0, 2);
    }
    if (const int n = DeathPips("ok", c.deathSuccesses, p.success, "Death save successes (3 = stable)"); n >= 0)
        s.encounter.setDeathSaves(c.id, n, c.deathFailures);
    ImGui::SameLine(0, compact ? 6 : 8);
    if (!compact) {
        ImGui::TextColored(p.danger, ICON_FA_SKULL);
        ui::Tooltip("Death save failures (3 = dead)");
        ImGui::SameLine(0, 2);
    }
    if (const int n = DeathPips("fail", c.deathFailures, p.danger, "Death save failures (3 = dead)"); n >= 0)
        s.encounter.setDeathSaves(c.id, c.deathSuccesses, n);
    if (!compact && c.isDying()) {
        ImGui::SameLine(0, 8);
        if (ImGui::SmallButton("Nat 20")) s.encounter.deathSaveNatural20(c.id);
        ui::Tooltip("Natural 20: back up with 1 HP");
        ImGui::SameLine();
        if (ImGui::SmallButton("Nat 1")) s.encounter.deathSaveNatural1(c.id);
        ui::Tooltip("Natural 1: counts as two failures");
    }
    if (!compact && (c.isStable() || c.isDead())) {
        ImGui::SameLine(0, 8);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.isDead() ? p.danger : p.success, "%s", c.isDead() ? "Dead" : "Stable");
    }
    logDeathSaves(s, before, c);
}

bool needsMonster(const dnd::Combatant& c);

void DrawHpCell(EncounterPageState& s, dnd::Combatant& c, bool compact) {
    const Palette& p = palette();
    if (!c.hpTracked) { // a TaleSpire mini without a monster or party member
        if (needsMonster(c)) {
            if (ImGui::SmallButton(ICON_FA_MAGNIFYING_GLASS "  Pick monster")) s.pickFor = c.id;
            ui::Tooltip("No monster matches this TaleSpire name: pick one (remembered for this name)");
        } else {
            ImGui::TextColored(p.textMuted, "HP in TaleSpire");
            ui::Tooltip("A player's mini that isn't in the campaign's party");
        }
        return;
    }
    const int delta =
        ui::HpBar("hp", c.hp, c.maxHp, ImGui::GetFontSize() * (compact ? 5.0f : 6.5f), !compact, c.tempHp);
    if (delta < 0)
        dealDamage(s, c, -delta);
    else if (delta > 0) {
        s.encounter.heal(c.id, delta);
        logEvent(s, c.name + " heals " + std::to_string(delta) + " - " + std::to_string(c.hp) + "/" +
                        std::to_string(c.maxHp) + " HP");
    }
    if (c.tempHp > 0) {
        ImGui::SameLine();
        ImGui::TextColored(p.info, "+%d", c.tempHp);
        ui::Tooltip("Temporary hit points (lost first)");
    }
    ImGui::SameLine();
    if (ui::IconOnlyButton(ICON_FA_PLUS_MINUS, "##exact_hp_btn")) {
        s.exactHp = 0;
        ImGui::OpenPopup("exact_hp");
    }
    ui::Tooltip("Damage (with a damage type), heal, or temporary HP");
    if (ImGui::BeginPopup("exact_hp")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ui::InputInt("Amount", &s.exactHp, 0, 0); // typed values count even without Enter
        const bool enter = ImGui::IsItemDeactivatedAfterEdit() && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        s.exactHp = std::max(0, s.exactHp);
        static const char* types[] = {"",        "acid",      "bludgeoning", "cold",     "fire",
                                      "force",   "lightning", "necrotic",    "piercing", "poison",
                                      "psychic", "radiant",   "slashing",    "thunder"};
        const dnd::Monster* m = FindMonster(c.monster);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
        if (ImGui::BeginCombo("Type", s.damageType.empty() ? "untyped" : s.damageType.c_str())) {
            for (const char* t : types) {
                std::string label = *t ? t : "untyped";
                if (m && *t) {
                    const int adjusted = dnd::adjustDamage(10, t, m->resist, m->immune, m->vulnerable);
                    if (adjusted == 0)
                        label += "  (immune)";
                    else if (adjusted < 10)
                        label += "  (resistant)";
                    else if (adjusted > 10)
                        label += "  (vulnerable)";
                }
                if (ui::Selectable(label.c_str(), s.damageType == t)) s.damageType = t;
            }
            ImGui::EndCombo();
        }
        if (!m) ui::Tooltip("Resistances apply to monsters added from the bestiary");
        if (ui::DangerButton("Damage") || enter) {
            dealDamage(s, c, s.exactHp, s.damageType);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::Button("Heal")) {
            s.encounter.heal(c.id, s.exactHp);
            logEvent(s, c.name + " heals " + std::to_string(s.exactHp) + " - " + std::to_string(c.hp) + "/" +
                            std::to_string(c.maxHp) + " HP");
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::Button("Temp HP")) {
            s.encounter.grantTempHp(c.id, s.exactHp);
            logEvent(s, c.name + " gains " + std::to_string(s.exactHp) + " temporary HP");
            ImGui::CloseCurrentPopup();
        }
        ui::Tooltip("Temporary hit points don't stack: the higher value is kept");
        ImGui::EndPopup();
    }
    if (c.isPlayer && c.hp <= 0) DrawDeathSaves(s, c, compact);
}

// Row "..." menu: edit, duplicate, remove (sets removeId).
void DrawRowMenu(EncounterPageState& s, dnd::Combatant& c, int& removeId) {
    if (ui::IconOnlyButton(ICON_FA_ELLIPSIS_VERTICAL, "##row_menu", ImVec2(ImGui::GetFontSize() * 1.5f, 0)))
        ImGui::OpenPopup("row_menu");
    ui::Tooltip("Edit, duplicate or remove");
    bool openEdit = false, openConcentration = false;
    if (ImGui::BeginPopup("row_menu")) {
        if (ImGui::MenuItem(ICON_FA_PEN "  Edit...")) openEdit = true;
        if (ImGui::MenuItem(ICON_FA_CLONE "  Duplicate")) {
            dnd::Combatant copy = c;
            copy.name = nextName(c.name);
            copy.hp = copy.maxHp;
            copy.conditions = 0;
            copy.timers.clear();
            copy.tempHp = 0;
            copy.concentrating = false;
            copy.reactionUsed = false;
            copy.legendaryActionsUsed = copy.legendaryResistancesUsed = 0;
            s.encounter.add(copy);
            s.encounter.sortByInitiative();
        }
        if (!c.isLair) {
            if (ImGui::MenuItem(ICON_FA_BRAIN "  Concentrating", nullptr, c.concentrating)) {
                c.concentrating = !c.concentrating;
                if (c.concentrating) {
                    s.concentrationNote = c.concentrationNote;
                    openConcentration = true;
                }
            }
        }
        if (vaultStore().ready() && !c.isLair && ImGui::MenuItem(ICON_FA_SCROLL "  Save as stat block note"))
            saveAsStatblockNote(c, false);
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FA_TRASH "  Remove")) removeId = c.id;
        ImGui::EndPopup();
    }
    if (openConcentration) ImGui::OpenPopup("concentration_note");
    if (ImGui::BeginPopup("concentration_note")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        const bool enter = ImGui::InputTextWithHint("##spell", "Concentrating on... (optional)", &s.concentrationNote,
                                                    ImGuiInputTextFlags_EnterReturnsTrue);
        if (ui::PrimaryButton("OK") || enter) {
            c.concentrationNote = dnd::trim(s.concentrationNote);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (openEdit) {
        s.edit = {c.id, c.name,     c.maxHp,      c.armorClass, c.initiativeModifier,
                  c.xp, c.isPlayer, c.playerName, c.visibility};
        ImGui::OpenPopup("edit_combatant");
    }
    if (ImGui::BeginPopup("edit_combatant")) {
        EditBuffer& b = s.edit;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        ImGui::InputText("Name", &b.name);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ui::InputInt("Max HP", &b.maxHp, 0);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ui::InputInt("AC", &b.armorClass, 0);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ui::InputInt("Init mod", &b.initiativeModifier, 0);
        if (!b.isPlayer) {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            ui::InputInt("XP", &b.xp, 0);
            ui::Tooltip("Counts towards the encounter difficulty (set automatically from the monster's CR)");
        }
        ImGui::Checkbox("Player character", &b.isPlayer);
        ImGui::SeparatorText(ICON_FA_TV "  Player View");
        bool hidden = b.playerName == "???";
        ImGui::BeginDisabled(hidden);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
        ImGui::InputTextWithHint("Shown as", hidden ? "???" : "the real name", &b.playerName);
        ImGui::EndDisabled();
        ui::Tooltip("What players see on the Player View, e.g. \"Hooded figure\"");
        if (ImGui::Checkbox("Hide the name (\"???\")", &hidden)) b.playerName = hidden ? "???" : "";
        if (!b.isPlayer) {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            ImGui::Combo("Players see", &b.visibility, "Name and health\0Name only\0Nothing (hidden)\0");
            ui::Tooltip("On the Player View and the player pages: the health word (bloodied...), only the name, or not "
                        "listed at all (lurking, invisible)");
        }
        if (ui::DialogButtons("Save")) {
            if (dnd::Combatant* target = s.encounter.find(b.id)) {
                if (!b.name.empty()) target->name = b.name;
                target->maxHp = std::max(1, b.maxHp);
                target->hp = std::min(target->hp, target->maxHp);
                target->armorClass = std::max(0, b.armorClass);
                target->initiativeModifier = b.initiativeModifier;
                target->isPlayer = b.isPlayer;
                target->xp = std::max(0, b.xp);
                target->playerName = dnd::trim(b.playerName);
                target->visibility = std::clamp(b.visibility, 0, 2);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawCombatantRows(EncounterPageState& s, bool defeatedOnly, const char* tableId) {
    dnd::Encounter& e = s.encounter;
    const Palette& p = palette();
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8, 8));
    if (!ImGui::BeginTable(tableId, 7, flags)) {
        ImGui::PopStyleVar();
        return;
    }
    const float fs = ImGui::GetFontSize();
    // Narrow panes (e.g. a workspace tab): drop the quick HP buttons and condition labels.
    const bool compact = ImGui::GetContentRegionAvail().x < fs * 54;
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, fs * 1.2f);
    ImGui::TableSetupColumn("Init", ImGuiTableColumnFlags_WidthFixed, fs * 3.2f);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("AC", ImGuiTableColumnFlags_WidthFixed, fs * 3.2f);
    // The HP cell (bar, quick buttons, the exact-amount button) as wide as it measured last frame (#479).
    const ImGuiID hpKey = ui::MeasureKey(compact ? "enc_hp_compact" : "enc_hp");
    ImGui::TableSetupColumn("HP", ImGuiTableColumnFlags_WidthFixed,
                            ui::MeasuredWidth(hpKey, fs * (compact ? 7.0f : 16.5f)));
    ImGui::TableSetupColumn("Conditions", ImGuiTableColumnFlags_WidthStretch, compact ? 0.8f : 1.0f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, fs * 2.0f);
    if (!defeatedOnly) {
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImVec4(0, 0, 0, 0));
        ImGui::TableHeadersRow();
        ImGui::PopStyleColor();
    }

    int removeId = 0, moveFrom = -1, moveTo = -1;
    auto& list = e.combatants();
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        dnd::Combatant& c = list[static_cast<std::size_t>(i)];
        if (c.isDefeated() != defeatedOnly) continue;
        const bool active = i == e.activeIndex();
        ImGui::PushID(c.id);
        ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFrameHeight() + 8.0f);
        if (active)
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ui::WithAlpha(p.accent, 0.16f)));

        // Drag handle (also the drop target for reordering).
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (active) {
            const ImVec2 cell = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(cell.x - 8.0f, cell.y - 8.0f),
                                                      ImVec2(cell.x - 5.0f, cell.y + ImGui::GetFrameHeight() + 8.0f),
                                                      ImGui::GetColorU32(p.accent));
            if (s.lastActiveId != c.id) {
                ImGui::SetScrollHereY(0.3f);
                s.lastActiveId = c.id;
            }
        }
        ImGui::TextColored(ui::WithAlpha(p.textMuted, 0.6f), ICON_FA_GRIP_VERTICAL);
        if (!defeatedOnly && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
            ImGui::SetDragDropPayload(kRowPayload, &i, sizeof(int));
            ImGui::Text(ICON_FA_GRIP_VERTICAL "  %s", c.name.c_str());
            ImGui::EndDragDropSource();
        }
        ui::Tooltip("Drag to reorder (e.g. to break initiative ties)");

        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ui::InputInt("##init", &c.initiative, 0);
        if (ImGui::IsItemDeactivatedAfterEdit()) e.sortByInitiative();
        if (!defeatedOnly && ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kRowPayload)) {
                moveFrom = *static_cast<const int*>(payload->Data);
                moveTo = i;
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (c.isLair) {
            ImGui::TextColored(p.accent, ICON_FA_DUNGEON);
            ImGui::SameLine();
            ScopedFont font(fonts().heading, 1.05f);
            ImGui::TextUnformatted(c.name.c_str());
        } else if (defeatedOnly) {
            ImGui::TextColored(p.textMuted, ICON_FA_SKULL "  %s", c.name.c_str());
        } else {
            const std::string portrait = c.isPlayer ? CharacterPortraitPath(c.name) : "";
            const Texture image = portrait.empty() ? Texture{} : LoadTexture(portrait);
            if (image.valid() && image.width > 0 && image.height > 0) { // the character's portrait, round
                const float d = ImGui::GetTextLineHeight() * 1.25f;
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const float aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
                const ImVec2 uv0(aspect > 1 ? (1 - 1 / aspect) / 2 : 0, aspect < 1 ? (1 - aspect) / 2 : 0);
                const ImVec2 uv1(1 - uv0.x, 1 - uv0.y);
                const ImVec2 top(at.x, at.y - (d - ImGui::GetTextLineHeight()) * 0.5f);
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->AddImageRounded(image.id, top, ImVec2(top.x + d, top.y + d), uv0, uv1, IM_COL32_WHITE, d / 2);
                draw->AddCircle(ImVec2(top.x + d / 2, top.y + d / 2), d / 2, ImGui::GetColorU32(p.info), 0, 1.2f);
                ImGui::Dummy(ImVec2(d, ImGui::GetTextLineHeight()));
            } else {
                ImGui::TextColored(c.isPlayer ? p.info : p.textMuted, "%s", c.isPlayer ? ICON_FA_USER : ICON_FA_DRAGON);
            }
            ImGui::SameLine();
            // The name ends in "..." to leave room for the badges after it (their width as drawn last frame); when
            // even a short name and the badges don't fit, the badges go on a second line under the name (#479).
            const ImGuiID trailId = ImGui::GetID("##trail");
            const float trail = ImGui::GetStateStorage()->GetFloat(trailId, 0.0f);
            const float nameX = ImGui::GetCursorPosX();
            const bool wrapBadges = ImGui::GetContentRegionAvail().x - trail < ImGui::GetFontSize() * 5;
            {
                ScopedFont font(fonts().heading, 1.05f);
                ui::FitText(c.name, wrapBadges
                                        ? ImGui::GetContentRegionAvail().x
                                        : std::max(ImGui::GetFontSize() * 3, ImGui::GetContentRegionAvail().x - trail));
            }
            float afterName = ImGui::GetItemRectMax().x;
            if (wrapBadges) { // a line of its own, lined up under the name
                ImGui::SetCursorPosX(nameX);
                ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
                afterName = ImGui::GetItemRectMax().x;
            }
            if (!c.playerName.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, ICON_FA_MASK);
                ui::Tooltip(("Players see: " + c.playerName).c_str());
            }
            if (!c.form.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(p.accent, ICON_FA_PAW " %s", c.form.c_str());
                ui::Tooltip("Wild Shape: the form's AC is shown; its hit points are on the character sheet");
            }
            if (!c.companionOf.empty()) {
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, ICON_FA_PAW);
                ui::Tooltip(("A companion of " + c.companionOf + ": HP kept in step with the sheet").c_str());
            }
            if (!c.isPlayer && c.visibility > 0) {
                ImGui::SameLine();
                ImGui::TextColored(p.textMuted, c.visibility == 2 ? ICON_FA_EYE_SLASH : ICON_FA_HEART_CIRCLE_XMARK);
                ui::Tooltip(c.visibility == 2 ? "Hidden from the players (edit to change)"
                                              : "Players see its name, not its health (edit to change)");
            }
            if (const dnd::VaultNote* note = noteFor(c)) {
                ImGui::SameLine();
                if (ui::IconButton(ICON_FA_NOTE_STICKY, ("Show the note: " + note->title).c_str(),
                                   s.notePanel == note->path))
                    s.notePanel = s.notePanel == note->path ? "" : note->path;
            }
            if (!c.monster.empty()) {
                ImGui::SameLine();
                if (ui::IconButton(ICON_FA_BOOK_SKULL, "Pin this stat block (click again to follow the turn)",
                                   s.cardId == c.id))
                    s.cardId = s.cardId == c.id ? 0 : c.id;
            }
            DrawCombatStatus(s, c, !compact);
            ImGui::GetStateStorage()->SetFloat(trailId, std::max(0.0f, ImGui::GetItemRectMax().x - afterName));
        }
        if (!defeatedOnly && ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kRowPayload)) {
                moveFrom = *static_cast<const int*>(payload->Data);
                moveTo = i;
            }
            ImGui::EndDragDropTarget();
        }

        if (c.isLair) {
            ImGui::TableNextColumn();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(p.textMuted, "Lair actions on initiative 20 (losing ties)");
            ImGui::TableNextColumn();
        } else {
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(p.textMuted, ICON_FA_SHIELD_HALVED);
            ImGui::SameLine(0, 4);
            int acBonus = 0;
            for (const auto& e : c.effects) acBonus += e.ac;
            if (acBonus != 0) {
                ImGui::TextColored(p.accent, "%d", c.armorClass + acBonus);
                ui::Tooltip(("AC " + std::to_string(c.armorClass) + " without effects").c_str());
            } else {
                ImGui::Text("%d", c.armorClass);
            }

            ImGui::TableNextColumn();
            ui::BeginMeasured();
            DrawHpCell(s, c, compact);
            ui::EndMeasured(hpKey);

            ImGui::TableNextColumn();
            DrawConditionsCell(s, c, compact);
        }

        ImGui::TableNextColumn();
        DrawRowMenu(s, c, removeId);
        ImGui::PopID();
    }
    ImGui::EndTable();
    ImGui::PopStyleVar();

    if (moveFrom >= 0 && moveTo >= 0) e.move(moveFrom, moveTo);
    if (removeId != 0) removeWithUndo(s, removeId);
}

} // namespace MyApp::enc
