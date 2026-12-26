// A building's battle map (#264).

#include "core/building_maps.h"
#include "core/handout.h"
#include "core/link_text.h"
#include "core/map_labels.h"
#include "core/map_names.h"
#include "core/world_map_file.h"
#include "test_framework.h"

using namespace dnd;

namespace {

const std::string kBell = "W/Campaigns/The Drowned Bell", kOther = "W/Campaigns/Other";
const std::string kInn = "W/Campaigns/The Drowned Bell/DnD Toolbox/Battle maps/Inn.json";

MapStamp building(double x, double y, const std::string& name = "", int number = 0) {
    MapStamp s;
    s.id = "city-inn";
    s.x = x, s.y = y;
    s.name = name;
    s.number = number;
    return s;
}

} // namespace

TEST(building_maps_one_for_each_campaign) {
    CHECK(battleMapFile(kBell, "Inn") == kInn);
    std::vector<std::string> files;
    pickBattleMap(files, kBell, "Inn");
    pickBattleMap(files, kOther, "Cellar 1.5");
    CHECK(files.size() == 2);
    CHECK(battleMapOf(files, kBell) == "Inn" && battleMapOf(files, kOther) == "Cellar 1.5");
    CHECK(battleMapOf(files, "W/Campaigns/The Drowned") == "" && battleMapOf(files, "") == "");
    pickBattleMap(files, kBell, "Attic");
    CHECK(files.size() == 2 && battleMapOf(files, kBell) == "Attic");
    pickBattleMap(files, kBell, "");
    CHECK(files.size() == 1 && battleMapOf(files, kBell) == "");
}

TEST(building_maps_in_the_note) {
    MapPlaces m;
    m.map = "Maps/Port.png";
    m.places = {{"Inn", {1, 2}, ""}, {"Mill", {3, 4}, "Mill", 2, true, "", {kInn, "b.json"}}, {"Keep", {5, 6}, ""}};
    m.places[2].city = "Maps/Keep.png";
    m.places[2].battles = {kInn};
    const std::string block = serializeMapBlock(m);
    CHECK(block.find("place: Inn | 1.0,2.0\n") != std::string::npos);
    const auto back = parseMapBlock(block);
    CHECK(back && back->places.size() == 3);
    CHECK(back->places[0].battles.empty());
    CHECK(back->places[1].battles == m.places[1].battles && back->places[1].city.empty());
    CHECK(back->places[1].number == 2 && back->places[1].hidden && back->places[1].note == "Mill");
    CHECK(back->places[2].city == "Maps/Keep.png" && back->places[2].battles.size() == 1);

    // A renamed one, and nothing else.
    const std::string note = "# Port\n\n```dnd-map\n" + block + "```\n";
    const std::string now = editNoteLinks(note, [](const FileLink& l) {
        return l.kind == LinkKind::BattleMap && l.target == kInn ? battleMapFile(kBell, "The Inn") : l.target;
    });
    const auto places = findMapBlock(now);
    CHECK(places && battleMapOf(places->places[1].battles, kBell) == "The Inn");
    CHECK(places->places[1].battles[1] == "b.json" && places->places[2].city == "Maps/Keep.png");
    CHECK(battleMapOf(places->places[2].battles, kBell) == "The Inn");
}

TEST(building_maps_in_the_map_file) {
    WorldMapFile f;
    f.paint = newWorldPaint(256, 256, 1);
    f.paint.townUnit = 3;
    f.stamps = {building(100, 100)};
    f.stamps[0].battles = {kInn};
    f.placed = {{"Inn", {}, ""}};
    f.placed[0].battles = {kInn};
    const std::string bytes = serializeWorldMap(f);
    const auto back = parseWorldMap(bytes);
    CHECK(back && back->stamps[0].battles == f.stamps[0].battles && back->placed[0].battles == f.stamps[0].battles);
    const auto links = worldMapLinks(bytes);
    CHECK(links.size() == 2 && links[0].kind == LinkKind::BattleMap && links[0].target == kInn);
    const auto now = parseWorldMap(editWorldMapLinks(bytes, [](const FileLink&) { return std::string("x.json"); }));
    CHECK(now && now->stamps[0].battles[0] == "x.json" && now->placed[0].battles[0] == "x.json");
}

TEST(building_maps_places) {
    std::vector<MapStamp> all = {building(100, 100, "Harbor Inn", 1), building(300, 100), building(500, 100),
                                 building(700, 100, "Old Mill"), building(900, 100)};
    for (std::size_t i = 0; i < 4; ++i) all[i].battles = {kInn};
    auto places = buildingPlaces(all);
    CHECK(places.size() == 4);
    CHECK(places[0].name == "Harbor Inn" && !places[0].hidden && places[0].battles == all[0].battles);
    CHECK(places[1].name == "Inn" && places[1].hidden); // there for its battle map alone: players aren't told
    CHECK(places[2].name == "Inn 2" && places[2].hidden);
    CHECK(places[3].name == "Old Mill" && places[3].hidden);
    CHECK(playerSafeText("- " + places[1].name + " " + kHiddenMark + "\n").find("Inn") == std::string::npos);

    for (int i = 0; i < 4; ++i) {
        CHECK(buildingOfPlace(all, places[static_cast<std::size_t>(i)]) == i);
        CHECK(placeOfBuilding(places, all[static_cast<std::size_t>(i)]) == i);
    }
    CHECK(placeOfBuilding(places, all[4]) == -1);

    // Taken over by the note's places, also after the building got another name.
    all[0].name = "The Gilded Anchor";
    all[0].battles.clear();
    all[4].battles = {kInn};
    int missing = 0;
    CHECK(battleMapsToPlaces(all, places, &missing) && missing == 1);
    CHECK(places[0].battles.empty() && places[1].battles.size() == 1);
    CHECK(!battleMapsToPlaces(all, places));
}

TEST(building_maps_picked_on_the_world_page_stay) {
    MapPlace mine{"Mill", {3, 4}, "Mill"}, made = mine, fresh = mine;
    mine.battles = {kInn};
    CHECK(mergeLabelPlaces({mine}, {made}, {fresh})[0].battles == mine.battles);
    fresh.battles = {"other.json"};
    CHECK(mergeLabelPlaces({mine}, {made}, {fresh})[0].battles == fresh.battles);
}
