#include "test_framework.h"

#include "core/battle_map.h"

#include <filesystem>
#include <fstream>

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
    m.tokens = {{"Icarus", 3, 4, "Torch", 20, 20, {}}, {"Goblin 1", 7, 2, "", 0, 0, {}}};
    const auto back = dnd::battleMapFromJson(dnd::battleMapToJson(m));
    CHECK(back && back->name == "Bridge" && back->cell == 64 && back->alternateDiagonals);
    CHECK(back->tokens.size() == 2 && back->tokens[1].name == "Goblin 1" && back->tokens[1].col == 7);
    CHECK(!dnd::battleMapFromJson("{}") && !dnd::battleMapFromJson("x"));
    dnd::BattleMap copy = *back;
    CHECK(copy.token("Icarus") && copy.token("Icarus")->row == 4 && !copy.token("Nobody"));
    CHECK(!back->tokens[0].free);
    // A free token (#515): its color, picture, size and hidden switch; bad values fall back.
    dnd::MapToken statue{"Statue", 2, 2, "", 0, 0, dnd::MapToken::Free{"#336699", "Art/statue.png", 3, true}};
    m.tokens = {statue, {"Odd", 0, 0, "", 0, 0, dnd::MapToken::Free{"red", "", 9, false}}};
    const auto again = dnd::battleMapFromJson(dnd::battleMapToJson(m));
    CHECK(again && again->tokens.size() == 2 && again->tokens[0].free);
    const auto& f = *again->tokens[0].free;
    CHECK(f.color == "#336699" && f.picture == "Art/statue.png" && f.size == 3 && f.hidden);
    CHECK(again->tokens[1].free->color == dnd::MapToken::Free{}.color && again->tokens[1].free->size == 4);
}

TEST(battle_map_walls_doors_lights) {
    dnd::BattleMap m;
    m.image = "x.png";
    m.cell = 50;
    m.offsetX = 10;
    m.offsetY = 20;
    // Grid squares <-> pixels, from the grid's corner.
    CHECK(m.toPixels(2, 1) == std::make_pair(110.0, 70.0) && m.toGrid(110, 70) == std::make_pair(2.0, 1.0));
    m.walls = {{0, 0, 4, 0}, {4, 0, 4, 3}};
    m.doors = {{1, 3, 2, 3, false, true, false}, {3, 3, 4, 3, true, false, true}};
    m.lights = {{2.5, 1.5, "Torch", 20, 20, true}};
    // What's under a point, within a tolerance.
    CHECK(dnd::wallAt(m, 2, 0.1, 0.2) == 0 && dnd::wallAt(m, 3.9, 2, 0.2) == 1 && dnd::wallAt(m, 2, 2, 0.2) == -1);
    CHECK(dnd::doorAt(m, 3.5, 3.05, 0.2) == 1 && dnd::lightAt(m, 2.6, 1.4, 0.3) == 0 &&
          dnd::lightAt(m, 0, 3, 0.3) == -1);
    CHECK(dnd::snapToGrid(2.4, 0.6) == std::make_pair(2.0, 1.0) &&
          dnd::snapToGrid(2.4, 0.6, true) == std::make_pair(2.5, 0.5));
    CHECK(dnd::distanceToSegment(0, 1, -1, 0, 1, 0) == 1 && dnd::distanceToSegment(3, 0, 0, 0, 1, 0) == 2);
    // Saved and read back; a map from before has none.
    const auto back = dnd::battleMapFromJson(dnd::battleMapToJson(m));
    CHECK(back && back->walls.size() == 2 && back->walls[1].y2 == 3);
    CHECK(back->doors.size() == 2 && back->doors[0].locked && !back->doors[0].open && back->doors[1].open &&
          back->doors[1].secret);
    CHECK(back->lights.size() == 1 && back->lights[0].kind == "Torch" && back->lights[0].x == 2.5 &&
          back->lights[0].on);
    const auto old = dnd::battleMapFromJson(R"({"image":"x.png","walls":[[1,2,3],"x"],"doors":[{"line":"no"}]})");
    CHECK(old && old->walls.empty() && old->doors.empty() && old->lights.empty());
    // A door along a wall cuts its stretch out; one elsewhere leaves the walls be.
    dnd::BattleMap room;
    room.walls = {{0, 0, 5, 0}, {5, 0, 5, 4}};
    CHECK(dnd::cutWallsUnder(room, 2, 0, 3, 0) && room.walls.size() == 3);
    CHECK(room.walls[0].x1 == 0 && room.walls[0].x2 == 2 && room.walls[1].x1 == 3 && room.walls[1].x2 == 5);
    CHECK(dnd::cutWallsUnder(room, 5, 3, 5, 4) && room.walls.size() == 3 && room.walls.back().y2 == 3);
    CHECK(!dnd::cutWallsUnder(room, 1, 1, 2, 1) && room.walls.size() == 3);
    CHECK(dnd::kMapLightKindCount >= 4 && std::string(dnd::kMapLightKinds[0].name) == "Torch");
}

