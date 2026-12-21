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

TEST(player_view_battle_map) {
    dnd::Encounter e;
    dnd::Combatant hero;
    hero.name = "Elara";
    hero.isPlayer = true;
    hero.maxHp = hero.hp = 30;
    hero.initiative = 20;
    dnd::Combatant orc;
    orc.name = "Orc";
    orc.maxHp = 15;
    orc.hp = 6;
    orc.initiative = 10;
    dnd::Combatant spy = orc;
    spy.name = "Spy";
    spy.visibility = 1; // name only
    dnd::Combatant lurker = orc;
    lurker.name = "Lurker";
    lurker.visibility = 2; // hidden
    dnd::Combatant fogged = orc;
    fogged.name = "Fogged";
    for (const auto& c : {hero, orc, spy, lurker, fogged}) e.add(c);
    e.sortByInitiative();
    e.start();
    dnd::BattleMap map;
    map.name = "Cave";
    map.image = "/secret/path/cave.png";
    map.cell = 10;
    map.tokens = {{"Elara", 0, 0, "", 0, 0, {}},  {"Orc", 1, 0, "", 0, 0, {}},    {"Spy", 2, 0, "", 0, 0, {}},
                  {"Lurker", 3, 0, "", 0, 0, {}}, {"Fogged", 5, 5, "", 0, 0, {}}, {"Gone", 1, 1, "", 0, 0, {}}};
    map.fog = true;
    map.revealed = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {50, 50}}; // the last is off the image
    const auto m = dnd::buildPlayerBattleMap(map, e, 100, 80);
    CHECK(m.width == 100 && m.height == 80 && m.revealed.size() == 4);
    CHECK(m.tokens.size() == 3); // not the hidden one, the one under the fog, nor one not in the encounter
    CHECK(m.tokens[0].name == "Elara" && m.tokens[0].player && m.tokens[0].current && m.tokens[0].health == "Healthy");
    CHECK(m.tokens[1].name == "Orc" && m.tokens[1].health == "Bloodied" && !m.tokens[1].current);
    CHECK(m.tokens[2].name == "Spy" && m.tokens[2].health.empty());

    dnd::PlayerView view = dnd::buildPlayerView(e);
    view.battleMapShown = true;
    view.battleMap = m;
    const std::string json = dnd::playerViewJson(view, "", "handout-battlemap?v=1");
    CHECK(json.find("\"battleMap\":{") != std::string::npos && json.find("handout-battlemap") != std::string::npos);
    CHECK(json.find("/secret/path") == std::string::npos && json.find("Lurker") == std::string::npos);
    view.journeyShown = true; // the journey comes first
    CHECK(dnd::playerViewJson(view, "").find("\"battleMap\":null") != std::string::npos);
    // Free tokens (#515): a shown one where players see any of its squares, never a hidden one; no picture path.
    map.tokens.push_back({"Statue", 3, 0, "", 0, 0, dnd::MapToken::Free{"#336699", "/vault/statue.png", 2, false}});
    map.tokens.push_back({"Assassin", 0, 0, "", 0, 0, dnd::MapToken::Free{"#000000", "", 1, true}});
    map.tokens.push_back({"Ogre", 8, 8, "", 0, 0, dnd::MapToken::Free{"#00aa00", "", 1, false}});
    const auto withFree = dnd::buildPlayerBattleMap(map, e, 100, 80);
    CHECK(withFree.tokens.size() == 4 && withFree.tokens[3].name == "Statue" && withFree.tokens[3].free);
    CHECK(withFree.tokens[3].size == 2 && withFree.tokens[3].color == "#336699");
    view.journeyShown = false;
    view.battleMap = withFree;
    const std::string freeJson = dnd::playerViewJson(view, "");
    CHECK(freeJson.find("\"color\":\"#336699\"") != std::string::npos &&
          freeJson.find("statue.png") == std::string::npos);
    CHECK(freeJson.find("Assassin") == std::string::npos && freeJson.find("Ogre") == std::string::npos);
}

TEST(player_view_battle_map_sight) {
    // A 10 x 4 map split at x = 5 by a wall with a closed door, a secret door and an unlocked one; dark.
    dnd::Encounter e;
    dnd::Combatant hero;
    hero.name = "Elara";
    hero.isPlayer = true;
    hero.hp = hero.maxHp = 10;
    dnd::Combatant orc = hero;
    orc.name = "Orc";
    orc.isPlayer = false;
    dnd::Combatant bat = orc;
    bat.name = "Bat";
    for (const auto& c : {hero, orc, bat}) e.add(c);
    dnd::BattleMap map;
    map.name = "Keep";
    map.image = "keep.png";
    map.cell = 10;
    map.sight = true;
    map.walls = {{5, 0, 5, 1}, {5, 2, 5, 4}};
    map.doors = {{5, 1, 5, 2, false, false, false}, {9, 0, 10, 0, false, false, true}};
    map.tokens = {{"Elara", 1, 1, "", 0, 0, {}}, {"Orc", 3, 2, "", 0, 0, {}}, {"Bat", 7, 1, "", 0, 0, {}}};
    const auto [c0, r0] = map.cellAt(0, 0);
    const auto [c1, r1] = map.cellAt(99, 39);
    const dnd::SightGrid party = dnd::computeSight(map, c0, r0, c1, r1, {{1.5, 1.5, 0}}, {});
    CHECK(dnd::addExplored(map, party) && !dnd::addExplored(map, party));
    const auto m = dnd::buildPlayerBattleMap(map, e, 100, 40, &party);
    CHECK(m.sight && m.fog && m.cols == 10 && m.seen.size() == 40);
    CHECK(m.seenAt(3, 2) && !m.seenAt(7, 1));
    CHECK(m.revealed.size() == 20);                           // the left room, explored
    CHECK(m.tokens.size() == 2 && m.tokens[1].name == "Orc"); // the bat is behind the door
    CHECK(m.doors.size() == 1);                               // never the secret one
    // The shared state carries only the party's tokens; the player's own view brings the orc.
    dnd::PlayerView view = dnd::buildPlayerView(e);
    view.battleMapShown = true;
    view.battleMap = m;
    const std::string shared = dnd::playerViewJson(view, "", "");
    CHECK(shared.find("\"col\":3") == std::string::npos && shared.find("\"sight\":{") != std::string::npos);
    CHECK(shared.find("\"walls\":[[5.0,0.0,5.0,1.0]") != std::string::npos); // a plain board shows walls
    CHECK(dnd::playerViewJson(view, "", "map.png").find("\"walls\":[]") != std::string::npos);
    const std::string own = dnd::playerMapSightJson(map, e, party);
    CHECK(own.find("\"Orc\"") != std::string::npos && own.find("\"Bat\"") == std::string::npos);
    // Without line of sight, nothing changes.
    map.sight = false;
    const auto plain = dnd::buildPlayerBattleMap(map, e, 100, 40, &party);
    CHECK(!plain.sight && plain.tokens.size() == 3 && plain.revealed.empty());
}
