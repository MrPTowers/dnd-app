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
#include "ui/vault_file.h"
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

namespace MyApp {

namespace enc {

// ---- TaleSpire minis ------------------------------------------------------------------------------

// The "TaleSpire Minis" note: an existing one anywhere in the vault, else <world>/TaleSpire Minis.md.
std::string minisNotePath() {
    const dnd::VaultIndex& index = vaultStore().index();
    if (const dnd::VaultNote* note = dnd::worldNoteCalled(index, CurrentWorldScope(), "TaleSpire Minis"))
        return note->path;
    const std::string world = CurrentWorldFolder();
    return (world.empty() ? "" : world + "/") + "TaleSpire Minis.md";
}

// Lists the minis to place for the encounter's monsters, with their HP and AC, and lets the DM
// fill in missing minis (saved to the note).
void DrawMinisPopup(const dnd::Encounter& e) {
    struct Cache {
        std::map<std::string, std::string> minis;
        std::map<std::string, std::string> drafts; // monster -> typed mini
        int generation = -2;
    };
    static Cache cache;
    if (!ImGui::BeginPopup("##minis")) return;
    const bool vault = vaultStore().ready();
    if (vault && cache.generation != WorldViewGeneration()) {
        cache.generation = WorldViewGeneration();
        const auto text = vaultStore().index().text(minisNotePath());
        cache.minis = text ? dnd::parseMinisTable(*text) : std::map<std::string, std::string>{};
    }
    const Palette& p = palette();
    ui::SectionLabel("TaleSpire minis to place");
    std::string copy;
    if (ImGui::BeginTable("##minis_table", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Combatant");
        ImGui::TableSetupColumn("TaleSpire mini");
        ImGui::TableSetupColumn("HP");
        ImGui::TableSetupColumn("AC");
        ImGui::TableHeadersRow();
        for (const auto& c : e.combatants()) {
            if (c.isPlayer || c.isLair) continue;
            ImGui::PushID(c.id);
            const std::string base = dnd::miniLookupName(c.name, c.monster);
            const auto found = cache.minis.find(dnd::toLower(base));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(c.name.c_str());
            ImGui::TableNextColumn();
            if (found != cache.minis.end()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(p.accent, "%s", found->second.c_str());
            } else if (vault) {
                std::string& draft = cache.drafts[base];
                ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
                const bool enter = ImGui::InputTextWithHint("##mini", ("Mini for " + base).c_str(), &draft,
                                                            ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::SameLine();
                ImGui::BeginDisabled(dnd::trim(draft).empty());
                if ((ui::IconOnlyButton(ICON_FA_FLOPPY_DISK, "##save_mini") || enter) && !dnd::trim(draft).empty()) {
                    const dnd::VaultIndex& index = vaultStore().index();
                    const std::string rel = minisNotePath();
                    const auto text = index.text(rel);
                    std::string error;
                    if (dnd::writeFileAtomic(index.absolutePath(rel),
                                             dnd::setMiniRow(text.value_or(""), base, dnd::trim(draft)), &error)) {
                        cache.minis[dnd::toLower(base)] = dnd::trim(draft);
                        draft.clear();
                        vaultStore().refreshSoon();
                    } else {
                        Toast("Couldn't save the mini: " + error, ToastKind::Error);
                    }
                }
                ImGui::EndDisabled();
                ui::Tooltip(("Remember this mini for every " + base + " (saved in the TaleSpire Minis note)").c_str());
            } else {
                ImGui::TextColored(p.textMuted, "-");
            }
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%d / %d", c.hp, c.maxHp);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%d", c.armorClass);
            copy += "- " + c.name + ": " + (found != cache.minis.end() ? found->second : base) + ", " +
                    std::to_string(c.maxHp) + " HP, AC " + std::to_string(c.armorClass) + "\n";
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (copy.empty()) ImGui::TextColored(p.textMuted, "No monsters in the encounter yet.");
    ImGui::BeginDisabled(copy.empty());
    if (ui::Button(ICON_FA_COPY "  Copy list")) {
        ImGui::SetClipboardText(copy.c_str());
        Toast("Minis list copied", ToastKind::Success);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!vault);
    if (ui::Button(ICON_FA_BOOK_OPEN "  Edit the table")) {
        const dnd::VaultIndex& index = vaultStore().index();
        const std::string rel = minisNotePath();
        std::string error;
        if (!index.text(rel) && !dnd::writeFileAtomic(index.absolutePath(rel), dnd::minisNoteText(), &error)) {
            Toast("Couldn't create " + rel + ": " + error, ToastKind::Error);
        } else {
            vaultStore().refreshSoon();
            ShowNotePath(rel);
            RequestPage("notes");
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndDisabled();
    ui::Tooltip("The monster -> TaleSpire creature table, a note you can also edit in Obsidian");
    ImGui::EndPopup();
}

EncounterPageState& state() {
    static EncounterPageState s;
    return s;
}

void logEvent(EncounterPageState& s, const std::string& text) {
    s.log.push_back({s.encounter.round(), text, ""});
    if (s.log.size() > 500) s.log.erase(s.log.begin());
}

void logTurn(EncounterPageState& s) {
    const dnd::Encounter& e = s.encounter;
    if (e.activeIndex() >= 0) logEvent(s, e.combatants()[static_cast<std::size_t>(e.activeIndex())].name + "'s turn");
}

// Next turn, with a toast for every condition and effect that ran out. A PC's turn also counts
// down the effects on its character sheet.
void advanceTurn(EncounterPageState& s) {
    std::vector<std::string> messages = s.encounter.nextTurn();
    if (const int a = s.encounter.activeIndex(); a >= 0) {
        const dnd::Combatant& c = s.encounter.combatants()[static_cast<std::size_t>(a)];
        if (c.isPlayer)
            for (const auto& name : TickCharacterEffects(c.name, 1))
                messages.push_back(c.name + ": " + name + " ended");
    }
    for (const auto& message : messages) {
        Toast(ICON_FA_HOURGLASS_END "  " + message, ToastKind::Info);
        logEvent(s, message);
    }
    logTurn(s);
}

// Applies damage (after the monster's resistances for `type`) and queues a concentration check.
void dealDamage(EncounterPageState& s, dnd::Combatant& c, int amount, const std::string& type) {
    int final = amount;
    if (const dnd::Monster* m = FindMonster(c.monster); m && !type.empty()) {
        final = dnd::adjustDamage(amount, type, m->resist, m->immune, m->vulnerable);
        if (final != amount)
            Toast(c.name + ": " + std::to_string(amount) + " " + type + " -> " + std::to_string(final) +
                      (final == 0       ? " (immune)"
                       : final < amount ? " (resistant)"
                                        : " (vulnerable)"),
                  ToastKind::Info);
    }
    const bool wasUp = c.hp > 0;
    const auto r = s.encounter.applyDamage(c.id, final);
    std::string line = c.name + " takes " + std::to_string(final) + (type.empty() ? "" : " " + type) + " damage";
    if (r.absorbed > 0) line += " (" + std::to_string(r.absorbed) + " to temporary HP)";
    logEvent(s, line + " - " + std::to_string(c.hp) + "/" + std::to_string(c.maxHp) + " HP");
    if (wasUp && c.hp <= 0) logEvent(s, c.name + (c.isPlayer ? " drops to 0 HP" : " is defeated"));
    if (r.deathFailures > 0)
        logEvent(s, c.isDead() && (r.deathFailures >= 3 || wasUp) ? c.name + " dies (massive damage)"
                    : c.isDead()                                  ? c.name + " fails a death save and dies"
                                                                  : c.name + " fails a death save (hit at 0 HP)");
    if (r.concentrationDc > 0) {
        s.checks.erase(std::remove_if(s.checks.begin(), s.checks.end(),
                                      [&c](const EncounterPageState::PendingCheck& p) { return p.id == c.id; }),
                       s.checks.end());
        s.checks.push_back({c.id, r.concentrationDc});
        if (c.isPlayer) RequestConcentrationSave(c.name, r.concentrationDc); // their page asks too (#390)
    }
}

} // namespace enc

using namespace enc;

namespace {
ImVec4 difficultyColor(int rating, int edition) {
    const Palette& p = palette();
    if (rating < 0) return p.textMuted;
    if (dnd::difficultyNames(edition).size() == 3) return rating == 0 ? p.success : rating == 1 ? p.warning : p.danger;
    const ImVec4 colors[] = {p.success, p.info, p.warning, p.danger};
    return colors[std::min(rating, 3)];
}
} // namespace

unsigned int DifficultyColorU32(int rating, int edition) {
    return ImGui::GetColorU32(difficultyColor(rating, edition));
}

void DifficultyChip(const dnd::DifficultyResult& r, int edition) {
    ui::Chip(r.monsterCount == 0 ? "No monsters" : dnd::difficultyLabel(edition, r.rating).c_str(),
             difficultyColor(r.rating, edition));
}

dnd::Encounter& CurrentEncounter() { return state().encounter; }

bool AddMonsterToEncounter(ToolContext& ctx, const std::string& key, int count) {
    const dnd::Monster* m = FindMonster(key);
    if (!m) return false;
    addMonster(ctx, *m, std::max(1, count), false);
    return true;
}

void OpenMonsterPicker(const std::string& search) {
    state().openPicker = 3;
    state().monsterTab = 0;
    if (!search.empty()) state().monsterSearch = search;
}

std::string EncounterStatusLine() {
    const dnd::Encounter& e = state().encounter;
    if (!e.started()) return "";
    return "Round " + std::to_string(e.round()) + " - " +
           e.combatants()[static_cast<std::size_t>(e.activeIndex())].name + "'s turn";
}

bool EncounterNextTurn() {
    dnd::Encounter& e = state().encounter;
    if (!e.started() || state().followTaleSpire) return false;
    advanceTurn(state());
    return true;
}

bool EncounterPreviousTurn() {
    dnd::Encounter& e = state().encounter;
    if (!e.started() || state().followTaleSpire) return false;
    e.previousTurn();
    return true;
}

// Sample encounter for --demo screenshots.
void DemoEncounter(ToolContext& ctx) {
    EncounterPageState& s = state();
    const struct {
        const char* name;
        int init, hp, ac, qty;
        bool pc;
    } rows[] = {{"Elara", 3, 24, 15, 1, true},
                {"Brom", 1, 38, 18, 1, true},
                {"Goblin", 2, 7, 15, 3, false},
                {"Hobgoblin Captain", 2, 39, 17, 1, false}};
    for (const auto& r : rows) {
        s.form = {r.name, r.init, std::to_string(r.hp), r.ac, r.qty, r.pc};
        addFromForm(s, ctx.rng);
    }
    // Link the monsters to the bestiary when it's loaded, so the stat block card shows.
    for (auto& c : s.encounter.combatants()) {
        const std::string base = c.name.rfind("Goblin", 0) == 0 ? "Goblin" : c.name;
        for (const char* source : {"MM", "XMM"})
            if (const dnd::Monster* m = c.isPlayer ? nullptr : FindMonster(base + "|" + source)) {
                c.monster = m->key();
                c.xp = m->xp;
                break;
            }
    }
    s.encounter.rollInitiative(ctx.rng, true);
    s.encounter.start();
    logEvent(s, "Combat starts");
    logTurn(s);
    s.encounter.nextTurn();
    auto& list = s.encounter.combatants();
    for (auto& c : list) {
        if (c.name == "Goblin 2") s.encounter.applyDamage(c.id, 7);
        if (c.name == "Brom") {
            s.encounter.applyDamage(c.id, 21);
            c.toggleCondition(10); // poisoned
        }
        if (c.name == "Goblin 1") {
            c.toggleCondition(11); // prone until the end of its next turn
            c.timers.push_back({11, 1, c.id, true});
        }
        if (c.name == "Elara") {
            c.tempHp = 5;
            c.concentrating = true;
            c.concentrationNote = "Bless";
        }
        if (c.name == "Hobgoblin Captain") c.reactionUsed = true;
    }
    for (auto& c : list)
        if (c.name == "Elara") dealDamage(s, c, 9);
}

bool DrawStatblockCard(const std::string& yaml) {
    const auto sb = dnd::parseStatblock(yaml);
    if (!sb) return false;
    const Palette& p = palette();
    ImGui::PushID(yaml.c_str());
    ui::BeginCard("##statblock");
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::TextColored(p.danger, ICON_FA_DRAGON);
        ImGui::SameLine();
        ImGui::TextUnformatted(sb->name.c_str());
    }
    if (!sb->sizeType.empty()) ImGui::TextColored(p.textMuted, "%s", sb->sizeType.c_str());
    ImGui::Text(ICON_FA_SHIELD_HALVED " AC %d     " ICON_FA_HEART " HP %d%s     Init %+d%s", sb->armorClass,
                sb->hitPoints, sb->hitDice.empty() ? "" : (" (" + sb->hitDice + ")").c_str(), sb->initiativeModifier,
                sb->challenge.empty() ? "" : ("     CR " + sb->challenge).c_str());
    static const char* names[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    for (int i = 0; i < 6; ++i) {
        if (i) ImGui::SameLine(0, 18);
        ImGui::TextColored(p.textMuted, "%s", names[i]);
        ImGui::SameLine(0, 4);
        ImGui::Text("%d", sb->stats[static_cast<std::size_t>(i)]);
    }
    static int count = 1;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.5f);
    ui::InputInt("##count", &count, 1);
    count = std::clamp(count, 1, 20);
    ImGui::SameLine();
    if (ui::PrimaryButton(ICON_FA_KHANDA "  Add to encounter")) addStatblock(*sb, count);
    ui::EndCard();
    ImGui::PopID();
    return true;
}

// Keeps the encounter in step with the character sheets: companions' HP both ways (whichever changed
// since the last sync), and a wild-shaped PC's form and AC.
void syncWithSheets(EncounterPageState& s) {
    for (auto& c : s.encounter.combatants()) {
        if (c.isPlayer) {
            const auto info = SheetCombatInfoFor(c.name);
            if (!info || info->form == c.form) continue;
            if (c.form.empty()) s.formBaseAc[c.id] = c.armorClass; // taking a form
            const auto base = s.formBaseAc.find(c.id);
            c.armorClass = !info->form.empty()          ? info->armorClass
                           : base != s.formBaseAc.end() ? base->second
                                                        : c.armorClass;
            if (info->form.empty()) s.formBaseAc.erase(c.id);
            logEvent(s, info->form.empty() ? c.name + " leaves the " + c.form + " form"
                                           : c.name + " turns into a " + info->form);
            c.form = info->form;
        } else if (!c.companionOf.empty()) {
            const auto info = SheetCombatInfoFor(c.companionOf);
            if (!info) continue;
            const auto m = std::find_if(info->companions.begin(), info->companions.end(),
                                        [&c](const dnd::Companion& x) { return x.name == c.companionName; });
            if (m == info->companions.end()) continue;
            auto seen = s.companionHpSeen.find(c.id);
            if (seen == s.companionHpSeen.end()) seen = s.companionHpSeen.emplace(c.id, c.hp).first;
            if (c.hp != seen->second) { // changed here: to the sheet
                SetCompanionHp(c.companionOf, c.companionName, c.hp, c.tempHp);
                seen->second = c.hp;
            } else if (m->hp != c.hp || m->tempHp != c.tempHp) { // changed on the sheet or the player page
                c.hp = std::min(m->hp, c.maxHp);
                c.tempHp = m->tempHp;
                seen->second = c.hp;
            }
        }
    }
}

// "Add companions": every character's companions that aren't in the encounter yet, linked to their owner.
void addCompanions(EncounterPageState& s) {
    int added = 0;
    for (const auto& name : CampaignCharacterNames()) {
        const auto info = SheetCombatInfoFor(name);
        if (!info) continue;
        for (const auto& m : info->companions) {
            const bool present = std::any_of(
                s.encounter.combatants().begin(), s.encounter.combatants().end(),
                [&](const dnd::Combatant& c) { return c.companionOf == name && c.companionName == m.name; });
            if (present) continue;
            dnd::Combatant c;
            c.name = m.name + " (" + name + ")";
            c.companionOf = name;
            c.companionName = m.name;
            c.maxHp = m.maxHp;
            c.hp = m.hp;
            c.tempHp = m.tempHp;
            c.armorClass = m.armorClass;
            c.initiativeModifier = m.abilities[1] >= 10 ? (m.abilities[1] - 10) / 2 : -((11 - m.abilities[1]) / 2);
            c.monster = m.monster;
            s.companionHpSeen[s.encounter.add(c)] = m.hp;
            ++added;
        }
    }
    if (!s.encounter.started()) s.encounter.sortByInitiative();
    Toast(added ? "Added " + std::to_string(added) + " companion" + (added == 1 ? "" : "s")
                : "No companions to add (they're on the character sheets' Companions tab)",
          added ? ToastKind::Success : ToastKind::Info);
}

void DrawEncounterPage(ToolContext& ctx) {
    EncounterPageState& s = state();
    dnd::Encounter& e = s.encounter;
    DrawNotePanel(s, ctx);
    if (campaigns().active()) syncWithSheets(s);

    // Space / Shift+Space advance turns while this page has focus and no text field is active.
    if (e.started() && !s.followTaleSpire && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
        !ImGui::GetIO().WantTextInput) {
        if (ShortcutKeyPressed("encounter.previous"))
            e.previousTurn();
        else if (ShortcutKeyPressed("encounter.next"))
            advanceTurn(s);
    }

    // Initiative tracker or battle map.
    static const char* const kViews[] = {ICON_FA_LIST_OL "  Initiative", ICON_FA_MAP "  Battle map"};
    ui::SegmentedControl("##encview", kViews, 2, &s.view);
    if (s.view == 1) {
        if (e.started()) {
            ImGui::SameLine();
            DrawTurnBanner(s, ctx);
        }
        DrawBattleMap(e);
        return;
    }

    ui::BeginCard("add");
    DrawAddBar(s, ctx);
    ui::EndCard();
    ImGui::Spacing();

    ui::BeginCard("turn");
    DrawFollowToggle(s);
    ImGui::BeginDisabled(s.followTaleSpire);
    DrawTurnBanner(s, ctx);
    ImGui::EndDisabled();
    ui::EndCard();
    DrawPickMonsterPopup(s);
    ImGui::Spacing();

    DrawConcentrationChecks(s, ctx);
    DrawCombatSummary(s, ctx);

    if (!e.combatants().empty()) {
        ui::BeginCard("difficulty");
        DrawDifficulty(s);
        ui::EndCard();
        ImGui::Spacing();
    }

    if (e.combatants().empty()) {
        ui::EmptyState(ICON_FA_USERS, "No combatants yet.");
        return;
    }

    // Toolbar: wraps to a second row when the buttons don't fit.
    const auto next = [](const char* label) {
        ui::FlowSameLine(ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2);
    };
    ImGui::BeginDisabled(s.followTaleSpire);
    if (ui::Button(ICON_FA_ARROW_DOWN_9_1 "  Sort by initiative")) e.sortByInitiative();
    next(ICON_FA_DICE_D20 "  Re-roll initiative");
    if (e.started()) {
        if (ui::Button(ICON_FA_DICE_D20 "  Re-roll initiative")) e.rollInitiative(ctx.rng, true);
        next(ICON_FA_USERS "  Add party");
    }
    ImGui::EndDisabled();
    if (campaigns().active()) {
        ImGui::BeginDisabled(campaigns().party.empty());
        if (ui::Button(ICON_FA_USERS "  Add party")) AddPartyToEncounter();
        ImGui::EndDisabled();
        next(ICON_FA_PAW "  Add companions");
        if (ui::Button(ICON_FA_PAW "  Add companions")) addCompanions(s);
        ui::Tooltip("Add the characters' companions (familiars, beast companions...): their HP stays in step with "
                    "the sheets");
        next(ICON_FA_FEATHER_POINTED "  Add to session note");
        if (ui::Button(ICON_FA_FEATHER_POINTED "  Add to session note"))
            AppendToSession("Combat (" + std::to_string(e.combatants().size()) + " combatants)", CombatSummaryLines());
        ui::Tooltip(
            "Appends a combat summary (outcome, party HP and conditions, loot logged today) to today's session note");
        next(ICON_FA_FLOPPY_DISK "  Save to campaign");
        if (ui::Button(ICON_FA_FLOPPY_DISK "  Save to campaign")) ImGui::OpenPopup("save_encounter");
        if (ImGui::BeginPopup("save_encounter")) {
            static std::string name;
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
            const bool enter =
                ImGui::InputTextWithHint("##name", "Encounter name", &name, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::Checkbox("As a template", &s.saveAsTemplate);
            ui::Tooltip("Monsters only, at full HP with no initiative, ready to add again later");
            ImGui::BeginDisabled(name.empty());
            if ((ui::PrimaryButton("Save") || (enter && !name.empty())) &&
                (s.saveAsTemplate ? SaveEncounterTemplate(name) : SaveCurrentEncounter(name))) {
                name.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            ImGui::EndPopup();
        }
        next(ICON_FA_CHESS_PAWN "  TaleSpire minis");
    }
    if (ui::Button(ICON_FA_CHESS_PAWN "  TaleSpire minis")) ImGui::OpenPopup("##minis");
    ui::Tooltip("The TaleSpire minis to place for this encounter, with their HP and AC");
    DrawMinisPopup(e);
    next(ICON_FA_TRASH "  Clear all");
    if (ui::DangerButton(ICON_FA_TRASH "  Clear all"))
        ui::RequestConfirm("Clear the encounter?", "All combatants will be removed.", "Clear all", [&s] {
            const dnd::Encounter snapshot = s.encounter;
            s.encounter.clear();
            Toast("Encounter cleared", ToastKind::Info, [&s, snapshot] { s.encounter = snapshot; });
        });

    // Stat block card: the pinned combatant, else whoever's turn it is.
    const dnd::Combatant* cardFor = s.cardId ? e.find(s.cardId) : nullptr;
    if (!cardFor) s.cardId = 0;
    if (!cardFor && e.activeIndex() >= 0) cardFor = &e.combatants()[static_cast<std::size_t>(e.activeIndex())];
    const dnd::Monster* monster = cardFor ? FindMonster(cardFor->monster) : nullptr;
    const std::string cardName = cardFor ? cardFor->name : "";

    auto drawRows = [&] {
        DrawPendingDamage(s);
        DrawCombatantRows(s, false, "##active_rows");
        const auto defeated = std::count_if(e.combatants().begin(), e.combatants().end(),
                                            [](const dnd::Combatant& c) { return c.isDefeated(); });
        if (defeated > 0) {
            ImGui::Spacing();
            const std::string header =
                std::string(ICON_FA_SKULL "  Defeated (") + std::to_string(defeated) + ")###defeated";
            if (ImGui::CollapsingHeader(header.c_str())) DrawCombatantRows(s, true, "##defeated_rows");
        }
        DrawCombatLog(s);
    };
    auto drawCard = [&] {
        ui::BeginCard("statblock_card");
        ImGui::TextColored(palette().textMuted, "%s",
                           s.cardId ? ICON_FA_THUMBTACK "  Pinned" : ICON_FA_ARROWS_ROTATE "  Following the turn");
        if (s.cardId) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Follow turn")) s.cardId = 0;
        }
        DrawMonsterCard(ctx, *monster, cardName);
        ui::EndCard();
    };

    const float fs = ImGui::GetFontSize();
    const float avail = ImGui::GetContentRegionAvail().x;
    if (monster && avail > fs * 62) {
        const float left = (avail - ImGui::GetStyle().ItemSpacing.x) * 0.6f;
        ImGui::BeginChild("##rows_col", ImVec2(left, 0), ImGuiChildFlags_AutoResizeY);
        drawRows();
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##card_col", ImVec2(0, std::max(ImGui::GetContentRegionAvail().y, fs * 24)));
        drawCard();
        ImGui::EndChild();
    } else {
        drawRows();
        if (monster) {
            ImGui::Spacing();
            drawCard();
        }
    }
}

void LogCombatEvent(const std::string& text) {
    EncounterPageState& s = state();
    if (s.encounter.started()) logEvent(s, text);
}

std::string CheckPlayerAttack(const std::string& who, int targetId, int total, bool natural20, bool natural1) {
    EncounterPageState& s = state();
    const dnd::Combatant* c = s.encounter.find(targetId);
    if (!c) return "";
    int ac = c->armorClass;
    for (const auto& e : c->effects) ac += e.ac;
    const bool hit = natural20 || (!natural1 && total >= ac);
    const std::string shown = dnd::playerFacingName(*c);
    const std::string text = natural20 ? "Critical hit on " + shown : hit ? "Hit " + shown : "Miss " + shown;
    logEvent(s, who + ": " + std::to_string(total) + " against " + c->name + " (AC " + std::to_string(ac) + "): " +
                    (natural20 ? "critical hit"
                     : hit     ? "hit"
                               : "miss"));
    return text;
}

std::string QueuePlayerDamage(const std::string& who, int targetId, int amount, const std::string& type) {
    EncounterPageState& s = state();
    const dnd::Combatant* c = s.encounter.find(targetId);
    if (!c || amount <= 0) return "";
    s.pendingDamage.push_back({who, targetId, amount, type});
    if (s.pendingDamage.size() > 30) s.pendingDamage.erase(s.pendingDamage.begin());
    Toast(ICON_FA_HAND_FIST "  " + who + ": " + std::to_string(amount) + " damage to " + c->name +
              " (apply it on the Encounter page)",
          ToastKind::Info);
    return dnd::playerFacingName(*c);
}

void RequestEncounterMapView() { state().view = 1; }

bool SetEncounterInitiative(const std::string& name, int value) {
    EncounterPageState& s = state();
    if (s.encounter.started()) return false; // during combat the DM reorders by hand
    for (auto& c : s.encounter.combatants()) {
        if (!c.isPlayer || c.name != name) continue;
        c.initiative = value;
        s.encounter.sortByInitiative();
        Toast(ICON_FA_LIST_OL "  " + name + ": initiative " + std::to_string(value), ToastKind::Info);
        return true;
    }
    return false;
}

void ShowBattleMap(const std::string& name, const std::string& tool) {
    state().view = 1;
    RequestBattleMapOpen(name, tool);
}

} // namespace MyApp
