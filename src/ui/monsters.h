#pragma once

// 5etools monsters for the encounter tracker: lookup, the edition-filtered list, and the
// stat block card with rollable attacks, damage, saves and checks.

#include "core/bestiary.h"
#include "ui/history.h"
#include "ui/tools.h"

#include <string>
#include <vector>

namespace MyApp {

// Monster by key ("Goblin|MM"), or nullptr. Loads the 5etools data on first use.
const dnd::Monster* FindMonster(const std::string& key);

// Monsters for the rules edition chosen in Settings, sorted by name.
const std::vector<const dnd::Monster*>& MonstersForEdition();

// Monster by name for the current rules edition (2024 renames such as Veteran -> Warrior
// Veteran are followed), falling back to any source. nullptr if unknown.
const dnd::Monster* FindMonsterByName(const std::string& name);

// Saving throw bonus for an ability (0 STR .. 5 CHA): the listed save, else the modifier.
int MonsterSaveBonus(const dnd::Monster& m, int ability);

// Full stat block. `who` names the roller in toasts and the roll history ("Goblin 2").
void DrawMonsterCard(ToolContext& ctx, const dnd::Monster& m, const std::string& who);

// Draws 5etools-tagged text (word-wrapped; dice and attack bonuses are clickable rolls).
void DrawTaggedText(ToolContext& ctx, const std::string& text, const std::string& who = "");
void DrawTaggedText(ToolContext& ctx, const std::vector<dnd::TextSegment>& segments, const std::string& who = "");

// Rolls a formula for the stat block card: toast + roll history. Returns false if invalid.
// Goes to TaleSpire instead when `target` (or the Settings choice) says so.
bool RollForMonster(ToolContext& ctx, const std::string& who, const std::string& what, const std::string& formula,
                    RollTarget target = RollTarget::Default);

} // namespace MyApp
