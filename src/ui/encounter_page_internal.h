#pragma once

// The Encounter page's shared pieces (namespace MyApp::enc): its state and the functions its files call across.
// encounter_page.cpp draws the page and keeps the turn order; encounter_add.cpp adds combatants, encounter_rows.cpp
// draws the tracker's rows, encounter_panels.cpp the panels around it and encounter_talespire.cpp follows
// TaleSpire's initiative.

#include "core/dice_roller.h"
#include "core/encounter.h"
#include "core/note.h"
#include "core/statblock.h"
#include "ui/tools.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {
struct Monster;
}

namespace MyApp::enc {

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

EncounterPageState& state();
void logEvent(EncounterPageState& s, const std::string& text);
void logTurn(EncounterPageState& s);
void advanceTurn(EncounterPageState& s);
void dealDamage(EncounterPageState& s, dnd::Combatant& c, int amount, const std::string& type = "");
void DrawConcentrationChecks(EncounterPageState& s, ToolContext& ctx);
void DrawPendingDamage(EncounterPageState& s);
void DrawCombatantRows(EncounterPageState& s, bool defeatedOnly, const char* tableId);
void DrawCombatSummary(EncounterPageState& s, ToolContext& ctx);
void DrawCombatLog(EncounterPageState& s);
void DrawAddBar(EncounterPageState& s, ToolContext& ctx);
void DrawDifficulty(EncounterPageState& s);
void DrawTurnBanner(EncounterPageState& s, ToolContext& ctx);
const dnd::VaultNote* noteFor(const dnd::Combatant& c);
void addStatblock(const dnd::Statblock& sb, int count, dnd::Rng* rollWith = nullptr);
void addMonster(ToolContext& ctx, const dnd::Monster& m, int count, bool rollHp);
void saveAsStatblockNote(const dnd::Combatant& c, bool overwrite);
void DrawAddMonsterPopup(EncounterPageState& s, ToolContext& ctx);
void DrawNotePanel(EncounterPageState& s, ToolContext& ctx);
std::string nextName(const std::string& name);
bool validHp(const std::string& text);
void addFromForm(EncounterPageState& s, dnd::Rng& rng);
void removeWithUndo(EncounterPageState& s, int id);
void DrawTemplatePopup(EncounterPageState& s, ToolContext& ctx);
bool needsMonster(const dnd::Combatant& c);
void DrawPickMonsterPopup(EncounterPageState& s);
void DrawFollowToggle(EncounterPageState& s);

} // namespace MyApp::enc
