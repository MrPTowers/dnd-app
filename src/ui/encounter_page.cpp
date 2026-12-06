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

namespace MyApp {

namespace {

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

struct AddForm {
    std::string name;
    int initiativeModifier = 0;
    std::string hp = "10"; // a number, or a formula rolled for each copy ("7d8+14")
    int armorClass = 12;
    int quantity = 1;
    bool isPlayer = false;
};

struct EditBuffer {
    int id = 0;
    std::string name;
    int maxHp = 1, armorClass = 10, initiativeModifier = 0, xp = 0;
    bool isPlayer = false;
    std::string playerName; // name on the Player View ("" = real name, "???" = hidden)
    int visibility = 0;     // Combatant::visibility
};

// ---- TaleSpire minis ------------------------------------------------------------------------------

// The "TaleSpire Minis" note: an existing one anywhere in the vault, else <world>/TaleSpire Minis.md.
std::string minisNotePath() {
    const dnd::VaultIndex& index = vaultStore().index();
    if (const dnd::VaultNote* note = index.resolve("TaleSpire Minis")) return note->path;
    const std::string world = dnd::detectWorldFolder(index);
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
    if (vault && cache.generation != vaultStore().index().generation()) {
        cache.generation = vaultStore().index().generation();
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
    if (ImGui::Button(ICON_FA_COPY "  Copy list")) {
        ImGui::SetClipboardText(copy.c_str());
        Toast("Minis list copied", ToastKind::Success);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!vault);
    if (ImGui::Button(ICON_FA_BOOK_OPEN "  Edit the table")) {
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

// Damage a player rolled against a combatant from their page, waiting for the DM.
struct PendingDamage {
    std::string who; // the player's character
    int targetId = 0;
    int amount = 0;
    std::string type; // "slashing" or ""
};

struct EncounterPageState {
    int view = 0; // 0 initiative tracker, 1 battle map
    std::vector<PendingDamage> pendingDamage;
    std::map<int, int> companionHpSeen; // combatant id -> its HP when last synced with the sheet
    std::map<int, int> formBaseAc;      // a wild-shaped PC's AC before the form
    dnd::Encounter encounter;
    AddForm form;
    EditBuffer edit;
    int exactHp = 0;
    int lastActiveId = 0;  // for auto-scrolling to the active row
    std::string notePanel; // vault note shown beside the tracker ("" = closed)
    std::string statblockSearch;
    int statblockCount = 1;
    // Monster picker
    std::string monsterSearch;
    std::string monsterSelected; // bestiary key
    int monsterCount = 1;
    bool rollHp = false;
    int monsterTab = 0; // 0 bestiary, 1 vault stat blocks
    // Stat block card: pinned combatant id (0 = follow the active turn)
    int cardId = 0;
    int manualPartySize = 4, manualPartyLevel = 3; // when no campaign party
    // Concentration checks waiting for an answer
    struct PendingCheck {
        int id;
        int dc;
    };
    std::vector<PendingCheck> checks;
    // Damage type for the exact-HP popup ("" = untyped) and new-condition duration
    std::string damageType;
    std::string concentrationNote; // popup buffer
    // Combat log (this session) and the summary shown after "End combat"
    struct LogLine {
        int round;
        std::string text;
        std::string taleSpireRoll; // TaleSpire roll id ("" for other lines)
    };
    std::vector<LogLine> log;
    std::optional<dnd::CombatSummary> summary;
    // Rewards panel in the summary (offered, nothing logged until clicked)
    int rewardTier = 0;
    bool rewardHoard = false;
    std::string rewardTitle; // "" = no loot rolled yet
    std::vector<std::string> rewardLines;
    bool rewardLogged = false;
    bool saveAsTemplate = false;
    // Following TaleSpire's initiative (the Symbiote)
    bool followTaleSpire = false;
    int pickFor = 0;           // combatant id whose monster is being picked (0 = none)
    std::string pickSearch;    // its search box
    std::string symbioteQuery; // the Symbiote's monster search
    std::string selectedMini;  // TaleSpire id of the mini selected in TaleSpire ("" = none)
    int durationRounds = 0;    // 0 = until removed
    int durationAnchor = 0;    // combatant whose turn counts (0 = the affected creature)
    int durationAtEnd = 1;     // 1 = end of turn, 0 = start
    int openPicker = 0;        // frames until the add-monster popup opens (0 = not requested)
};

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
void dealDamage(EncounterPageState& s, dnd::Combatant& c, int amount, const std::string& type = "") {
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
    }
}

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

void addStatblock(const dnd::Statblock& sb, int count, dnd::Rng* rollWith = nullptr) {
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
    if (vault.ready() && builtFor != vault.index().generation()) {
        blocks = dnd::findStatblocks(vault.index());
        builtFor = vault.index().generation();
    }
    ImGui::TextColored(palette().textMuted, "Monsters from ```statblock notes (Fantasy Statblocks)");
    ui::SearchBox("##sb_search", s.statblockSearch, "Filter", ImGui::GetFontSize() * 18);
    if (blocks.empty()) ImGui::TextColored(palette().textMuted, "No stat blocks found in the vault yet.");
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i].statblock;
        if (!dnd::containsIgnoreCase(b.name, s.statblockSearch)) continue;
        ImGui::PushID(static_cast<int>(i));
        const std::string label = b.name + "   AC " + std::to_string(b.armorClass) + "  HP " +
                                  std::to_string(b.hitPoints) + (b.challenge.empty() ? "" : "  CR " + b.challenge);
        if (ImGui::Selectable(label.c_str())) {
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
                if (ImGui::Selectable(m.name.c_str(), selected,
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
    ImGui::InputInt("How many", &s.monsterCount);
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
    Toast("Removed " + copy.name, ToastKind::Info, [&s, copy, index] {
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
        if (ImGui::Selectable(label.c_str())) {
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

// Shown after "End combat" until dismissed.
// Rewards: the XP split and a loot roll at the encounter's level, sent to the loot log on request.
void DrawRewards(EncounterPageState& s, ToolContext& ctx) {
    const Palette& p = palette();
    const dnd::CombatSummary& sum = *s.summary;
    ImGui::Spacing();
    ui::SectionLabel("Rewards");
    static const char* const kinds[] = {"Individual", "Hoard"};
    int kind = s.rewardHoard ? 1 : 0;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    if (ImGui::BeginCombo("##tier", dnd::kCrTiers[static_cast<std::size_t>(s.rewardTier)].label)) {
        for (int i = 0; i < static_cast<int>(std::size(dnd::kCrTiers)); ++i)
            if (ImGui::Selectable(dnd::kCrTiers[static_cast<std::size_t>(i)].label, i == s.rewardTier))
                s.rewardTier = i;
        ImGui::EndCombo();
    }
    ui::Tooltip("Set from the toughest defeated monster");
    ImGui::SameLine();
    if (ui::SegmentedControl("##hoard", kinds, 2, &kind)) s.rewardHoard = kind == 1;
    ImGui::SameLine();
    if (ImGui::Button(s.rewardTitle.empty() ? ICON_FA_COINS "  Roll loot" : ICON_FA_ROTATE "  Reroll")) {
        s.rewardTitle = RollLootForEncounter(ctx, s.rewardTier, s.rewardHoard, s.rewardLines);
        s.rewardLogged = false;
    }
    ui::Tooltip("Uses the Loot page's settings (tables and multipliers)");
    if (!s.rewardTitle.empty()) {
        ImGui::TextColored(p.accent, "%s", s.rewardTitle.c_str());
        for (const auto& l : s.rewardLines) {
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(l.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    if (!campaigns().active()) {
        ui::WrapText(p.textMuted, "Open a campaign to send rewards to its loot log.");
        return;
    }
    const bool hasSomething = sum.xpTotal > 0 || !s.rewardTitle.empty();
    ImGui::BeginDisabled(!hasSomething || s.rewardLogged);
    if (ui::PrimaryButton(s.rewardLogged ? ICON_FA_CHECK "  Sent to the loot log"
                                         : ICON_FA_SCROLL "  Send to the loot log")) {
        std::vector<std::string> lines;
        if (sum.xpTotal > 0)
            lines.push_back("XP: " + std::to_string(sum.xpTotal) +
                            (sum.pcs > 0 ? " (" + std::to_string(sum.xpEach) + " each for " + std::to_string(sum.pcs) +
                                               " characters)"
                                         : ""));
        lines.insert(lines.end(), s.rewardLines.begin(), s.rewardLines.end());
        const std::string title = s.rewardTitle.empty() ? "Combat XP" : "Combat rewards: " + s.rewardTitle;
        if (AddLootToLog(title, lines)) s.rewardLogged = true;
    }
    ImGui::EndDisabled();
    if (!hasSomething) ui::Tooltip("No XP from this fight and no loot rolled");
}

void DrawCombatSummary(EncounterPageState& s, ToolContext& ctx) {
    if (!s.summary) return;
    const Palette& p = palette();
    const dnd::CombatSummary& sum = *s.summary;
    ui::BeginCard("combat_summary", "Combat over", ICON_FA_FLAG_CHECKERED);
    ImGui::Text("%d %s", sum.rounds, sum.rounds == 1 ? "round" : "rounds");
    ImGui::SameLine(0, 24);
    std::string defeated;
    for (const auto& n : sum.defeated) defeated += (defeated.empty() ? "" : ", ") + n;
    ImGui::TextColored(p.textMuted, "Defeated:");
    ImGui::SameLine();
    ImGui::TextUnformatted(defeated.empty() ? "none" : defeated.c_str());
    ImGui::TextColored(p.accent, ICON_FA_STAR "  %d XP", sum.xpTotal);
    if (sum.pcs > 0) {
        ImGui::SameLine();
        ImGui::Text("= %d each for %d characters", sum.xpEach, sum.pcs);
    }
    ui::Tooltip("XP from defeated monsters");
    std::vector<std::string> lines = {"- Rounds: " + std::to_string(sum.rounds),
                                      "- Defeated: " + (defeated.empty() ? std::string("none") : defeated)};
    if (sum.xpTotal > 0)
        lines.push_back("- XP: " + std::to_string(sum.xpTotal) +
                        (sum.pcs > 0 ? " (" + std::to_string(sum.xpEach) + " each)" : ""));
    if (campaigns().active()) {
        if (ImGui::Button(ICON_FA_FEATHER_POINTED "  Add to session note")) {
            auto all = CombatSummaryLines(); // party HP, conditions, loot
            all.insert(all.begin(), lines.begin(), lines.end());
            all.erase(std::remove_if(all.begin() + static_cast<std::ptrdiff_t>(lines.size()), all.end(),
                                     [](const std::string& l) {
                                         return l.rfind("- Defeated:", 0) == 0 || l.rfind("- XP:", 0) == 0;
                                     }),
                      all.end());
            AppendToSession("Combat summary", all);
        }
        ImGui::SameLine();
    }
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    ui::CopyButton("copy_summary", text, "Copy the summary");
    ImGui::SameLine();
    if (ImGui::Button("Dismiss")) s.summary.reset();
    if (s.summary) DrawRewards(s, ctx);
    ui::EndCard();
    ImGui::Spacing();
}

void DrawCombatLog(EncounterPageState& s) {
    if (s.log.empty()) return;
    ImGui::Spacing();
    const std::string header = std::string(ICON_FA_SCROLL "  Combat log (") + std::to_string(s.log.size()) + ")###log";
    if (!ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;
    std::string text;
    for (const auto& l : s.log) text += (l.round > 0 ? "R" + std::to_string(l.round) + "  " : "") + l.text + "\n";
    ui::CopyButton("copy_log", text, "Copy the log");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_BROOM "  Clear")) s.log.clear();
    const float fs = ImGui::GetFontSize();
    ImGui::BeginChild("##log", ImVec2(0, std::min(fs * 14, fs * 1.6f * static_cast<float>(s.log.size()) + fs)),
                      ImGuiChildFlags_Borders);
    for (const auto& l : s.log) {
        if (l.round > 0) {
            ImGui::TextColored(palette().textMuted, "R%d", l.round);
            ImGui::SameLine(fs * 2.5f);
        }
        ImGui::TextUnformatted(l.text.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
}

void DrawAddBar(EncounterPageState& s, ToolContext& ctx) {
    AddForm& f = s.form;
    const float num = ImGui::GetFontSize() * 4.5f;
    if (!ImGui::BeginTable("##addbar", 7, ImGuiTableFlags_SizingFixedFit)) return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
    for (int i = 0; i < 4; ++i) ImGui::TableSetupColumn("num", ImGuiTableColumnFlags_WidthFixed, num);
    ImGui::TableSetupColumn("pc", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("add", ImGuiTableColumnFlags_WidthFixed);

    const char* labels[] = {"Name", "Init mod", "HP", "AC", f.isPlayer ? "" : "Quantity", "Type", ""};
    ImGui::TableNextRow();
    for (const char* label : labels) {
        ImGui::TableNextColumn();
        ui::SectionLabel(label);
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool enter =
        ImGui::InputTextWithHint("##name", "Goblin, Elara, ...", &f.name, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##init", &f.initiativeModifier, 0);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool hpOk = validHp(f.hp);
    if (!hpOk) ImGui::PushStyleColor(ImGuiCol_FrameBg, ui::WithAlpha(palette().danger, 0.35f));
    ImGui::InputText("##hp", &f.hp);
    if (!hpOk) ImGui::PopStyleColor();
    ui::Tooltip(hpOk ? "Hit points, or a formula like 7d8+14 rolled for each copy"
                     : "Type a number or a dice formula like 7d8+14");
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##ac", &f.armorClass, 0);
    ImGui::TableNextColumn();
    if (!f.isPlayer) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt("##qty", &f.quantity, 0);
    }
    f.armorClass = std::max(0, f.armorClass);
    f.quantity = std::clamp(f.quantity, 1, 20);
    ImGui::TableNextColumn();
    int type = f.isPlayer ? 1 : 0;
    const char* types[] = {ICON_FA_DRAGON " NPC", ICON_FA_USER " PC"};
    if (ui::SegmentedControl("type", types, 2, &type)) f.isPlayer = type == 1;
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(f.name.empty() || !hpOk);
    if (ui::PrimaryButton(ICON_FA_PLUS "  Add") || (enter && !f.name.empty() && hpOk)) {
        addFromForm(s, ctx.rng);
        ImGui::SetKeyboardFocusHere(-1);
    }
    ImGui::EndDisabled();
    ImGui::EndTable();
    // A requested open waits a couple of frames: windows created on the first frames take
    // focus, which would close the popup again.
    bool openNow = false;
    if (s.openPicker > 0) {
        --s.openPicker;
        openNow = s.openPicker == 0;
    }
    if (ImGui::SmallButton(ICON_FA_DRAGON "  Add monster...") || openNow) ImGui::OpenPopup("add_monster");
    ui::Tooltip("Monsters from the 5etools bestiary or your vault's stat block notes, with AC, HP and initiative "
                "filled in");
    DrawAddMonsterPopup(s, ctx);
    if (campaigns().active()) {
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_LAYER_GROUP "  Add from template...")) ImGui::OpenPopup("add_template");
        ui::Tooltip("Encounter templates saved in this campaign");
        DrawTemplatePopup(s, ctx);
    }
    const char* setupsLabel = ICON_FA_CHESS_ROOK "  Setups...";
    ui::FlowSameLine(ui::ButtonWidth(setupsLabel));
    if (ImGui::SmallButton(setupsLabel)) OpenEncounterSetups();
    ui::Tooltip("Encounters planned ahead, in this campaign or the world: check their difficulty, then run them");
}

// Encounter difficulty from the campaign party (or a manual party) and the monsters' XP.
void DrawDifficulty(EncounterPageState& s) {
    const Palette& p = palette();
    const dnd::Encounter& e = s.encounter;
    const int edition = settings().rulesEdition;
    std::vector<int> levels;
    const CampaignStore& camp = campaigns();
    const bool campaignParty = camp.active() && !camp.party.empty();
    if (campaignParty)
        for (const auto& m : camp.party) levels.push_back(m.level);
    else
        levels.assign(static_cast<std::size_t>(s.manualPartySize), s.manualPartyLevel);
    std::vector<int> xp;
    int unknown = 0;
    for (const auto& c : e.combatants()) {
        if (c.isPlayer || c.isLair) continue;
        xp.push_back(c.xp);
        if (c.xp == 0) ++unknown;
    }
    const auto r = dnd::rateEncounter(levels, xp, edition);
    const auto names = dnd::difficultyNames(edition);

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(p.textMuted, ICON_FA_SCALE_BALANCED "  Difficulty");
    ImGui::SameLine();
    DifficultyChip(r, edition);
    ImGui::SameLine(0, 16);
    if (edition == 2024 || r.multiplier == 1.0)
        ImGui::Text("%d XP", r.adjustedXp);
    else
        ImGui::Text("%d XP  (%d x %.1f)", r.adjustedXp, r.totalXp, r.multiplier);
    if (unknown > 0) {
        ImGui::SameLine();
        ImGui::TextColored(p.warning, ICON_FA_CIRCLE_EXCLAMATION);
        ui::Tooltip((std::to_string(unknown) + (unknown == 1 ? " monster has" : " monsters have") +
                     " no XP: add it from the bestiary or set XP in its row menu (Edit)")
                        .c_str());
    }
    ImGui::SameLine(0, 16);
    ImGui::TextColored(p.textMuted, "%s rules", edition == 2024 ? "2024" : "2014");
    ImGui::SameLine(0, 16);
    std::string party;
    if (campaignParty) {
        party = std::to_string(levels.size()) + " PCs from " + camp.campaign->name();
    } else {
        party = std::to_string(s.manualPartySize) + " PCs at level " + std::to_string(s.manualPartyLevel);
    }
    if (ImGui::SmallButton((std::string(ICON_FA_USERS "  ") + party + "###party").c_str()))
        ImGui::OpenPopup("party_popup");
    if (ImGui::BeginPopup("party_popup")) {
        if (campaignParty) {
            for (const auto& m : camp.party) ImGui::Text("%s - level %d", m.name.c_str(), m.level);
            ui::WrapText(p.textMuted, "Levels come from the campaign party (Campaign page).");
        } else {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ImGui::InputInt("Characters", &s.manualPartySize);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
            ImGui::InputInt("Level", &s.manualPartyLevel);
            s.manualPartySize = std::clamp(s.manualPartySize, 1, 12);
            s.manualPartyLevel = std::clamp(s.manualPartyLevel, 1, 20);
            ui::WrapText(p.textMuted, "Open a campaign with a party to use its levels.");
        }
        ImGui::EndPopup();
    }

    // Meter: thresholds as tick marks, the encounter's XP as the fill.
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = ImGui::GetFontSize() * 0.45f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, height + ImGui::GetFontSize() * 1.3f));
    if (r.thresholds.empty() || r.thresholds.back() <= 0) return;
    const float maxXp = static_cast<float>(r.thresholds.back()) * 1.25f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto xAt = [&](float value) { return origin.x + width * std::min(value / maxXp, 1.0f); };
    dl->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                      ImGui::GetColorU32(ui::WithAlpha(p.border, 0.6f)), height);
    dl->AddRectFilled(origin, ImVec2(xAt(static_cast<float>(r.adjustedXp)), origin.y + height),
                      DifficultyColorU32(r.rating, edition), height);
    for (int t = 0; t < static_cast<int>(names.size()); ++t) {
        const float x = xAt(static_cast<float>(r.thresholds[static_cast<std::size_t>(t)]));
        dl->AddLine(ImVec2(x, origin.y - 2), ImVec2(x, origin.y + height + 2), ImGui::GetColorU32(p.text), 1.5f);
        const std::string label =
            names[static_cast<std::size_t>(t)] + " " + std::to_string(r.thresholds[static_cast<std::size_t>(t)]);
        const float w = ImGui::CalcTextSize(label.c_str()).x;
        dl->AddText(ImVec2(std::clamp(x - w * 0.5f, origin.x, origin.x + width - w), origin.y + height + 3),
                    r.rating == t ? DifficultyColorU32(t, edition) : ImGui::GetColorU32(p.textMuted), label.c_str());
    }
}

void DrawTurnBanner(EncounterPageState& s, ToolContext& ctx) {
    dnd::Encounter& e = s.encounter;
    const Palette& p = palette();
    const bool empty = e.combatants().empty();

    if (!e.started()) {
        ImGui::TextColored(p.textMuted, empty ? "Add combatants above, roll initiative, then start combat."
                                              : "Roll initiative (or type it in), then start combat.");
        ImGui::BeginDisabled(empty);
        if (ImGui::Button(ICON_FA_DICE_D20 "  Roll initiative (all)")) e.rollInitiative(ctx.rng, true);
        ui::Tooltip("Rolls d20 + modifier for everyone and sorts");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_DICE_D20 "  Roll for NPCs only")) e.rollInitiative(ctx.rng, false);
        ui::Tooltip("Keep the players' own rolls");
        ImGui::SameLine();
        if (ui::PrimaryButton(ICON_FA_PLAY "  Start combat")) {
            e.sortByInitiative();
            e.start();
            s.summary.reset();
            logEvent(s, "Combat starts");
            logTurn(s);
        }
        ImGui::EndDisabled();
        return;
    }

    const dnd::Combatant& active = e.combatants()[static_cast<std::size_t>(e.activeIndex())];
    // Next combatant who can act, for the "up next" hint.
    std::string upNext;
    const int n = static_cast<int>(e.combatants().size());
    for (int step = 1; step <= n; ++step) {
        const auto& c = e.combatants()[static_cast<std::size_t>((e.activeIndex() + step) % n)];
        if (!c.isDefeated()) {
            upNext = c.name;
            break;
        }
    }

    ImGui::BeginGroup();
    ui::SectionLabel(("Round " + std::to_string(e.round())).c_str());
    {
        ScopedFont font(fonts().heading, 1.9f);
        ImGui::TextColored(p.accent, active.isPlayer ? ICON_FA_USER : ICON_FA_DRAGON);
        ImGui::SameLine();
        ImGui::TextUnformatted(active.name.c_str());
    }
    ImGui::TextColored(p.textMuted, "Up next: %s", upNext.c_str());
    ImGui::EndGroup();

    const float bw = ImGui::GetFontSize() * 7.5f;
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - bw * 3 - ImGui::GetStyle().ItemSpacing.x * 2 +
                    ImGui::GetCursorPosX() - ImGui::GetStyle().WindowPadding.x + 16.0f);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.8f));
    if (ImGui::Button(ICON_FA_BACKWARD "  Previous", ImVec2(bw, 0))) e.previousTurn();
    ui::Tooltip(ShortcutLabel("encounter.previous").c_str());
    ImGui::SameLine();
    if (ui::PrimaryButton("Next turn  " ICON_FA_FORWARD, ImVec2(bw, 0))) advanceTurn(s);
    ui::Tooltip(ShortcutLabel("encounter.next").c_str());
    ImGui::SameLine();
    if (ui::DangerButton(ICON_FA_FLAG_CHECKERED "  End combat", ImVec2(bw, 0)))
        ui::RequestConfirm(
            "End combat?", "Initiative order and HP are kept; the round counter resets.", "End combat", [&s] {
                PushHistory("encounter", ICON_FA_KHANDA, "Encounter",
                            "Combat ended after " + std::to_string(s.encounter.round()) + " rounds");
                s.summary = dnd::summarizeCombat(s.encounter, static_cast<int>(campaigns().party.size()));
                s.rewardTier = dnd::crTierFor(dnd::challengeForXp(s.summary->topXp));
                s.rewardHoard = false;
                s.rewardTitle.clear();
                s.rewardLines.clear();
                s.rewardLogged = false;
                logEvent(s, "Combat ends after " + std::to_string(s.encounter.round()) + " rounds");
                s.encounter.end();
            });
    ImGui::EndGroup();
}

// Small status widgets after a combatant's name: concentration, reaction, legendary actions
// and resistances.
void DrawCombatStatus(EncounterPageState& s, dnd::Combatant& c) {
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
    if (c.isPlayer)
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
        ImGui::SameLine();
        bool resolved = false, failed = false;
        const std::string roll =
            std::string(ICON_FA_DICE_D20 "  Roll (") + (c->conSave >= 0 ? "+" : "") + std::to_string(c->conSave) + ")";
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
        if (ImGui::Button(ICON_FA_CHECK "  Passed")) resolved = true;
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
        ImGui::InputInt("rounds", &s.durationRounds);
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
                    if (ImGui::Selectable(other.name.c_str(), other.id == s.durationAnchor))
                        s.durationAnchor = other.id;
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
                if (ImGui::Selectable((e.name + " (" + e.source + ")").c_str())) {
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
            ImGui::InputInt("AC##cfx", &customAc, 0);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
            ImGui::InputInt("rounds##cfx", &customRounds, 0);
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
        if (ImGui::Button("Dismiss")) done = static_cast<int>(i);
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
        ImGui::InputInt("Amount", &s.exactHp, 0, 0); // typed values count even without Enter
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
                if (ImGui::Selectable(label.c_str(), s.damageType == t)) s.damageType = t;
            }
            ImGui::EndCombo();
        }
        if (!m) ui::Tooltip("Resistances apply to monsters added from the bestiary");
        if (ui::DangerButton("Damage") || enter) {
            dealDamage(s, c, s.exactHp, s.damageType);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Heal")) {
            s.encounter.heal(c.id, s.exactHp);
            logEvent(s, c.name + " heals " + std::to_string(s.exactHp) + " - " + std::to_string(c.hp) + "/" +
                            std::to_string(c.maxHp) + " HP");
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Temp HP")) {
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
    if (ImGui::SmallButton(ICON_FA_ELLIPSIS_VERTICAL)) ImGui::OpenPopup("row_menu");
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
        ImGui::InputInt("Max HP", &b.maxHp, 0);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::InputInt("AC", &b.armorClass, 0);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        ImGui::InputInt("Init mod", &b.initiativeModifier, 0);
        if (!b.isPlayer) {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
            ImGui::InputInt("XP", &b.xp, 0);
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
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("AC", ImGuiTableColumnFlags_WidthFixed, fs * 3.2f);
    ImGui::TableSetupColumn("HP", ImGuiTableColumnFlags_WidthFixed, fs * (compact ? 7.0f : 16.5f));
    ImGui::TableSetupColumn("Conditions", ImGuiTableColumnFlags_WidthStretch, compact ? 0.8f : 1.4f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, fs * 1.4f);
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
        ImGui::InputInt("##init", &c.initiative, 0);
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
            {
                ScopedFont font(fonts().heading, 1.05f);
                ImGui::TextUnformatted(c.name.c_str());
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
            DrawCombatStatus(s, c);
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
            DrawHpCell(s, c, compact);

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

// ---- Following TaleSpire's initiative (the Symbiote) -----------------------------------------

std::string matchesPath() { return dnd::userFile("talespire_matches.txt"); }

std::string lowerName(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Monster picked for a TaleSpire name (lowercase base name -> monster key), remembered across runs.
std::map<std::string, std::string>& taleSpireMatches() {
    static std::map<std::string, std::string> matches = [] {
        std::map<std::string, std::string> m;
        if (const auto text = dnd::readTextFile(matchesPath())) {
            std::istringstream in(*text);
            std::string line;
            while (std::getline(in, line)) {
                const auto tab = line.find('\t');
                if (tab != std::string::npos && tab > 0) m[line.substr(0, tab)] = dnd::trim(line.substr(tab + 1));
            }
        }
        return m;
    }();
    return matches;
}

void rememberMatch(const std::string& name, const std::string& key) {
    auto& matches = taleSpireMatches();
    matches[lowerName(dnd::baseCreatureName(name))] = key;
    std::string text;
    for (const auto& [n, k] : matches) text.append(n).append("\t").append(k).append("\n");
    dnd::writeFileAtomic(matchesPath(), text);
}

bool needsMonster(const dnd::Combatant& c) {
    return !c.taleSpireId.empty() && !c.isPlayer && c.monster.empty() && !c.hpTracked;
}

dnd::Rng& followRng() {
    static dnd::Rng rng;
    return rng;
}

// Gives a combatant a monster's stats: HP average or rolled (the Add monster setting), AC, XP...
void applyMonster(EncounterPageState& s, dnd::Combatant& c, const dnd::Monster& m) {
    c.monster = m.key();
    c.maxHp = m.hitPoints;
    if (s.rollHp)
        if (const auto dice = dnd::DiceExpression::parse(m.hitDice))
            c.maxHp = std::max(1, dice->roll(followRng()).total);
    c.hp = c.maxHp;
    c.hpTracked = true;
    c.initiativeModifier = m.initiativeBonus;
    c.armorClass = m.armorClass;
    c.xp = m.xp;
    c.conSave = MonsterSaveBonus(m, 2);
    c.legendaryActions = m.legendaryActions;
    c.legendaryResistances = m.legendaryResistances;
}

// The monster for a TaleSpire name: remembered pick, else a monster with that (base) name.
const dnd::Monster* monsterForName(const std::string& name) {
    const std::string base = dnd::baseCreatureName(name);
    const auto& matches = taleSpireMatches();
    if (const auto it = matches.find(lowerName(base)); it != matches.end())
        if (const dnd::Monster* m = FindMonster(it->second)) return m;
    if (const dnd::Monster* m = FindMonsterByName(base)) return m;
    return base != name ? FindMonsterByName(name) : nullptr;
}

const dnd::PartyMember* partyMemberForName(const std::string& name) {
    const std::string wanted = lowerName(name);
    for (const auto& m : campaigns().party)
        if (lowerName(m.name) == wanted) return &m;
    for (const auto& m : campaigns().party) { // "Elara" for "Elara Moonwhisper", or the reverse
        const std::string full = lowerName(m.name);
        if (full.rfind(wanted + " ", 0) == 0 || wanted.rfind(full + " ", 0) == 0) return &m;
    }
    return nullptr;
}

dnd::Combatant combatantForTurn(EncounterPageState& s, const dnd::TaleSpireTurn& turn) {
    dnd::Combatant c;
    c.name = turn.name;
    c.taleSpireId = turn.id;
    if (turn.pc) {
        c.isPlayer = true;
        if (const dnd::PartyMember* m = partyMemberForName(turn.name)) {
            c.maxHp = c.hp = m->maxHp;
            c.armorClass = m->armorClass;
            c.initiativeModifier = m->initiativeModifier;
        } else {
            c.hpTracked = false; // a PC that isn't in the party: TaleSpire only
        }
        return c;
    }
    if (const dnd::Monster* m = monsterForName(turn.name))
        applyMonster(s, c, *m);
    else
        c.hpTracked = false; // "Pick monster" on the Encounter page or in the Symbiote
    return c;
}

// TaleSpire's initiative changed: add new minis, reorder, and move the turn to match.
void applyTaleSpireQueue(EncounterPageState& s, const std::vector<dnd::TaleSpireTurn>& queue, int activeItem) {
    dnd::Encounter& e = s.encounter;
    std::vector<dnd::Combatant> combatants = e.combatants();
    const int activeId = e.activeIndex() >= 0 ? combatants[static_cast<std::size_t>(e.activeIndex())].id : 0;
    auto result = dnd::followTaleSpire(combatants, queue, activeItem);
    if (!result.missing.empty()) {
        std::vector<std::string> added;
        for (const std::size_t q : result.missing) {
            const int id = e.add(combatantForTurn(s, queue[q]));
            if (const dnd::Combatant* c = e.find(id)) added.push_back(c->name);
        }
        combatants = e.combatants();
        result = dnd::followTaleSpire(combatants, queue, activeItem);
        std::string names;
        for (const auto& n : added) names += (names.empty() ? "" : ", ") + n;
        logEvent(s, "From TaleSpire: " + names);
    }
    // Keep the current turn while reordering, then step to TaleSpire's turn.
    int keep = -1;
    for (std::size_t i = 0; i < combatants.size(); ++i)
        if (combatants[i].id == activeId) keep = static_cast<int>(i);
    e.restore(combatants, e.started() ? e.round() : 0, keep);
    if (result.activeIndex < 0) return; // TaleSpire's current turn isn't a creature we follow
    if (!e.started()) {
        e.restore(e.combatants(), 1, result.activeIndex);
        s.summary.reset();
        logEvent(s, "Combat starts (following TaleSpire)");
        logTurn(s);
        return;
    }
    if (e.activeIndex() == result.activeIndex) return;
    // One step forward or back goes through the normal turn change (timers, reactions, rounds).
    dnd::Encounter probe = e;
    probe.nextTurn();
    if (probe.activeIndex() == result.activeIndex) {
        advanceTurn(s);
        return;
    }
    probe = e;
    probe.previousTurn();
    if (probe.activeIndex() == result.activeIndex) {
        e.previousTurn();
        return;
    }
    // A jump (TaleSpire skipped ahead or a defeated creature's turn): wrapping counts a round.
    const int round = e.round() + (result.activeIndex < e.activeIndex() ? 1 : 0);
    e.restore(e.combatants(), round, result.activeIndex);
    logTurn(s);
}

void pickMonsterFor(EncounterPageState& s, int id, const dnd::Monster& m) {
    dnd::Combatant* c = s.encounter.find(id);
    if (!c) return;
    rememberMatch(c->name, m.key());
    // Every unmatched mini with the same base name gets it too ("Big Bad 1", "Big Bad 2").
    const std::string base = lowerName(dnd::baseCreatureName(c->name));
    for (auto& other : s.encounter.combatants())
        if (needsMonster(other) && lowerName(dnd::baseCreatureName(other.name)) == base) applyMonster(s, other, m);
    Toast(c->name + " is a " + m.name + " (remembered for next time)", ToastKind::Success);
}

std::vector<const dnd::Monster*> searchMonsters(const std::string& query, std::size_t limit) {
    std::vector<const dnd::Monster*> found;
    const std::string q = lowerName(dnd::trim(query));
    if (q.empty()) return found;
    for (const dnd::Monster* m : MonstersForEdition())
        if (lowerName(m->name).find(q) != std::string::npos) {
            found.push_back(m);
            if (found.size() >= limit) break;
        }
    return found;
}

void DrawPickMonsterPopup(EncounterPageState& s) {
    if (s.pickFor && !ImGui::IsPopupOpen("##pick_monster")) ImGui::OpenPopup("##pick_monster");
    if (!ImGui::BeginPopup("##pick_monster")) {
        s.pickFor = 0;
        return;
    }
    const dnd::Combatant* c = s.encounter.find(s.pickFor);
    if (!c) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::Text("Which monster is \"%s\"?", c->name.c_str());
    if (ImGui::IsWindowAppearing()) {
        s.pickSearch = dnd::baseCreatureName(c->name);
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18);
    ImGui::InputTextWithHint("##pick_search", "Search monsters", &s.pickSearch);
    ImGui::BeginChild("##pick_list", ImVec2(ImGui::GetFontSize() * 18, ImGui::GetFontSize() * 12));
    for (const dnd::Monster* m : searchMonsters(s.pickSearch, 60)) {
        const std::string label = m->name + "  (CR " + m->challenge + ", " + m->source + ")##" + m->key();
        if (ImGui::Selectable(label.c_str())) {
            pickMonsterFor(s, s.pickFor, *m);
            s.pickFor = 0;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

void DrawFollowToggle(EncounterPageState& s) {
    if (!SymbioteConnected() && !s.followTaleSpire) return;
    if (ImGui::Checkbox(ICON_FA_DICE_D20 "  Follow TaleSpire", &s.followTaleSpire) && s.followTaleSpire)
        Toast("Following TaleSpire's initiative: turns move when they move in TaleSpire", ToastKind::Info);
    ui::Tooltip("TaleSpire's initiative list sets the order and whose turn it is; HP, conditions and the rest stay "
                "in the app. New minis are matched to monsters by name.");
    if (s.followTaleSpire && !SymbioteConnected()) {
        ImGui::SameLine();
        ImGui::TextColored(palette().warning, ICON_FA_TRIANGLE_EXCLAMATION "  The Symbiote isn't connected");
    }
}

nlohmann::json segmentsJson(const std::string& text) {
    nlohmann::json out = nlohmann::json::array();
    for (const auto& seg : dnd::monsterTextSegments(text)) {
        nlohmann::json j = {{"t", seg.text}};
        if (!seg.roll.empty()) j["roll"] = seg.roll;
        if (seg.bold) j["b"] = true;
        out.push_back(j);
    }
    return out;
}

// "1d6 + 2" -> "1d6+2" (TaleSpire roll strings have no spaces).
std::string compactRoll(std::string roll) {
    roll.erase(std::remove(roll.begin(), roll.end(), ' '), roll.end());
    return roll;
}

nlohmann::json monsterJson(const dnd::Monster& m) {
    nlohmann::json sections = nlohmann::json::array();
    nlohmann::json attacks = nlohmann::json::array();
    auto section = [&](const char* title, const std::vector<dnd::MonsterFeature>& features, bool isActions) {
        if (features.empty()) return;
        nlohmann::json list = nlohmann::json::array();
        for (const auto& f : features) {
            nlohmann::json paragraphs = nlohmann::json::array();
            std::string hit, damage;
            for (const auto& text : f.text) {
                paragraphs.push_back(segmentsJson(text));
                for (const auto& seg : dnd::monsterTextSegments(text)) {
                    if (seg.roll.empty()) continue;
                    if (seg.roll.rfind("1d20", 0) == 0) {
                        if (hit.empty()) hit = compactRoll(seg.roll);
                    } else if (!hit.empty()) {
                        damage += (damage.empty() ? "" : "+") + compactRoll(seg.roll);
                    }
                }
            }
            list.push_back({{"name", dnd::monsterPlainText(f.name)}, {"text", paragraphs}});
            if (isActions && !hit.empty())
                attacks.push_back({{"name", dnd::monsterPlainText(f.name)}, {"hit", hit}, {"damage", damage}});
        }
        sections.push_back({{"title", title}, {"features", list}});
    };
    section("Traits", m.traits, false);
    section("Actions", m.actions, true);
    section("Bonus actions", m.bonusActions, true);
    section("Reactions", m.reactions, false);
    section("Legendary actions", m.legendary, true);
    return {{"name", m.name},
            {"source", m.source},
            {"sizeType", m.sizeType},
            {"ac", m.armorClass},
            {"armorNote", m.armorNote},
            {"hitDice", m.hitDice},
            {"speed", m.speed},
            {"stats", m.stats},
            {"saves", m.saves},
            {"skills", m.skills},
            {"senses", m.senses},
            {"languages", m.languages},
            {"resist", m.resistText},
            {"immune", m.immuneText},
            {"vulnerable", m.vulnerableText},
            {"conditionImmune", m.conditionImmune},
            {"challenge", m.challenge},
            {"sections", sections},
            {"attacks", attacks}};
}

// The creature for the Symbiote's Creature tab: the selected mini, else whoever's turn it is.
const dnd::Combatant* symbioteCreature(const EncounterPageState& s) {
    const dnd::Encounter& e = s.encounter;
    if (!s.selectedMini.empty())
        for (const auto& c : e.combatants())
            if (c.taleSpireId == s.selectedMini) return &c;
    if (e.activeIndex() >= 0) return &e.combatants()[static_cast<std::size_t>(e.activeIndex())];
    return nullptr;
}

nlohmann::json creatureJson(const EncounterPageState& s) {
    const dnd::Combatant* c = symbioteCreature(s);
    if (!c) return nullptr;
    nlohmann::json conditions = nlohmann::json::array();
    for (std::size_t i = 0; i < dnd::kConditionNames.size(); ++i)
        if (c->hasCondition(i)) conditions.push_back(static_cast<int>(i));
    int checkDc = 0;
    for (const auto& check : s.checks)
        if (check.id == c->id) checkDc = check.dc;
    nlohmann::json j = {{"id", c->id},
                        {"taleSpireId", c->taleSpireId},
                        {"selected", !s.selectedMini.empty() && c->taleSpireId == s.selectedMini},
                        {"name", c->name},
                        {"pc", c->isPlayer},
                        {"hp", c->hp},
                        {"maxHp", c->maxHp},
                        {"tempHp", c->tempHp},
                        {"hpTracked", c->hpTracked},
                        {"ac", c->armorClass},
                        {"defeated", c->isDefeated()},
                        {"needsMonster", needsMonster(*c)},
                        {"conditions", conditions},
                        {"concentrating", c->concentrating},
                        {"concentrationNote", c->concentrationNote},
                        {"concentrationDc", checkDc},
                        {"dying", c->isPlayer && c->hp <= 0 && c->hpTracked},
                        {"deathSuccesses", c->deathSuccesses},
                        {"deathFailures", c->deathFailures}};
    if (const dnd::Monster* m = FindMonster(c->monster)) j["monster"] = monsterJson(*m);
    return j;
}

dnd::Combatant* eventCombatant(EncounterPageState& s, const nlohmann::json& event) {
    return s.encounter.find(event.value("id", 0));
}

} // namespace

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

void RegisterTaleSpireFollow() {
    OnSymbioteEvent("initiative", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (!s.followTaleSpire || !event.contains("items") || !event["items"].is_array()) return;
        std::vector<dnd::TaleSpireTurn> queue;
        for (const auto& item : event["items"]) {
            if (!item.is_object()) continue;
            dnd::TaleSpireTurn turn;
            turn.id = item.value("id", std::string());
            turn.name = dnd::cleanCreatureName(item.value("name", std::string()));
            turn.pc = item.value("pc", false);
            if (!turn.id.empty() && !turn.name.empty()) queue.push_back(turn);
        }
        applyTaleSpireQueue(s, queue, event.value("active", -1));
    });
    OnSymbioteEvent("searchMonsters",
                    [](const nlohmann::json& event) { state().symbioteQuery = event.value("query", std::string()); });
    OnSymbioteEvent("pickMonster", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        const std::string id = event.value("id", std::string());
        const dnd::Monster* m = FindMonster(event.value("monster", std::string()));
        if (!m) return;
        for (const auto& c : s.encounter.combatants())
            if (c.taleSpireId == id) {
                pickMonsterFor(s, c.id, *m);
                return;
            }
    });
    AddSymbioteState("encounter", [] {
        const EncounterPageState& s = state();
        const dnd::Encounter& e = s.encounter;
        nlohmann::json entries = nlohmann::json::array();
        for (std::size_t i = 0; i < e.combatants().size(); ++i) {
            const dnd::Combatant& c = e.combatants()[i];
            entries.push_back({{"id", c.id},
                               {"taleSpireId", c.taleSpireId},
                               {"name", c.name},
                               {"pc", c.isPlayer},
                               {"hp", c.hp},
                               {"maxHp", c.maxHp},
                               {"tempHp", c.tempHp},
                               {"hpTracked", c.hpTracked},
                               {"defeated", c.isDefeated()},
                               {"needsMonster", needsMonster(c)},
                               {"monster", c.monster},
                               {"active", static_cast<int>(i) == e.activeIndex()}});
        }
        return nlohmann::json{{"follow", s.followTaleSpire}, {"round", e.round()}, {"entries", entries}};
    });
    // TaleSpire rolls: the roll history, and the combat log while combat runs (never hidden rolls).
    OnSymbioteEvent("roll", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        const std::string rollId = event.value("rollId", std::string());
        const std::string who = event.value("who", std::string());
        const bool hidden = event.value("gmOnly", false);
        std::string body;
        std::string firstName;
        if (event.contains("groups") && event["groups"].is_array())
            for (const auto& g : event["groups"]) {
                const std::string name = g.value("name", std::string());
                if (firstName.empty()) firstName = name;
                if (!body.empty()) body += "; ";
                body += (name.empty() ? "" : name + ": ") + std::to_string(g.value("total", 0));
                const std::string detail = g.value("detail", std::string());
                if (!detail.empty()) body += " (" + detail + ")";
            }
        if (body.empty()) return;
        const std::string text = (who.empty() ? "" : who + ": ") + body + (hidden ? " (hidden)" : "");
        if (!FillTaleSpireResult(firstName, "TaleSpire: " + text, rollId)) PushTaleSpireRoll(text, rollId, hidden);
        if (!hidden && s.encounter.started()) s.log.push_back({s.encounter.round(), "Roll: " + text, rollId});
    });
    OnSymbioteEvent("rollRemoved", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        const std::string rollId = event.value("rollId", std::string());
        if (rollId.empty()) return;
        RemoveTaleSpireRoll(rollId);
        s.log.erase(std::remove_if(s.log.begin(), s.log.end(),
                                   [&](const EncounterPageState::LogLine& l) { return l.taleSpireRoll == rollId; }),
                    s.log.end());
    });
    OnSymbioteEvent("select",
                    [](const nlohmann::json& event) { state().selectedMini = event.value("id", std::string()); });
    OnSymbioteEvent("damage", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (dnd::Combatant* c = eventCombatant(s, event); c && c->hpTracked)
            dealDamage(s, *c, std::max(0, event.value("amount", 0)), event.value("damageType", std::string()));
    });
    OnSymbioteEvent("heal", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        const int amount = std::max(0, event.value("amount", 0));
        if (!c || !c->hpTracked || amount == 0) return;
        s.encounter.heal(c->id, amount);
        logEvent(s, c->name + " heals " + std::to_string(amount) + " (from TaleSpire)");
    });
    OnSymbioteEvent("tempHp", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (dnd::Combatant* c = eventCombatant(s, event); c && c->hpTracked)
            s.encounter.grantTempHp(c->id, std::max(0, event.value("amount", 0)));
    });
    OnSymbioteEvent("condition", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        const int index = event.value("index", -1);
        if (!c || index < 0 || index >= static_cast<int>(dnd::kConditionNames.size())) return;
        const auto i = static_cast<std::size_t>(index);
        const bool on = event.value("on", false);
        if (on == c->hasCondition(i)) return;
        if (on)
            c->toggleCondition(i);
        else
            c->clearCondition(i);
        logEvent(s, c->name + (on ? " is " : " is no longer ") + dnd::toLower(dnd::kConditionNames[i]));
    });
    OnSymbioteEvent("concentration", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        if (!c) return;
        c->concentrating = event.value("on", false);
        if (event.contains("note")) c->concentrationNote = event.value("note", std::string());
        logEvent(s, c->name + (c->concentrating ? " concentrates" : " stops concentrating") +
                        (c->concentrationNote.empty() ? "" : " on " + c->concentrationNote));
    });
    OnSymbioteEvent("concentrationCheck", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        dnd::Combatant* c = eventCombatant(s, event);
        if (!c) return;
        const bool passed = event.value("passed", true);
        logEvent(s, c->name + (passed ? " keeps concentration" : " loses concentration") +
                        (c->concentrationNote.empty() ? "" : " on " + c->concentrationNote));
        if (!passed) c->concentrating = false;
        s.checks.erase(std::remove_if(s.checks.begin(), s.checks.end(),
                                      [&](const EncounterPageState::PendingCheck& k) { return k.id == c->id; }),
                       s.checks.end());
    });
    OnSymbioteEvent("deathSaves", [](const nlohmann::json& event) {
        EncounterPageState& s = state();
        if (dnd::Combatant* c = eventCombatant(s, event))
            s.encounter.setDeathSaves(c->id, event.value("successes", 0), event.value("failures", 0));
    });
    AddSymbioteState("creature", [] { return creatureJson(state()); });
    AddSymbioteState("conditionNames", [] { return dnd::kConditionNames; });
    AddSymbioteState("monsterSearch", [] {
        const std::string& query = state().symbioteQuery;
        nlohmann::json results = nlohmann::json::array();
        for (const dnd::Monster* m : searchMonsters(query, 20))
            results.push_back({{"key", m->key()}, {"name", m->name}, {"cr", m->challenge}, {"source", m->source}});
        return nlohmann::json{{"query", query}, {"results", results}};
    });
}

namespace {} // namespace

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
    ImGui::InputInt("##count", &count, 1);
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

