#include "test_framework.h"

#include "core/encounter.h"

namespace {
dnd::Combatant make(const char* name, int initiative, int mod = 0, bool player = false, int hp = 10) {
    dnd::Combatant c;
    c.name = name;
    c.initiative = initiative;
    c.initiativeModifier = mod;
    c.isPlayer = player;
    c.maxHp = hp;
    c.hp = hp;
    return c;
}
} // namespace

TEST(encounter_sort_by_initiative_with_tiebreak) {
    dnd::Encounter e;
    e.add(make("Low", 5));
    e.add(make("TieLowMod", 15, 1));
    e.add(make("High", 20));
    e.add(make("TieHighMod", 15, 3));
    e.sortByInitiative();
    const auto& c = e.combatants();
    CHECK(c[0].name == "High");
    CHECK(c[1].name == "TieHighMod");
    CHECK(c[2].name == "TieLowMod");
    CHECK(c[3].name == "Low");
}

TEST(encounter_roll_initiative_in_range) {
    dnd::Rng rng(10);
    dnd::Encounter e;
    e.add(make("Goblin", 0, 2));
    e.add(make("Hero", 7, 1, true));
    e.rollInitiative(rng, false);
    for (const auto& c : e.combatants()) {
        if (c.isPlayer)
            CHECK(c.initiative == 7); // players keep their manual roll
        else
            CHECK(c.initiative >= 3 && c.initiative <= 22);
    }
}

TEST(encounter_turns_wrap_and_increment_round) {
    dnd::Encounter e;
    e.add(make("A", 20));
    e.add(make("B", 10));
    CHECK(!e.started());
    e.start();
    CHECK(e.round() == 1 && e.activeIndex() == 0);
    e.nextTurn();
    CHECK(e.round() == 1 && e.activeIndex() == 1);
    e.nextTurn();
    CHECK(e.round() == 2 && e.activeIndex() == 0);
    e.previousTurn();
    CHECK(e.round() == 1 && e.activeIndex() == 1);
}

TEST(encounter_skips_defeated_monsters_not_players) {
    dnd::Encounter e;
    e.add(make("A", 20));
    const int goblin = e.add(make("Goblin", 15));
    const int hero = e.add(make("Hero", 10, 0, true));
    e.applyDamage(goblin, 100);
    e.applyDamage(hero, 100);
    e.start();
    e.nextTurn();
    CHECK(e.combatants()[e.activeIndex()].name == "Hero");
}

TEST(encounter_hp_clamped) {
    dnd::Encounter e;
    const int id = e.add(make("A", 1, 0, false, 10));
    e.applyDamage(id, 25);
    CHECK(e.find(id)->hp == 0);
    e.heal(id, 50);
    CHECK(e.find(id)->hp == 10);
    e.applyDamage(id, -5); // negative damage is ignored
    CHECK(e.find(id)->hp == 10);
}

TEST(encounter_remove_keeps_active_turn) {
    dnd::Encounter e;
    const int a = e.add(make("A", 30));
    e.add(make("B", 20));
    const int c = e.add(make("C", 10));
    e.start();
    e.nextTurn(); // B's turn
    e.remove(a);
    CHECK(e.combatants()[e.activeIndex()].name == "B");
    e.remove(c);
    CHECK(e.combatants()[e.activeIndex()].name == "B");
    e.remove(e.combatants()[0].id);
    CHECK(!e.started());
}

TEST(encounter_remove_active_moves_to_next) {
    dnd::Encounter e;
    e.add(make("A", 30));
    const int b = e.add(make("B", 20));
    e.add(make("C", 10));
    e.start();
    e.nextTurn();
    e.remove(b);
    CHECK(e.combatants()[e.activeIndex()].name == "C");
}

TEST(encounter_conditions_toggle) {
    dnd::Combatant c;
    c.toggleCondition(4);
    CHECK(c.hasCondition(4));
    CHECK(!c.hasCondition(3));
    c.toggleCondition(4);
    CHECK(c.conditions == 0);
}

TEST(encounter_move_keeps_active) {
    dnd::Encounter e;
    e.add(make("A", 30));
    e.add(make("B", 20));
    const int c = e.add(make("C", 10));
    e.start(); // A's turn
    e.move(2, 0);
    CHECK(e.combatants()[0].name == "C" && e.combatants()[1].name == "A");
    CHECK(e.combatants()[e.activeIndex()].name == "A");
    CHECK(e.indexOf(c) == 0);
    e.move(0, 5); // out of range: ignored
    CHECK(e.combatants()[0].name == "C");
    CHECK(e.indexOf(9999) == -1);
}
