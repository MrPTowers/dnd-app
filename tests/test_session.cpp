#include "test_framework.h"

#include "core/session.h"

TEST(session_round_trip) {
    dnd::SessionState state;
    state.history = {{"21:40", "d20", "DC", "Hard: DC 21", "dc"}, {"21:35", "coins", "Loot", "Hoard: 120 gp", "loot"}};
    dnd::Combatant goblin;
    goblin.name = "Goblin \"Snik\"";
    goblin.maxHp = 7;
    goblin.hp = 3;
    goblin.initiative = 14;
    goblin.toggleCondition(11);
    dnd::Combatant elm;
    elm.name = "Elm";
    elm.isPlayer = true;
    elm.maxHp = elm.hp = 24;
    elm.initiative = 18;
    state.encounter.add(elm);
    state.encounter.add(goblin);
    state.encounter.sortByInitiative();
    state.encounter.start();
    state.encounter.nextTurn();

    const auto back = dnd::sessionFromJson(dnd::sessionToJson(state));
    CHECK(back.has_value());
    if (!back) return;
    CHECK(back->history == state.history);
    const auto& c = back->encounter.combatants();
    CHECK(c.size() == 2 && c[1].name == "Goblin \"Snik\"" && c[1].hp == 3 && c[1].hasCondition(11));
    CHECK(c[0].isPlayer);
    CHECK(back->encounter.round() == 1 && back->encounter.activeIndex() == 1);
    // New combatants don't reuse restored ids.
    dnd::Encounter copy = back->encounter;
    const int id = copy.add(dnd::Combatant{});
    CHECK(id > c[0].id && id > c[1].id);
}

TEST(session_rejects_or_repairs_bad_input) {
    CHECK(!dnd::sessionFromJson("not json").has_value());
    const auto repaired =
        dnd::sessionFromJson(R"({"encounter":{"combatants":[{"name":"X","maxHp":0,"hp":50}],"round":3,"active":9}})");
    CHECK(repaired.has_value());
    if (!repaired) return;
    CHECK(repaired->encounter.combatants()[0].maxHp == 1 && repaired->encounter.combatants()[0].hp == 1);
    CHECK(!repaired->encounter.started()); // invalid active index -> not in combat
}

TEST(session_keeps_player_view_name) {
    dnd::Combatant c;
    c.name = "Bandit Captain";
    c.playerName = "Hooded figure";
    c.isPlayer = true;
    c.hp = 0;
    c.deathSuccesses = 1;
    c.deathFailures = 2;
    dnd::SessionState state;
    state.encounter.add(c);
    const auto back = dnd::sessionFromJson(dnd::sessionToJson(state));
    CHECK(back && back->encounter.combatants().size() == 1 &&
          back->encounter.combatants()[0].playerName == "Hooded figure");
    CHECK(back && back->encounter.combatants()[0].deathSuccesses == 1 &&
          back->encounter.combatants()[0].deathFailures == 2);
}
