#include "test_framework.h"

#include "core/bestiary.h"
#include "core/encounter.h"
#include "core/loot.h"
#include "core/session.h"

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

TEST(encounter_condition_timers) {
    dnd::Encounter e;
    const int a = e.add(make("Caster", 20));
    const int b = e.add(make("Goblin", 10));
    e.sortByInitiative();
    e.start(); // Caster's turn
    dnd::Combatant* g = e.find(b);
    g->toggleCondition(11);                 // Prone
    g->timers.push_back({11, 1, a, false}); // until the start of the caster's next turn
    g->toggleCondition(4);                  // Frightened
    g->timers.push_back({4, 2, b, true});   // 2 rounds, end of the goblin's turns
    CHECK(e.nextTurn().empty());            // Goblin's turn
    auto messages = e.nextTurn();           // end of goblin's turn 1, start of caster's turn: prone ends
    CHECK(messages.size() == 1 && messages[0] == "Goblin is no longer prone");
    CHECK(!g->hasCondition(11) && g->hasCondition(4));
    e.nextTurn();            // Goblin
    messages = e.nextTurn(); // end of goblin's second turn: frightened ends
    CHECK(messages.size() == 1 && !g->hasCondition(4) && g->timers.empty());
}

TEST(encounter_temp_hp_and_concentration) {
    dnd::Encounter e;
    const int id = e.add(make("Mage", 10, 0, false, 30));
    dnd::Combatant* m = e.find(id);
    e.grantTempHp(id, 5);
    e.grantTempHp(id, 3); // doesn't stack
    CHECK(m->tempHp == 5);
    m->concentrating = true;
    auto r = e.applyDamage(id, 8);
    CHECK(r.absorbed == 5 && r.dealt == 3 && m->hp == 27 && m->tempHp == 0);
    CHECK(r.concentrationDc == 10);
    r = e.applyDamage(id, 26);
    CHECK(r.concentrationDc == 13);
    CHECK(dnd::concentrationDc(100) == 30);
}

TEST(encounter_damage_types) {
    const std::vector<std::string> resist = {"fire"}, immune = {"poison"}, vulnerable = {"cold"};
    CHECK(dnd::adjustDamage(9, "Fire", resist, immune, vulnerable) == 4);
    CHECK(dnd::adjustDamage(9, "poison", resist, immune, vulnerable) == 0);
    CHECK(dnd::adjustDamage(9, "cold", resist, immune, vulnerable) == 18);
    CHECK(dnd::adjustDamage(9, "", resist, immune, vulnerable) == 9);
}

TEST(encounter_lair_and_turn_resets) {
    dnd::Encounter e;
    const int dragon = e.add(make("Dragon", 20));
    const int lair = e.addLair("Lair actions");
    CHECK(e.addLair("again") == lair);
    e.sortByInitiative();
    CHECK(e.combatants()[0].id == dragon && e.combatants()[1].isLair); // lair loses the tie at 20
    dnd::Rng rng(1);
    e.rollInitiative(rng);
    CHECK(e.find(lair)->initiative == 20);
    dnd::Combatant* d = e.find(dragon);
    d->legendaryActions = 3;
    d->legendaryActionsUsed = 2;
    d->reactionUsed = true;
    e.start();
    while (e.combatants()[static_cast<std::size_t>(e.activeIndex())].id != dragon) e.nextTurn();
    CHECK(d->legendaryActionsUsed == 0 && !d->reactionUsed);
    e.applyDamage(lair, 50);
    CHECK(!e.find(lair)->isDefeated());
}

TEST(encounter_template_and_summary) {
    dnd::Encounter e;
    e.add(make("Elara", 15, 0, true, 20));
    e.add(make("Brom", 12, 0, true, 30));
    dnd::Combatant g = make("Goblin 1", 10);
    g.xp = 50;
    g.monster = "Goblin|MM";
    const int g1 = e.add(g);
    g.name = "Goblin 2";
    e.add(g);
    e.sortByInitiative();
    e.start();
    e.nextTurn();
    e.nextTurn();
    e.nextTurn();
    e.nextTurn(); // round 2
    e.find(g1)->toggleCondition(11);
    e.applyDamage(g1, 20);
    const auto summary = dnd::summarizeCombat(e);
    CHECK(summary.rounds == 2 && summary.defeated.size() == 1 && summary.defeated[0] == "Goblin 1");
    CHECK(summary.xpTotal == 50 && summary.pcs == 2 && summary.xpEach == 25);
    const auto t = dnd::templateCombatants(e.combatants());
    CHECK(t.size() == 2);
    for (const auto& c : t)
        CHECK(c.hp == c.maxHp && c.initiative == 0 && c.conditions == 0 && c.monster == "Goblin|MM");
    dnd::Encounter monstersOnly;
    monstersOnly.restore(t, 0, -1);
    monstersOnly.applyDamage(t[0].id, 99);
    CHECK(dnd::summarizeCombat(monstersOnly, 4).xpEach == 12); // party size used when no PCs are present
}