    // Toolbar.
    ImGui::BeginDisabled(s.followTaleSpire);
    if (ImGui::Button(ICON_FA_ARROW_DOWN_9_1 "  Sort by initiative")) e.sortByInitiative();
    ImGui::SameLine();
    if (e.started()) {
        if (ImGui::Button(ICON_FA_DICE_D20 "  Re-roll initiative")) e.rollInitiative(ctx.rng, true);
        ImGui::SameLine();
    }
    ImGui::EndDisabled();
    if (campaigns().active()) {
        ImGui::BeginDisabled(campaigns().party.empty());
        if (ImGui::Button(ICON_FA_USERS "  Add party")) AddPartyToEncounter();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_PAW "  Add companions")) addCompanions(s);
        ui::Tooltip("Add the characters' companions (familiars, beast companions...): their HP stays in step with "
                    "the sheets");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FEATHER_POINTED "  Add to session note"))
            AppendToSession("Combat (" + std::to_string(e.combatants().size()) + " combatants)", CombatSummaryLines());
        ui::Tooltip(
            "Appends a combat summary (outcome, party HP and conditions, loot logged today) to today's session note");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save to campaign")) ImGui::OpenPopup("save_encounter");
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
        ImGui::SameLine();
    }
    if (ImGui::Button(ICON_FA_CHESS_PAWN "  TaleSpire minis")) ImGui::OpenPopup("##minis");
    ui::Tooltip("The TaleSpire minis to place for this encounter, with their HP and AC");
    DrawMinisPopup(e);
    ImGui::SameLine();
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

} // namespace MyApp
