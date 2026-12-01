#pragma once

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

struct Combatant {
    int id = 0; // assigned by Encounter::add
    std::string name;
    int initiativeModifier = 0;
    int initiative = 0;
    int maxHp = 1;
    int hp = 1;
    int armorClass = 10;
    bool isPlayer = false;
    std::uint32_t conditions = 0;
    std::string monster; // 5etools bestiary key ("Goblin|MM") for the stat block card, or ""
    int xp = 0;          // XP value (from the monster's CR); counts towards encounter difficulty

    bool hasCondition(std::size_t index) const { return (conditions >> index) & 1u; }
    void toggleCondition(std::size_t index) { conditions ^= (1u << index); }
    // Defeated monsters are skipped in the turn order; players still get turns (death saves).
    bool isDefeated() const { return !isPlayer && hp <= 0; }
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
    void nextTurn();
    void previousTurn();

    void applyDamage(int id, int amount);
    void heal(int id, int amount);

    Combatant* find(int id);
    const std::vector<Combatant>& combatants() const { return combatants_; }
    std::vector<Combatant>& combatants() { return combatants_; }
    bool started() const { return round_ > 0; }
    int round() const { return round_; }
    // Index of the combatant whose turn it is, or -1 when combat hasn't started.
    int activeIndex() const { return active_; }

private:
    int activeId() const;
    void setActiveById(int id);

    std::vector<Combatant> combatants_;
    int nextId_ = 1;
    int round_ = 0;
    int active_ = -1;
};

} // namespace dnd
