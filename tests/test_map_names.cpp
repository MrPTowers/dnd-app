// The names and numbers of a city map's buildings (#263).

#include "core/handout.h"
#include "core/map_names.h"
#include "core/map_route.h"
#include "core/stamp_pictures.h"
#include "core/world_map_file.h"
#include "test_framework.h"

#include <cmath>

using namespace dnd;

namespace {

const WorldPaint kMap = newWorldPaint(1600, 1200, 1);

MapStamp house(const std::string& name, double x = 200, double y = 200) {
    MapStamp s;
    s.id = "citytownhouse";
    s.name = name;
    s.x = x, s.y = y;
    s.size = 3;
    measureBuilding(s, false);
    return s;
}
std::vector<int> numbersOf(const std::vector<MapStamp>& all) {
    std::vector<int> out;
    for (const auto& s : all) out.push_back(s.number);
    return out;
}
MapStamp list() {
    MapStamp s;
    s.id = kNumberList;
    s.x = 500, s.y = 300, s.size = 2;
    return s;
}

} // namespace

TEST(building_numbers_close_up_and_hidden_ones_go_last) {
    std::vector<MapStamp> all = {house("A"), house("B"), house("C"), house("D")};
    for (const std::size_t i : {2, 0, 1, 3}) giveNumber(all, i, kMap);
    CHECK(numbersOf(all) == std::vector<int>({2, 3, 1, 4}));
    all[2].hidden = true;
    tidyNumbers(all, kMap);
    CHECK(numbersOf(all) == std::vector<int>({1, 2, 4, 3}));
    giveNumber(all, all.size() - 1, kMap); // a new number still comes before the hidden one
    CHECK(all[2].number == 4);
    all.erase(all.begin());
    tidyNumbers(all, kMap);
    CHECK(numbersOf(all) == std::vector<int>({1, 3, 2}));
}

TEST(building_numbers_move_in_the_list) {
    std::vector<MapStamp> all = {house("A"), house("B"), house("C"), house("D")};
    for (std::size_t i = 0; i < 4; ++i) giveNumber(all, i, kMap);
    moveNumber(all, 1, 3, kMap);
    CHECK(numbersOf(all) == std::vector<int>({3, 1, 2, 4}));
    moveNumber(all, 4, 1, kMap);
    CHECK(numbersOf(all) == std::vector<int>({4, 2, 3, 1}));
    moveNumber(all, 9, 1, kMap);
    CHECK(numbersOf(all) == std::vector<int>({4, 2, 3, 1}));
    all[1].hidden = true;
    moveNumber(all, 1, 4, kMap); // can't go past the hidden ones
    CHECK(all[1].number == 4);
}

TEST(number_list_grows_from_its_corner) {
    std::vector<MapStamp> all = {list(), house("A")};
    tidyNumbers(all, kMap);
    const StampBox before = stampBox(all[0]);
    giveNumber(all, 1, kMap);
    for (const char* name : {"The Gilded Anchor", "Old Mill", "Temple of the Tides"}) {
        all.push_back(house(name));
        giveNumber(all, all.size() - 1, kMap);
    }
    const StampBox after = stampBox(all[0]);
    CHECK(std::fabs(after.x0 - before.x0) < 0.001);
    CHECK(std::fabs(after.y0 - before.y0) < 0.001);
    CHECK(after.x1 > before.x1 && after.y1 > before.y1);
    const double tall = all[0].tall, wide = all[0].wide;
    all[0].columns = 2;
    tidyNumbers(all, kMap);
    CHECK(all[0].tall < tall && all[0].wide > wide);
    // On the right it grows to the left, and at the bottom upwards.
    all[0].x = 1500, all[0].y = 1000;
    const auto corner = listCorner(all[0], kMap);
    CHECK(corner.first > 1500 && corner.second > 1000);
    all[0].columns = 1;
    tidyNumbers(all, kMap);
    CHECK(std::fabs(stampBox(all[0]).x1 - corner.first) < 0.001);
    CHECK(std::fabs(stampBox(all[0]).y1 - corner.second) < 0.001);
    // What's written stays in the box.
    all[0].text = "The harbor ward";
    for (const int columns : {1, 2, 4}) {
        all[0].columns = columns;
        tidyNumbers(all, kMap);
        const StampBox box = stampBox(all[0]);
        for (const Letter& l : listLetters(all[0], all, PaintLook::Painted))
            CHECK(l.at.x > box.x0 && l.at.x < box.x1 && l.at.y > box.y0 && l.at.y < box.y1);
    }
}