TEST(battle_map_universal_vtt_walls) {
    // Walls (a polyline makes a wall per segment), a door and a light (#502). The origin is a quarter square off, so
    // the grid starts 25 px into the picture; the file's whole numbers are its grid lines, the battle map's squares.
    const std::string file = R"({"format":0.3,"resolution":{"map_origin":{"x":-0.25,"y":0},"pixels_per_grid":100},
        "line_of_sight":[[{"x":1,"y":1},{"x":4,"y":1},{"x":4,"y":3}]],
        "objects_line_of_sight":[[{"x":2,"y":2},{"x":3,"y":2}]],
        "portals":[{"position":{"x":2.5,"y":3},"bounds":[{"x":2,"y":3},{"x":3,"y":3}],"closed":false}],
        "lights":[{"position":{"x":3.5,"y":2.5},"range":8,"intensity":1}],"image":"iVBORw0KGgphYmM="})";
    const auto vtt = dnd::parseUniversalVtt(file);
    CHECK(vtt && vtt->offsetX == 25 && vtt->walls.size() == 3);
    CHECK(vtt->walls[0].x1 == 1 && vtt->walls[0].x2 == 4 && vtt->walls[1].y2 == 3 && vtt->walls[2].x1 == 2);
    CHECK(vtt->doors.size() == 1 && vtt->doors[0].x1 == 2 && vtt->doors[0].x2 == 3 && vtt->doors[0].open);
    CHECK(vtt->lights.size() == 1 && vtt->lights[0].x == 3.5 && vtt->lights[0].bright == 20 &&
          vtt->lights[0].dim == 20);
    // Exported and read back: the same walls, doors and lights, and the grid.
    dnd::BattleMap m;
    m.cell = 100;
    m.offsetX = 25;
    m.offsetY = 40;
    m.walls = {{0, 0, 3, 0}};
    m.doors = {{1, 2, 2, 2, false, true, true}};
    m.lights = {{1.5, 1.5, "Torch", 20, 20, true}, {4.5, 4.5, "Candle", 5, 5, false}};
    const auto back =
        dnd::parseUniversalVtt(dnd::universalVttJson(m, 1000, 800, std::string("\x89PNG\r\n\x1a\nabc", 11)));
    CHECK(back && back->cell == 100 && back->offsetX == 25 && back->offsetY == 40 && back->extension == "png");
    CHECK(back->walls.size() == 1 && std::abs(back->walls[0].x2 - 3) < 1e-9 && std::abs(back->walls[0].y1) < 1e-9);
    CHECK(back->doors.size() == 1 && !back->doors[0].open && std::abs(back->doors[0].x2 - 2) < 1e-9);
    CHECK(back->lights.size() == 1 && back->lights[0].bright + back->lights[0].dim == 40); // the unlit candle stays out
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

TEST(battle_map_universal_vtt) {
    namespace fs = std::filesystem;
    // "\x89PNG\r\n\x1a\n" + "abc" in base64, as Dungeondraft writes it (format 0.3, walls and lights ignored).
    const std::string png = "iVBORw0KGgphYmM=";
    const std::string file = R"({"format":0.3,"resolution":{"map_origin":{"x":0,"y":0},"map_size":{"x":20,"y":15},
        "pixels_per_grid":256},"line_of_sight":[[{"x":1,"y":1},{"x":2,"y":1}]],"portals":[],"lights":[],
        "image":")" + png + "\"}";
    const auto vtt = dnd::parseUniversalVtt(file);
    CHECK(vtt && vtt->cell == 256 && vtt->cols == 20 && vtt->rows == 15 && vtt->offsetX == 0 && vtt->offsetY == 0);
    CHECK(vtt->extension == "png" && vtt->image == std::string("\x89PNG\r\n\x1a\nabc", 11));
    // An origin off the grid shifts the grid lines; a data URL prefix and line breaks are fine.
    const auto shifted = dnd::parseUniversalVtt(R"({"resolution":{"map_origin":{"x":-0.25,"y":0.5},
        "pixels_per_grid":100},"image":"data:image/png;base64,iVBORw0K\nGgphYmM="})");
    CHECK(shifted && shifted->offsetX == 25 && shifted->offsetY == 50 && shifted->image.size() == 11);
    // WebP and JPEG pictures are recognised; anything else is refused with a reason.
    CHECK(dnd::parseUniversalVtt(R"({"resolution":{"pixels_per_grid":70},"image":"UklGRgAAAABXRUJQ"})")->extension ==
          "webp");
    std::string error;
    CHECK(!dnd::parseUniversalVtt(R"({"resolution":{"pixels_per_grid":70},"image":"aGVsbG8="})", &error) &&
          error.find("PNG") != std::string::npos);
    CHECK(!dnd::parseUniversalVtt(R"({"resolution":{"pixels_per_grid":70}})", &error) &&
          error.find("picture") != std::string::npos);
    CHECK(!dnd::parseUniversalVtt(R"({"image":"iVBORw0KGgphYmM="})") && !dnd::parseUniversalVtt("not json"));
    CHECK(dnd::isUniversalVttFile("/maps/Cave.DD2VTT") && dnd::isUniversalVttFile("a.uvtt") &&
          !dnd::isUniversalVttFile("a.png"));
    // Importing writes the picture beside the encounter setups and sets the grid.
    const fs::path dir = fs::temp_directory_path() / "dnd_uvtt_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    { std::ofstream(dir / "Cave.dd2vtt") << file; }
    const auto map = dnd::importUniversalVtt((dir / "Cave.dd2vtt").u8string(), (dir / "Maps").u8string(), "Cave");
    CHECK(map && map->name == "Cave" && map->cell == 256 && fs::exists(dir / "Maps" / "Cave.png") &&
          fs::file_size(dir / "Maps" / "Cave.png") == 11 && map->image == (dir / "Maps" / "Cave.png").u8string());
    CHECK(!dnd::importUniversalVtt((dir / "missing.dd2vtt").u8string(), (dir / "Maps").u8string(), "X", &error));
    fs::remove_all(dir);
}
