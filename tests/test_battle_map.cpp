#include "test_framework.h"

#include "core/battle_map.h"

TEST(battle_map_grid_and_distance) {
    dnd::BattleMap m;
    m.cell = 70;
    m.offsetX = 10;
    m.offsetY = 20;
    CHECK(m.cellAt(10, 20) == std::make_pair(0, 0) && m.cellAt(79, 89) == std::make_pair(0, 0));
    CHECK(m.cellAt(80, 90) == std::make_pair(1, 1) && m.cellAt(5, 5) == std::make_pair(-1, -1));
    CHECK(m.cellOrigin(2, 1) == std::make_pair(150.0, 90.0));
    CHECK(dnd::gridDistanceFeet(0, 0, 3, 0, false) == 15);
    CHECK(dnd::gridDistanceFeet(0, 0, 3, 3, false) == 15);
    CHECK(dnd::gridDistanceFeet(0, 0, 3, 3, true) == 20); // 5 + 10 + 5
    CHECK(dnd::gridDistanceFeet(0, 0, 4, 2, true) == 25); // 2 straight + 2 diagonals (5 + 10)
    CHECK(dnd::cellFromDrag(210, 10, 3) == 70 && dnd::cellFromDrag(0, 0, 3) == 4);
}

TEST(battle_map_round_trip) {
    dnd::BattleMap m;
    m.name = "Bridge";
    m.image = "/maps/bridge.png";
    m.cell = 64;
    m.alternateDiagonals = true;
    m.tokens = {{"Icarus", 3, 4}, {"Goblin 1", 7, 2}};
    const auto back = dnd::battleMapFromJson(dnd::battleMapToJson(m));
    CHECK(back && back->name == "Bridge" && back->cell == 64 && back->alternateDiagonals);
    CHECK(back->tokens.size() == 2 && back->tokens[1].name == "Goblin 1" && back->tokens[1].col == 7);
    CHECK(!dnd::battleMapFromJson("{}") && !dnd::battleMapFromJson("x"));
    dnd::BattleMap copy = *back;
    CHECK(copy.token("Icarus") && copy.token("Icarus")->row == 4 && !copy.token("Nobody"));
}

TEST(battle_map_fog) {
    dnd::BattleMap m;
    m.image = "x.png";
    CHECK(m.visible(5, 5)); // no fog
    m.fog = true;
    CHECK(!m.visible(5, 5));
    CHECK(m.brush(5, 5, 1, true) && m.visible(5, 5) && m.visible(6, 5) && !m.visible(7, 5));
    CHECK(!m.brush(5, 5, 0, true)); // already revealed
    CHECK(m.brush(5, 5, 0, false) && !m.visible(5, 5));
    const auto back = dnd::battleMapFromJson(dnd::battleMapToJson(m));
    CHECK(back && back->fog && back->revealed == m.revealed);
}
