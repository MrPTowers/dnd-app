#include "test_framework.h"

#include "core/player_view.h"

TEST(player_view_descriptors_and_names) {
    CHECK(dnd::healthDescriptor(20, 20) == "Healthy" && dnd::healthDescriptor(11, 20) == "Wounded");
    CHECK(dnd::healthDescriptor(10, 20) == "Bloodied" && dnd::healthDescriptor(5, 20) == "Near death");
    CHECK(dnd::healthDescriptor(0, 20) == "Down" && dnd::healthDescriptor(-3, 20) == "Down");

    dnd::Encounter e;
    dnd::Combatant a;
    a.name = "Elara";
    a.isPlayer = true;
    a.initiative = 18;
    a.maxHp = a.hp = 30;
    dnd::Combatant b;
    b.name = "Bandit Captain";
    b.playerName = "Hooded figure";
    b.initiative = 12;
    b.maxHp = 65;
    b.hp = 30;
    b.toggleCondition(1); // second condition in the list
    dnd::Combatant c;
    c.name = "Goblin";
    c.playerName = "???";
    c.initiative = 5;
    c.maxHp = 7;
    c.hp = 0;
    e.add(a);
    e.add(b);
    e.add(c);
    e.sortByInitiative();
    e.start();
    auto view = dnd::buildPlayerView(e);
    CHECK(view.combat && view.round == 1 && view.current == "Elara" && view.upNext == "Hooded figure");
    CHECK(view.entries.size() == 3 && view.entries[1].health == "Bloodied" && view.entries[1].conditions.size() == 1);
    CHECK(view.entries[2].name == "???" && view.entries[2].down);
    e.nextTurn(); // Hooded figure; the downed goblin is skipped for up next
    view = dnd::buildPlayerView(e);
    CHECK(view.current == "Hooded figure" && view.upNext == "Elara");
    const std::string json = dnd::playerViewJson(view, "");
    CHECK(json.find("\"Bandit Captain\"") == std::string::npos && json.find("Hooded figure") != std::string::npos);
    CHECK(json.find("\"hp\"") == std::string::npos && json.find("\"handout\":null") != std::string::npos);
}