TEST(new_number_list_fits_on_the_map) {
    WorldPaint map = newWorldPaint(800, 600, 1);
    map.townUnit = 3;
    std::vector<MapStamp> all;
    for (int i = 0; i < 60; ++i) {
        all.push_back(house("A house with quite a long name"));
        giveNumber(all, all.size() - 1, kMap);
    }
    const StampBox box = stampBox(newNumberList(all, map));
    CHECK(box.x0 >= 0 && box.y0 >= 0 && box.x1 <= 800 && box.y1 <= 600);
}

TEST(players_dont_get_hidden_names) {
    std::vector<MapStamp> all = {house("Inn"), house("Thieves' den"), house("Mill")};
    for (std::size_t i = 0; i < 3; ++i) giveNumber(all, i, kMap);
    CHECK(!anyHidden(all));
    all[1].hidden = all[1].showName = true;
    all[1].note = "Den";
    tidyNumbers(all, kMap);
    CHECK(anyHidden(all));
    const auto theirs = forPlayers(all, kMap);
    CHECK(numbersOf(theirs) == std::vector<int>({1, 0, 2}));
    CHECK(theirs.size() == 3 && theirs[1].name.empty() && theirs[1].note.empty());
    CHECK(nameLetters(theirs[1], 3, PaintLook::Painted).empty());
    CHECK(theirs[0].number == all[0].number && theirs[2].number == all[2].number);
}

TEST(building_places_and_the_file) {
    std::vector<MapStamp> all = {house("Inn"), house(""), house("Mill"), house("Named only")};
    giveNumber(all, 0, kMap);
    giveNumber(all, 1, kMap);
    all[2].note = "Old Mill";
    all[1].hidden = true;
    const auto places = buildingPlaces(all);
    CHECK(places.size() == 3);
    if (places.size() != 3) return;
    CHECK(places[0].name == "Inn" && places[0].number == 1 && !places[0].hidden);
    CHECK(places[1].name == "Townhouse" && places[1].number == 2 && places[1].hidden);
    CHECK(places[2].note == "Old Mill" && places[2].number == 0);
    WorldMapFile f;
    f.paint = newWorldPaint(640, 480, 3);
    f.paint.townUnit = 3;
    all.push_back(list());
    all.back().columns = 2;
    tidyNumbers(all, kMap);
    f.stamps = all;
    f.playersImage = "Maps/A (players).png";
    const auto r = parseWorldMap(serializeWorldMap(f));
    CHECK(r.has_value());
    if (!r) return;
    CHECK(r->playersImage == f.playersImage && r->stamps.size() == 5);
    CHECK(numbersOf(r->stamps) == numbersOf(all));
    CHECK(r->stamps[1].hidden && r->stamps[2].note == "Old Mill" && r->stamps[4].columns == 2);
}

TEST(numbered_places_in_the_maps_note) {
    MapPlaces m;
    m.map = "Maps/A.png";
    m.players = "Maps/A (players).png";
    m.places = {{"Gate", {1, 2}, ""}, {"Den", {5, 6}, "Thieves' den", 2, true}, {"Inn", {3, 4}, "", 1, false}};
    const std::string note = mapNoteText(m);
    const auto back = findMapBlock(note);
    CHECK(back && back->players == m.players && back->places.size() == 3);
    if (!back || back->places.size() != 3) return;
    CHECK(back->places[1].number == 2 && back->places[1].hidden && back->places[1].note == "Thieves' den");
    CHECK(back->places[2].number == 1 && !back->places[2].hidden && back->places[2].note.empty());
    CHECK(back->places[0].number == 0);
    CHECK(note.find("1. Inn\n2. [[Thieves' den|Den]] (hidden from players)\n") != std::string::npos);
    CHECK(note.find("- Gate\n") != std::string::npos && note.find("- Inn") == std::string::npos);
    const std::string safe = playerSafeText(note);
    CHECK(safe.find("Inn") != std::string::npos && safe.find("Den") == std::string::npos);
    CHECK(safe.find("place:") == std::string::npos);
    // Published again: only the list's own lines change.
    std::string mine = note;
    mine.insert(mine.find("## Numbered"), "My own words.\n\n");
    mine.insert(mine.find("```dnd-map"), "About the inn.\n\n");
    m.places = {{"Mill", {1, 1}, "", 1, false}};
    const std::string again = setNumberedList(mine, m.places);
    CHECK(again.find("1. Mill\n") != std::string::npos && again.find("1. Inn") == std::string::npos);
    CHECK(again.find("My own words.") != std::string::npos && again.find("About the inn.") != std::string::npos);
    CHECK(setNumberedList(again, m.places) == again);
    // No numbers any more, and a note that never had any.
    CHECK(setNumberedList(note, {}).find("Numbered") == std::string::npos);
    CHECK(setNumberedList(again, {}).find("About the inn.") != std::string::npos);
    CHECK(setNumberedList("Text\n", {}) == "Text\n");
    CHECK(setNumberedList("Text\n", m.places) == "Text\n\n## Numbered buildings\n\n1. Mill\n");
}