TEST(encounter_death_saves) {
    dnd::Encounter e;
    const int pc = e.add(make("Elara", 10, 0, true, 20));
    dnd::Combatant& c = *e.find(pc);
    e.applyDamage(pc, 25); // 5 left over after 0: not massive
    CHECK(c.hp == 0 && c.isDying() && c.deathFailures == 0);
    e.setDeathSaves(pc, 2, 1);
    CHECK(c.deathSuccesses == 2 && c.deathFailures == 1);
    const auto hit = e.applyDamage(pc, 3); // hit at 0 HP: one failure
    CHECK(hit.deathFailures == 1 && c.deathFailures == 2);
    e.deathSaveNatural1(pc);
    CHECK(c.deathFailures == 3 && c.isDead() && !c.isDying());
    e.heal(pc, 5);
    CHECK(c.hp == 5 && c.deathSuccesses == 0 && c.deathFailures == 0);

    e.applyDamage(pc, 5);
    e.setDeathSaves(pc, 3, 0);
    CHECK(c.isStable());
    e.applyDamage(pc, 1); // damage ends stability
    CHECK(!c.isStable() && c.deathSuccesses == 0 && c.deathFailures == 1);
    e.deathSaveNatural20(pc);
    CHECK(c.hp == 1 && c.deathFailures == 0);

    e.applyDamage(pc, 21); // 20 left over = HP maximum: instant death
    CHECK(c.isDead());
    e.setDeathSaves(pc, 9, -2);
    CHECK(c.deathSuccesses == 3 && c.deathFailures == 0);

    const int goblin = e.add(make("Goblin", 5, 0, false, 7));
    e.applyDamage(goblin, 50);
    CHECK(e.find(goblin)->deathFailures == 0 && !e.find(goblin)->isDead());
}

TEST(encounter_reward_level) {
    CHECK(dnd::challengeForXp(0) == 0);
    CHECK(dnd::challengeForXp(100) == 0);
    CHECK(dnd::challengeForXp(1800) == 5);
    CHECK(dnd::challengeForXp(2000) == 5);
    CHECK(dnd::challengeForXp(155000) == 30);
    CHECK(dnd::crTierFor(dnd::challengeForXp(1800)) == 1);
    CHECK(dnd::crTierFor(0) == 0);
    CHECK(dnd::crTierFor(17) == 3);
}

TEST(initiative_ties_by_modifier_then_roll_off) {
    dnd::Encounter e;
    dnd::Combatant a, b, c;
    a.name = "Aria";
    a.initiative = 15;
    a.initiativeModifier = 1;
    a.tieBreak = 18;
    b.name = "Bram";
    b.initiative = 15;
    b.initiativeModifier = 3; // higher DEX wins the tie
    b.tieBreak = 2;
    c.name = "Cass";
    c.initiative = 15;
    c.initiativeModifier = 1;
    c.tieBreak = 19; // same modifier as Aria: the roll-off decides
    e.add(a);
    e.add(b);
    e.add(c);
    e.sortByInitiative();
    CHECK(e.combatants()[0].name == "Bram" && e.combatants()[1].name == "Cass" && e.combatants()[2].name == "Aria");
    dnd::Combatant d;
    d.name = "Dax";
    e.add(d);
    CHECK(e.combatants().back().tieBreak >= 1 && e.combatants().back().tieBreak <= 20); // rolled when added
}

TEST(encounter_effects_count_down) {
    dnd::Encounter e;
    dnd::Combatant a;
    a.name = "Goblin";
    a.initiative = 15;
    dnd::Combatant b;
    b.name = "Orc";
    b.initiative = 10;
    const int goblin = e.add(a);
    e.add(b);
    dnd::CharacterEffect shield;
    shield.name = "Shield";
    shield.ac = 5;
    shield.rounds = 1;
    dnd::CharacterEffect bless;
    bless.name = "Bless";
    bless.rounds = 2;
    e.find(goblin)->effects = {shield, bless};
    e.sortByInitiative();
    e.start();                    // the goblin's turn
    auto messages = e.nextTurn(); // the orc's
    CHECK(messages.empty() && e.find(goblin)->effects.size() == 2);
    messages = e.nextTurn(); // the goblin's again: Shield ends at the start of its turn
    CHECK(messages.size() == 1 && messages[0] == "Goblin: Shield ended" && e.find(goblin)->effects.size() == 1);
    e.nextTurn();
    messages = e.nextTurn();
    CHECK(messages.size() == 1 && messages[0] == "Goblin: Bless ended" && e.find(goblin)->effects.empty());
    // Saved with the session.
    e.find(goblin)->effects = {bless};
    dnd::SessionState state;
    state.encounter = e;
    const auto back = dnd::sessionFromJson(dnd::sessionToJson(state));
    CHECK(back && back->encounter.combatants().size() == 2);
    bool found = false;
    for (const auto& c : back->encounter.combatants())
        if (c.name == "Goblin") found = c.effects.size() == 1 && c.effects[0].rounds == 2;
    CHECK(found);
}
