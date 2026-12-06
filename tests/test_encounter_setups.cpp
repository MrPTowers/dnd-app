#include "test_framework.h"

#include "core/difficulty.h"
#include "core/encounter_setups.h"

TEST(encounter_setups_round_trip) {
    std::vector<dnd::EncounterSetup> list;
    dnd::EncounterSetup s;
    s.id = dnd::newSetupId(list);
    s.name = "Goblin ambush";
    s.notes = "On the forest road.";
    CHECK(s.add({"Goblin|MM", "Goblin", "1/4", 50, 1}, 4));
    CHECK(s.add({"Goblin|MM", "Goblin", "1/4", 50, 1}, 2)); // more of the same
    CHECK(s.add({"Bugbear|MM", "Bugbear", "1", 200, 1}));
    CHECK(!s.add({"", "Nobody", "0", 0, 1}));
    CHECK(s.monsters.size() == 2 && s.monsters[0].count == 6 && s.monsterCount() == 7);
    CHECK(s.monsterXp().size() == 7 && s.monsterXp().back() == 200);
    list.push_back(s);
    CHECK(dnd::newSetupId(list) == "s2");
    CHECK(dnd::uniqueSetupName(list, "goblin AMBUSH") == "goblin AMBUSH 2");

    std::string error;
    const auto back = dnd::parseEncounterSetups(dnd::encounterSetupsJson(list), &error);
    CHECK(error.empty() && back.size() == 1);
    if (back.size() == 1) {
        CHECK(back[0].name == "Goblin ambush" && back[0].notes == "On the forest road.");
        CHECK(back[0].monsters.size() == 2 && back[0].monsters[0].key == "Goblin|MM" && back[0].monsters[0].count == 6);
        CHECK(back[0].monsters[1].challenge == "1" && back[0].monsters[1].xp == 200);
    }
    CHECK(dnd::parseEncounterSetups("{}", &error).empty() && !error.empty());
    // Repeated ids get fresh ones; nameless setups are dropped; counts stay within 1-99.
    const auto fixed = dnd::parseEncounterSetups(
        R"({"setups":[{"id":"s1","name":"A","monsters":[{"key":"Orc|MM","count":500}]},{"id":"s1","name":"B"},{"name":""}]})");
    CHECK(fixed.size() == 2 && fixed[1].id == "s2" && fixed[0].monsters[0].count == 99 &&
          fixed[0].monsters[0].name == "Orc");
    CHECK(dnd::encounterSetupsPath("Sagar") == "Sagar/DnD Toolbox/Encounter setups.json");

    // Importing (or moving) keeps names apart and gives fresh ids.
    std::vector<dnd::EncounterSetup> into = back;
    CHECK(dnd::mergeEncounterSetups(into, back) == 1);
    CHECK(into.size() == 2 && into[1].name == "Goblin ambush 2" && into[1].id == "s2");

    // The difficulty preview: 6 goblins and a bugbear against four level 3 characters (2014).
    const auto r = dnd::rateEncounter({3, 3, 3, 3}, s.monsterXp(), 2014);
    CHECK(r.totalXp == 500 && r.monsterCount == 7);
}