TEST(numbers_are_on_the_finished_picture) {
    WorldMapFile f;
    f.paint = newWorldPaint(640, 480, 3);
    f.paint.townUnit = 3;
    f.stamps = {house("Inn")};
    StampPictures pictures(2);
    const auto draw = [&](const std::vector<MapStamp>& all) {
        std::vector<std::uint8_t> px(640 * 480 * 4, 255);
        drawOverPaint(px, 640, 480, 1, f.paint, all, {}, f.border, f.scale, pictures);
        return px;
    };
    const auto bare = draw(f.stamps);
    giveNumber(f.stamps, 0, kMap);
    const auto with = draw(f.stamps);
    CHECK(bare != with);
    f.stamps[0].hidden = true;
    CHECK(draw(forPlayers(f.stamps, kMap)) == bare);
    f.stamps.push_back(list());
    tidyNumbers(f.stamps, kMap);
    const auto listed = draw(f.stamps);
    const std::size_t inBox = (230 * 640 + 412) * 4;
    CHECK(listed != with && listed[inBox + 2] < 230); // parchment, not white
}

TEST(towns_and_their_city_maps) {
    // In the block: a place's own map, and whose city map this is.
    MapPlaces m;
    m.map = "Maps/A.png", m.town = "Port Saltmere";
    m.places = {{"Saltmere", {1, 2}, "Port Saltmere"}, {"Camp", {3, 4}, ""}, {"Den", {5, 6}, "", 2, true}};
    m.places[1].city = "Maps/The hidden camp.png";
    const auto back = parseMapBlock(serializeMapBlock(m));
    CHECK(back && back->town == "Port Saltmere" && back->places.size() == 3);
    if (!back || back->places.size() != 3) return;
    CHECK(back->places[0].city.empty() && back->places[1].city == m.places[1].city && back->places[2].city.empty());
    CHECK(!back->places[1].hidden && back->places[1].number == 0 && back->places[2].hidden);
    // In a town's note, which stays as it was otherwise.
    const std::string note = "---\ntype: town\n---\n# Saltmere\n";
    const std::string with = setPickedCityMap(note, "Maps/B.png");
    CHECK(pickedCityMap(note).empty() && pickedCityMap(with) == "Maps/B.png");
    CHECK(with.find("type: town") != std::string::npos && setPickedCityMap(with, "") == note);
    // Towns with a note become places, but for those a label names already.
    MapStamp a, b;
    a.id = b.id = "village", a.note = "Port Saltmere", b.note = "Gull", b.x = 7, b.city = "Maps/G.png";
    MapLabel l;
    l.text = "Saltmere", l.note = "Port Saltmere";
    const auto places = stampPlaces({a, b, b}, {l});
    CHECK(places.size() == 1 && places[0].name == "Gull" && places[0].at.x == 7 && places[0].city == "Maps/G.png");
    // A map picked on the World page stays, until the label itself says another.
    const std::vector<MapPlace> made = {{"Saltmere", {}, "Port Saltmere"}};
    auto now = made, fresh = made;
    now[0].city = "Maps/B.png";
    CHECK(mergeLabelPlaces(now, made, fresh)[0].city == "Maps/B.png");
    fresh[0].city = "Maps/C.png";
    CHECK(mergeLabelPlaces(now, made, fresh)[0].city == "Maps/C.png");
    // In the map's file.
    WorldMapFile f;
    f.paint = newWorldPaint(64, 48, 3);
    f.town = "Port Saltmere", f.stamps = {b}, f.labels = {l}, f.placed = fresh;
    f.labels[0].city = "Maps/D.worldmap";
    const auto r = parseWorldMap(serializeWorldMap(f));
    CHECK(r && r->town == f.town && r->stamps == f.stamps && r->labels == f.labels);
    CHECK(r && r->placed.size() == 1 && r->placed[0].city == "Maps/C.png");
}
