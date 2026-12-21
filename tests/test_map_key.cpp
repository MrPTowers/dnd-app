#include "test_framework.h"

#include "core/map_key.h"

TEST(map_key_rooms) {
    dnd::GenOptions o;
    o.seed = 58;
    o.width = o.height = 35;
    dnd::GeneratedMap m = dnd::generateMap(o);
    const std::vector<dnd::KeyCandidate> bestiary = {
        {"Goblin|MM", "Goblin", 50, {"forest", "underdark"}},
        {"Bandit|MM", "Bandit", 25, {"urban"}},
        {"Ogre|MM", "Ogre", 450, {"hill"}},
        {"Ancient Red Dragon|MM", "Ancient Red Dragon", 62000, {"mountain"}}};
    dnd::generateMapKey(m, 3, 4, bestiary, 7);
    int withMonsters = 0;
    for (std::size_t i = 0; i < m.rooms.size(); ++i) {
        CHECK(!m.rooms[i].key.empty());
        for (const auto& [key, count] : m.rooms[i].monsters) {
            ++withMonsters;
            CHECK(key != "Ancient Red Dragon|MM" && count >= 1 && count <= 8); // never past the party
            CHECK(key == "Goblin|MM"); // the dungeon's environments, and the fight's XP: goblins (4 x 150 / 50)
        }
    }
    CHECK(m.rooms[0].monsters.empty()); // the way in is quiet
    CHECK(withMonsters > 0);
    // The same seed, the same key; a new one, another; editing by hand is just the text.
    const std::string first = m.rooms[3].key;
    dnd::generateRoomKey(m, 4, 3, 4, bestiary, 7);
    CHECK(m.rooms[3].key == first);
    bool changed = false;
    for (std::uint32_t s = 8; s < 20 && !changed; ++s) {
        dnd::generateRoomKey(m, 4, 3, 4, bestiary, s);
        changed = m.rooms[3].key != first;
    }
    CHECK(changed);
    // Kept with the map.
    m.rooms[2].key = "Written by hand.";
    m.rooms[2].monsters = {{"Ogre|MM", 1}};
    const auto back = dnd::generatedMapFromJson(dnd::generatedMapJson(m));
    CHECK(back && back->rooms[2].key == "Written by hand." && back->rooms[2].monsters.size() == 1 &&
          back->rooms[2].monsters[0].first == "Ogre|MM");
    // No bestiary: rooms still get a feature, trap or treasure.
    dnd::generateMapKey(m, 3, 4, {}, 1);
    for (const auto& r : m.rooms) CHECK(!r.key.empty() && r.monsters.empty());
    CHECK(dnd::keyXpPerCharacter(0) == 50 && dnd::keyXpPerCharacter(25) == 5700);
}
