#pragma once

#include "core/character.h"
#include "core/rng.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace dnd {

// The standard 5e conditions, stored as bits in Combatant::conditions.
inline constexpr std::array<const char*, 15> kConditionNames = {
    "Blinded",   "Charmed",   "Deafened", "Exhaustion", "Frightened", "Grappled", "Incapacitated", "Invisible",
    "Paralyzed", "Petrified", "Poisoned", "Prone",      "Restrained", "Stunned",  "Unconscious"};

// A condition that ends after a number of rounds, counted at the start or end of a
// chosen creature's turn (the affected creature itself, or e.g. the caster).
struct ConditionTimer {
    std::size_t condition = 0; // index into kConditionNames
    int rounds = 1;            // turns of `anchorId` left
    int anchorId = 0;          // combatant whose turn counts (0 or missing: the affected creature)
    bool atEnd = true;         // count at the end (true) or start (false) of that turn
};

struct Combatant {
    int id = 0; // assigned by Encounter::add
    std::string name;
    int initiativeModifier = 0;
    int initiative = 0;
    int tieBreak = 0; // a d20 roll-off for initiative ties (after the modifier); Encounter::add rolls it
    int maxHp = 1;
    int hp = 1;
    int armorClass = 10;
    bool isPlayer = false;
    std::uint32_t conditions = 0;
    std::string monster; // 5etools bestiary key ("Goblin|MM") for the stat block card, or ""
    int xp = 0;          // XP value (from the monster's CR); counts towards encounter difficulty
    int tempHp = 0;      // absorbs damage first
    bool concentrating = false;
    std::string concentrationNote;                              // e.g. the spell
    int conSave = 0;                                            // Constitution save bonus (concentration checks)
    bool reactionUsed = false;                                  // reset at the start of its turn
    int legendaryActions = 0, legendaryActionsUsed = 0;         // per round, reset at the start of its turn
    int legendaryResistances = 0, legendaryResistancesUsed = 0; // per day
    bool isLair = false;    // "Lair actions" entry: initiative 20, loses ties, no HP
    std::string playerName; // name on the Player View ("" = the real name, "???" = hidden)
    int visibility = 0;     // what players see: 0 name and health word, 1 name only, 2 nothing (left out)
    std::string companionOf, companionName; // a character's companion (HP kept in sync with its sheet)
    std::string form;                       // a PC in Wild Shape: the beast's name (AC from the sheet)
    std::vector<ConditionTimer> timers;
    std::vector<CharacterEffect> effects;      // Bless, Bane, Haste...: counted down at the start of its turn
    int deathSuccesses = 0, deathFailures = 0; // PCs at 0 HP (0-3 each); cleared when healed
    std::string taleSpireId;                   // the TaleSpire mini it follows ("" = none)
    bool hpTracked = true; // false: HP unknown (a TaleSpire mini with no monster or party member yet)

    bool hasCondition(std::size_t index) const { return (conditions >> index) & 1u; }
    void toggleCondition(std::size_t index) { conditions ^= (1u << index); }
    // Defeated monsters are skipped in the turn order; players still get turns (death saves).
    bool isDefeated() const { return !isPlayer && !isLair && hp <= 0; }
    bool isDying() const { return isPlayer && hp <= 0 && deathSuccesses < 3 && deathFailures < 3; }
    bool isStable() const { return isPlayer && hp <= 0 && deathSuccesses >= 3 && deathFailures < 3; }
    bool isDead() const { return isPlayer && hp <= 0 && deathFailures >= 3; }
    // Removes the condition and its timer.
    void clearCondition(std::size_t index);
    const ConditionTimer* timerFor(std::size_t index) const;
};

class Encounter {
public:
    // Adds a combatant and returns its id. HP is clamped to [0, maxHp].
    int add(Combatant combatant);
    void remove(int id);
    // Replaces the whole encounter (used when loading saved state). Ids are kept;
    // activeIndex/round are clamped to valid values.
    void restore(std::vector<Combatant> combatants, int round, int activeIndex);
    // Moves the combatant at index `from` to index `to` (manual tie-breaking). The active
    // turn stays with the same combatant.
    void move(int from, int to);
    int indexOf(int id) const; // -1 if not found
    void clear();

    // Rolls d20 + modifier for every combatant (or only non-players), then sorts.
    void rollInitiative(Rng& rng, bool includePlayers = true);
    // Highest initiative first; ties broken by modifier, then name.
    void sortByInitiative();

    // Starts combat at round 1 with the first combatant that isn't defeated.
    void start();
    void end();
    // Advances the turn; returns messages for what happened (conditions that ended).
    std::vector<std::string> nextTurn();
    void previousTurn();

    struct DamageResult {
        int dealt = 0;           // HP lost (after temporary HP)
        int absorbed = 0;        // taken by temporary HP
        int concentrationDc = 0; // > 0: the creature is concentrating and must save
        int deathFailures = 0;   // death save failures added (a PC hit at 0 HP, or massive damage)
    };
    // `amount` is the damage after resistances (see adjustDamage).
    DamageResult applyDamage(int id, int amount);
    // Healing a PC above 0 HP clears its death saves.
    void heal(int id, int amount);
    // Death saves of a PC at 0 HP (clamped to 0-3), as recorded from the table.
    void setDeathSaves(int id, int successes, int failures);
    // A natural 20 on a death save: back to 1 HP, saves cleared. A natural 1 counts two failures.
    void deathSaveNatural20(int id);
    void deathSaveNatural1(int id);
    // Temporary HP don't stack: keeps the higher value.
    void grantTempHp(int id, int amount);

    // Adds a "Lair actions" entry at initiative 20 (once). Returns its id.
    int addLair(const std::string& name);

    Combatant* find(int id);
    const std::vector<Combatant>& combatants() const { return combatants_; }
    std::vector<Combatant>& combatants() { return combatants_; }
    bool started() const { return round_ > 0; }
    int round() const { return round_; }
    // Index of the combatant whose turn it is, or -1 when combat hasn't started.
    int activeIndex() const { return active_; }

private:
    void beginTurn(Combatant& c, std::vector<std::string>& messages, bool tickEffectRounds = true);
    void endTurn(Combatant& c, std::vector<std::string>& messages);
    void tickTimers(int anchorId, bool atEnd, std::vector<std::string>& messages);
    int activeId() const;
    void setActiveById(int id);

    std::vector<Combatant> combatants_;
    int nextId_ = 1;
    int round_ = 0;
    int active_ = -1;
};

// A copy of the combatants for an encounter template: PCs dropped, everyone else at full
// HP with no initiative, conditions or other combat state.
std::vector<Combatant> templateCombatants(const std::vector<Combatant>& combatants);

struct CombatSummary {
    int rounds = 0;
    std::vector<std::string> defeated; // monster names
    int xpTotal = 0;                   // XP of the defeated monsters
    int pcs = 0;                       // characters sharing the XP
    int xpEach = 0;                    // xpTotal / pcs (rounded down)
    int topXp = 0;                     // XP of the toughest defeated monster (its CR sets the loot level)
};

// Summary of a fight. `partySize` is used when no PCs are in the encounter (0 = none).
CombatSummary summarizeCombat(const Encounter& encounter, int partySize = 0);

// Damage after resistance (half, rounded down), immunity (0) or vulnerability (double).
// Types are matched case-insensitively; an empty type is never adjusted.
int adjustDamage(int amount, const std::string& type, const std::vector<std::string>& resist,
                 const std::vector<std::string>& immune, const std::vector<std::string>& vulnerable);

// Concentration save DC for a hit: max(10, half the damage), at most 30.
int concentrationDc(int damage);

} // namespace dnd
