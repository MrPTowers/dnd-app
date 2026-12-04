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

TEST(player_view_journey_json) {
    dnd::PlayerView view;
    view.journeyShown = true;
    view.journey.title = "To Ravenmoor - day 3";
    view.journey.imagePath = "/secret/path/map.png";
    view.journey.path = {{0.1, 0.2}, {0.5, 0.25}};
    view.journey.partyX = 0.5;
    view.journey.partyY = 0.25;
    const std::string json = dnd::playerViewJson(view, "handout?v=1");
    CHECK(json.find("\"journey\":{") != std::string::npos);
    CHECK(json.find("To Ravenmoor") != std::string::npos);
    CHECK(json.find("/secret/path") == std::string::npos); // the file path stays on the DM's machine
    view.journeyShown = false;
    CHECK(dnd::playerViewJson(view, "").find("\"journey\":null") != std::string::npos);
}

TEST(player_view_text_handout_json) {
    dnd::PlayerView view;
    view.handoutTitle = "Medire";
    view.handoutText = "A scholar.";
    const std::string json = dnd::playerViewJson(view, "handout?v=1");
    CHECK(json.find("\"text\":\"A scholar.\"") != std::string::npos);
    CHECK(json.find("handout?v=1") == std::string::npos); // no image for a text handout
}

TEST(player_view_shows_a_dying_characters_death_saves) {
    dnd::Encounter e;
    dnd::Combatant a;
    a.name = "Elara";
    a.isPlayer = true;
    a.maxHp = 30;
    a.hp = 0;
    a.deathSuccesses = 2;
    a.deathFailures = 1;
    dnd::Combatant b;
    b.name = "Goblin";
    b.maxHp = 7;
    b.hp = 0;
    b.deathFailures = 2; // not a character: never shown
    e.add(a);
    e.add(b);
    const auto view = dnd::buildPlayerView(e);
    CHECK(view.entries[0].deathSuccesses == 2 && view.entries[0].deathFailures == 1);
    CHECK(view.entries[1].deathSuccesses == 0 && view.entries[1].deathFailures == 0);
    CHECK(dnd::playerViewJson(view, "").find("\"deathSaves\":[2,1]") != std::string::npos);
}

TEST(player_view_visibility) {
    dnd::Encounter e;
    const auto add = [&e](const char* name, int init, int visibility, bool player = false) {
        dnd::Combatant c;
        c.name = name;
        c.initiative = init;
        c.maxHp = c.hp = 10;
        c.visibility = visibility;
        c.isPlayer = player;
        return e.add(c);
    };
    add("Ilsa", 20, 0, true);
    const int lurker = add("Lurker", 15, 2);
    const int veteran = add("Veteran", 10, 1);
    add("Goblin", 5, 0);
    e.sortByInitiative();
    e.start();
    e.nextTurn(); // the hidden lurker's turn
    auto view = dnd::buildPlayerView(e);
    CHECK(view.entries.size() == 3 && view.current.empty() && view.upNext == "Veteran");
    CHECK(view.entries[1].name == "Veteran" && view.entries[1].health.empty() && view.entries[1].id == veteran);
    CHECK(!view.entries[2].health.empty()); // the goblin: name and health
    CHECK(dnd::playerViewJson(view, "").find("\"id\":" + std::to_string(veteran)) != std::string::npos);
    CHECK(dnd::playerViewJson(view, "").find("Lurker") == std::string::npos);
    (void)lurker;
}
