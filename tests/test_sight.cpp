#include "test_framework.h"

#include "core/sight.h"

// A room 6 squares wide (x 0-6) split by a wall at x = 3 with a door from y 1 to 2; the viewer at (1, 1).
static dnd::BattleMap twoRooms() {
    dnd::BattleMap m;
    m.image = "x.png";
    m.walls = {{3, 0, 3, 1}, {3, 2, 3, 4}};
    m.doors = {{3, 1, 3, 2, false, false, false}};
    return m;
}

TEST(sight_walls_and_doors) {
    dnd::BattleMap m = twoRooms();
    const std::vector<dnd::SightViewer> viewer{{1.5, 1.5, 0}};
    // Daylight: the viewer's room shows; the closed door hides the other room.
    auto g = dnd::computeSight(m, 0, 0, 5, 3, viewer, {});
    CHECK(g.seenAt(0, 0) == dnd::kSeenBright && g.seenAt(2, 3) == dnd::kSeenBright);
    CHECK(g.seenAt(4, 1) == dnd::kUnseen && g.seenAt(5, 3) == dnd::kUnseen);
    // Opened, the door shows what's in line through it (not around the corner behind the wall).
    m.doors[0].open = true;
    g = dnd::computeSight(m, 0, 0, 5, 3, viewer, {});
    CHECK(g.seenAt(4, 1) == dnd::kSeenBright && g.seenAt(5, 1) == dnd::kSeenBright);
    CHECK(g.seenAt(3, 3) == dnd::kUnseen); // tucked behind the wall below the door
    // A secret door blocks even when marked open; outside the area is unseen.
    m.doors[0].secret = true;
    g = dnd::computeSight(m, 0, 0, 5, 3, viewer, {});
    CHECK(g.seenAt(4, 1) == dnd::kUnseen && g.seenAt(9, 9) == dnd::kUnseen);
    CHECK(dnd::sightBlockers(m).size() == 3);
    CHECK(dnd::lineBlocked(dnd::sightBlockers(m), 1.5, 1.5, 4.5, 1.5) &&
          !dnd::lineBlocked(dnd::sightBlockers(m), 0.5, 0.5, 2.5, 3.5));
}

TEST(sight_light_and_darkvision) {
    dnd::BattleMap m = twoRooms();
    m.ambient = 2; // dark
    m.doors[0].open = true;
    const std::vector<dnd::SightViewer> human{{1.5, 1.5, 0}}, elf{{1.5, 1.5, 60}};
    // In the dark with no light, a human sees only their own square.
    auto g = dnd::computeSight(m, 0, 0, 5, 3, human, {});
    CHECK(g.seenAt(1, 1) == dnd::kSeenDarkvision && g.seenAt(0, 0) == dnd::kUnseen && g.lightAt(0, 0) == dnd::kDark);
    // A carried torch (20 / 20 ft): bright 4 squares, dim 4 more.
    g = dnd::computeSight(m, 0, 0, 5, 3, human, {{1.5, 1.5, 20, 20}});
    CHECK(g.lightAt(0, 0) == dnd::kBright && g.seenAt(0, 0) == dnd::kSeenBright);
    // A candle (5 / 5 ft: bright one square, dim one more) in the other room; it doesn't light through the wall.
    m.lights = {{5.5, 3.5, "Candle", 5, 5, true}};
    g = dnd::computeSight(m, 0, 0, 5, 3, human, {});
    CHECK(g.lightAt(5, 3) == dnd::kBright && g.lightAt(4, 3) == dnd::kBright && g.lightAt(3, 3) == dnd::kDim);
    CHECK(g.lightAt(2, 3) == dnd::kDark); // beyond the wall
    m.lights[0].on = false;
    CHECK(dnd::computeSight(m, 0, 0, 5, 3, human, {}).lightAt(5, 3) == dnd::kDark);
    // Darkvision 60 ft: the dark in sight shows grey; dim light looks bright.
    g = dnd::computeSight(m, 0, 0, 5, 3, elf, {});
    CHECK(g.seenAt(0, 0) == dnd::kSeenDarkvision && g.seenAt(5, 1) == dnd::kSeenDarkvision);
    m.ambient = 1;
    g = dnd::computeSight(m, 0, 0, 5, 3, elf, {});
    CHECK(g.seenAt(0, 0) == dnd::kSeenBright);
    CHECK(dnd::computeSight(m, 0, 0, 5, 3, human, {}).seenAt(0, 0) == dnd::kSeenDim);
}

TEST(sight_darkvision_from_senses) {
    CHECK(dnd::darkvisionFeet("Darkvision 60 ft.") == 60);
    CHECK(dnd::darkvisionFeet("darkvision 120 ft., passive Perception 12") == 120);
    CHECK(dnd::darkvisionFeet("blindsight 10 ft., darkvision 60 ft.") == 60);
    CHECK(dnd::darkvisionFeet("passive Perception 10") == 0 && dnd::darkvisionFeet("") == 0);
}
