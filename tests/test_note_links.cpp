#include "test_framework.h"

#include "core/link_text.h"
#include "core/map_route.h"
#include "core/note_links.h"
#include "core/reorganize.h"
#include "core/rng.h"
#include "core/storage.h"
#include "core/world_map_file.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
std::string read(const fs::path& path) { return dnd::readFile(path.string()).value_or(""); }
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string note(const std::string& id, const std::string& body = "") {
    return "---\ntags: [place]\n" + (id.empty() ? "" : "dnd-id: " + id + "\n") + "---\n" + body;
}

dnd::WorldMapFile smallMap() {
    dnd::WorldMapFile map;
    map.name = "Coast";
    map.paint = dnd::newWorldPaint(64, 64, 1);
    map.image = "W/Maps/Coast.png";
    map.playersImage = "W/Maps/Coast (players).png";
    map.note = "W/Maps/Coast.md";
    map.guide.image = "Sketch.png";
    dnd::MapLabel l;
    l.text = "Port Ash";
    l.note = "Port Ash";
    l.city = "W/Maps/Port.png";
    map.labels.push_back(l);
    dnd::MapRegion g;
    g.points = {{0, 0}, {9, 0}, {9, 9}};
    g.name = "North";
    g.note = "W/Places/North";
    map.paint.regions.push_back(g);
    map.placed = {{"Port Ash", {}, "Port Ash"}};
    map.noteIds = {{"Port Ash", "aport111"}, {"Gone", "agone111"}};
    return map;
}

// A vault with a map, two notes called Inn and links of every kind.
fs::path makeVault(const char* name) {
    const fs::path root = name;
    fs::remove_all(root);
    fs::create_directories(root / ".obsidian");
    write(root / "W/Places/Port Ash.md", note("aport111", "The [[Inn]].\n"));
    write(root / "W/Places/North.md", note("anorth11"));
    write(root / "W/Places/Inn.md", note("ainn1111"));
    write(root / "Other/Inn.md", note("ainn2222"));
    write(root / "W/Maps/Port.png", "PNG");
    write(root / "W/Maps/Coast.png", "PNG");
    write(root / "W/Maps/Coast (players).png", "PNG");
    write(root / "W/Maps/Sketch.png", "PNG");
    write(root / "W/Maps/Coast.worldmap", dnd::serializeWorldMap(smallMap()));
    write(root / "W/Maps/Coast.md", "---\ntags: [map]\n---\n![[W/Maps/Coast.png]]\n\n- [[Port Ash]]\n\n```dnd-map\n"
                                    "map: W/Maps/Coast.png\n"
                                    "place: Port Ash | 1.0,2.0 | Port Ash | | W/Maps/Port.png\n"
                                    "place: The inn | 3.0,4.0 | W/Places/Inn | 2 hidden\n"
                                    "players: W/Maps/Coast (players).png\n"
                                    "id: aport111 | Port Ash\n```\n");
    write(root / "Old map.md",
          "```leaflet\nid: x\nimage: [[W/Maps/Port.png]]\nmarker: default, 1, 2, [[Port Ash]]\n```\n");
    return root;
}

} // namespace

TEST(note_ids_made_and_checked) {
    dnd::Rng rng(7);
    const std::string a = dnd::newNoteId(rng), b = dnd::newNoteId(rng);
    CHECK(dnd::validNoteId(a) && dnd::validNoteId(b) && a != b);
    CHECK(!dnd::validNoteId("12345678") && !dnd::validNoteId("abc") && !dnd::validNoteId("ABCDEFGH"));
}

TEST(note_id_written) {
    const auto with = [](const std::string& text) { return dnd::withNoteId(text, "k7m2q9x4").value_or("no"); };
    CHECK(with("---\ntags: [npc]\n# c\nnested:\n  a: 1\n---\n# Bo\n") ==
          "---\ntags: [npc]\n# c\nnested:\n  a: 1\ndnd-id: k7m2q9x4\n---\n# Bo\n");
    CHECK(with("# Bo\r\ntext") == "---\r\ndnd-id: k7m2q9x4\r\n---\r\n# Bo\r\ntext");
    CHECK(with("---\r\na: 1\r\n---\r\nx\n") == "---\r\na: 1\r\ndnd-id: k7m2q9x4\r\n---\r\nx\n"); // mixed ends stay
    CHECK(with("") == "---\ndnd-id: k7m2q9x4\n---\n");
    CHECK(with("---\n---\nx") == "---\ndnd-id: k7m2q9x4\n---\nx");
    CHECK(with("---\ntags:\n- a\n- b\n---\n") == "---\ntags:\n- a\n- b\ndnd-id: k7m2q9x4\n---\n");
    CHECK(with("---\ndnd-id: old\na: 1\n---\n") == "---\ndnd-id: k7m2q9x4\na: 1\n---\n");
    const std::string once = with("text");
    CHECK(with(once) == once);
    // Notes it would spoil.
    for (const char* bad : {"---\ntags: [x]\n# Bo\n", "---\n\nText\n\n---\nmore\n", "---\n# Title\n---\n",
                            "\xEF\xBB\xBF---\ntags: [x]\n---\n", "\xFF\xFEx", " ---\na: 1\n---\n"})
        CHECK(with(bad) == "no");
}

TEST(note_links_read) {
    const auto links = dnd::noteBlockLinks("[[Text]]\n```dnd-map\nmap: A.png\nplace: X | 1,2 | Port\n"
                                           "place: Y | 1,2 | | 3 | City.png\nplace: Z | 1,2\ntown: Port\n"
                                           "id: k7m2q9x4 | Port\n```\n```\n[[Code]]\n```\n"
                                           "```dnd-route\nmap: A.png\nstops: ; Port; Elm\n```\n"
                                           "~~~leaflet\nimage: B.png\nmarker: default, 1, 2, [[Elm]]\n"
                                           "marker: default, 1, 2, Oak, x\nmarker: default, 1, 2\n~~~\n");
    using P = dnd::LinkPlace;
    using K = dnd::LinkKind;
    const std::vector<dnd::FileLink> wanted = {{P::Map, K::File, "A.png"},    {P::Map, K::Note, "Port", "k7m2q9x4"},
                                               {P::Map, K::File, "City.png"}, {P::Map, K::Note, "Port", "k7m2q9x4"},
                                               {P::Route, K::File, "A.png"},  {P::Route, K::Note, "Port"},
                                               {P::Route, K::Note, "Elm"},    {P::Leaflet, K::File, "B.png"},
                                               {P::Leaflet, K::Note, "Elm"},  {P::Leaflet, K::Note, "Oak"}};
    CHECK(links == wanted);
    CHECK(dnd::worldMapLinks(dnd::serializeWorldMap(smallMap())).size() == 8);
    CHECK(dnd::worldMapLinks("something else").empty());
}

TEST(note_links_edited) {
    const std::string text =
        "---\nhome: \"[[Port]]\"\n---\r\n[[Port#Docks|the port]] ![[Port.png]] [[Port.md]] [[ Port ]]\n"
        "| [[Port\\|p]] |\n[[Portside]] [[Port\n```\n[[Port]]\n```\n"
        "```dnd-map\nmap: A.png\nplace: Port | 1,2 | Port | 3 hidden | C.png\ntown:  Port\n"
        "id: k7m2q9x4 | Port\nterrain: 0 ..\n```\n"
        "```dnd-route\nstops: Port; ;Port\n```\n```leaflet\nmarker: a, 1, 2, [[Port]]\n```\nend";
    const auto same = [](const dnd::FileLink& l) { return l.target; };
    CHECK(dnd::editNoteLinks(text, same) == text);
    const auto renamed = [](const dnd::FileLink& l) { return l.target == "Port" ? std::string("Haven") : l.target; };
    CHECK(dnd::editNoteLinks(text, renamed) ==
          "---\nhome: \"[[Haven]]\"\n---\r\n[[Haven#Docks|the port]] ![[Port.png]] [[Haven.md]] [[Haven]]\n"
          "| [[Haven\\|p]] |\n[[Portside]] [[Port\n```\n[[Port]]\n```\n"
          "```dnd-map\nmap: A.png\nplace: Port | 1,2 | Haven | 3 hidden | C.png\ntown:  Haven\n"
          "id: k7m2q9x4 | Haven\nterrain: 0 ..\n```\n"
          "```dnd-route\nstops: Haven; ;Haven\n```\n```leaflet\nmarker: a, 1, 2, [[Haven]]\n```\nend");
    // A .worldmap file: its painted data stays, the table of IDs follows.
    const std::string bytes = dnd::serializeWorldMap(smallMap());
    CHECK(dnd::editWorldMapLinks(bytes, same) == bytes);
    const auto map = dnd::parseWorldMap(dnd::editWorldMapLinks(
        bytes, [](const dnd::FileLink& l) { return l.target == "Port Ash" ? std::string("Haven") : l.target; }));
    CHECK(map && map->labels[0].note == "Haven" && map->labels[0].text == "Port Ash" && map->placed[0].note == "Haven");
    CHECK(map && map->noteIds == dnd::NoteIds({{"Haven", "aport111"}}));
}

TEST(note_ids_in_files) {
    const auto map = dnd::parseWorldMap(dnd::serializeWorldMap(smallMap()));
    CHECK(map && map->noteIds == dnd::NoteIds({{"Port Ash", "aport111"}})); // only of what it links to
    dnd::MapPlaces places;
    places.map = "A.png";
    places.town = "Port";
    places.places = {{"The | inn", {1, 2}, "Inn"}, {"X", {3, 4}, "Elm"}};
    places.places[0].name = "The inn";
    places.noteIds = {{"Port", "aport111"}, {"Inn", "ainn1111"}, {"Gone", "agone111"}};
    const auto back = dnd::parseMapBlock(dnd::serializeMapBlock(places));
    CHECK(back && back->noteIds == dnd::NoteIds({{"Port", "aport111"}, {"Inn", "ainn1111"}}));
    CHECK(back && back->places.size() == 2 && back->places[0].note == "Inn" && back->town == "Port");
}

TEST(vault_follows_ids) {
    const fs::path root = makeVault("test_note_links_follow");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    CHECK(vault.withId("ainn2222") && vault.withId("ainn2222")->path == "Other/Inn.md" && !vault.withId("azzzzzzz"));
    CHECK(vault.linkName(*vault.find("W/Places/North.md")) == "North");
    CHECK(vault.linkName(*vault.find("Other/Inn.md")) == "Other/Inn"); // two notes are called that
    CHECK(vault.mapFiles().size() == 1 && vault.mapFiles()[0].links.size() == 8);
    // A place on a map counts as a link to the note.
    const auto back = vault.backlinks("W/Places/Inn.md");
    CHECK(back.size() == 2);
    CHECK(vault.backlinks("W/Places/Port Ash.md").size() == 2); // the map's note once, and the leaflet one

    // Renamed outside the app: the map still finds it, and knows its new name.
    fs::rename(root / "W/Places/Port Ash.md", root / "W/Places/Haven.md");
    CHECK(vault.refresh());
    const dnd::FileLink link{dnd::LinkPlace::Map, dnd::LinkKind::Note, "Port Ash", "aport111"};
    CHECK(vault.follow(link) && vault.follow(link)->path == "W/Places/Haven.md");
    CHECK(dnd::freshLinkName(vault, link, "") == "Haven");
    // Another note takes the old name: the ID still wins.
    write(root / "W/Places/Port Ash.md", note("anew1111"));
    vault.refresh();
    CHECK(vault.follow(link) && vault.follow(link)->path == "W/Places/Haven.md");
    // A copy has the same ID: the name tells them apart.
    write(root / "W/Places/Port Ash.md", note("aport111"));
    vault.refresh();
    CHECK(vault.follow(link) && vault.follow(link)->path == "W/Places/Port Ash.md");
    dnd::NoteIds ids = {{"North", "alost111"}};
    dnd::learnNoteIds(vault, {"North", "Nobody", "", "W/Places/Inn"}, "", ids);
    CHECK(ids == dnd::NoteIds({{"North", "anorth11"}, {"W/Places/Inn", "ainn1111"}}));
    fs::remove_all(root);
}

TEST(relink_after_moving) {
    const fs::path root = makeVault("test_note_links_move");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    // A rename, a move that makes a title lead elsewhere, and a picture.
    const auto out = dnd::relinkVault(vault, {{"W/Places/Port Ash.md", "W/Towns/Haven.md"},
                                              {"W/Places/North.md", "W/Lands/North.md"},
                                              {"W/Places/Inn.md", "Zed/Inn.md"},
                                              {"W/Maps/Port.png", "W/Maps/Cities/Port.png"}});
    const std::string map = out.contents.at("W/Maps/Coast.md");
    CHECK(has(map, "- [[Haven]]\n") && has(map, "place: Port Ash | 1.0,2.0 | Haven | | W/Maps/Cities/Port.png\n"));
    CHECK(has(map, "| Zed/Inn | 2 hidden\n") && has(map, "id: aport111 | Haven\n"));
    CHECK(has(out.contents.at("Old map.md"), "image: [[W/Maps/Cities/Port.png]]\nmarker: default, 1, 2, [[Haven]]"));
    CHECK(has(out.contents.at("W/Places/Port Ash.md"), "The [[Zed/Inn]].")); // it was the Inn beside it
    const auto file = dnd::parseWorldMap(out.contents.at("W/Maps/Coast.worldmap"));
    CHECK(file && file->labels[0].note == "Haven" && file->labels[0].city == "W/Maps/Cities/Port.png");
    CHECK(file && file->paint.regions[0].note == "W/Lands/North" && file->image == "W/Maps/Coast.png");
    CHECK(dnd::relinkVault(vault, {}).contents.empty());
    fs::remove_all(root);
}

TEST(tidy_moves_a_map_whole) {
    const fs::path root = makeVault("test_note_links_tidy");
    fs::remove_all("test_note_links_backups");
    dnd::VaultIndex vault;
    CHECK(vault.open(root.string()));
    const std::string before = read(root / "W/Maps/Coast.worldmap");
    const auto done = dnd::applyReorganization(
        vault, {{"W/Maps/Coast.md", "W/Maps/World/Coast.md", "map", "", false, "world"}}, "test_note_links_backups");
    CHECK(done.errors.empty() && done.moved == 1 && done.attachmentsMoved == 4);
    const auto file = dnd::parseWorldMap(read(root / "W/Maps/World/Coast.worldmap"));
    CHECK(file && file->note == "W/Maps/World/Coast.md" && file->image == "W/Maps/World/Coast.png");
    CHECK(file && file->playersImage == "W/Maps/World/Coast (players).png" &&
          file->labels[0].city == "W/Maps/Port.png");
    CHECK(fs::exists(root / "W/Maps/World/Sketch.png") && fs::exists(root / "W/Maps/World/Coast (players).png"));
    const std::string moved = read(root / "W/Maps/World/Coast.md");
    CHECK(has(moved, "map: W/Maps/World/Coast.png\n") && has(moved, "players: W/Maps/World/Coast (players).png\n"));
    CHECK(dnd::undoReorganization(root.string(), done.logDir).errors.empty());
    CHECK(read(root / "W/Maps/Coast.worldmap") == before && !fs::exists(root / "W/Maps/World"));
    fs::remove_all(root);
    fs::remove_all("test_note_links_backups");
}

TEST(markdown_links_moved) {
    const std::map<std::string, std::string> moved = {{"Unsorted/Sailor.md", "W/NPCs/Sailor.md"}};
    int changes = 0;
    std::string out = dnd::moveMarkdownLinks("[l](Unsorted/Sailor.md) [a](/Unsorted/Sailor.md#x) [w](https://a.b/c.md) "
                                             "[p](50% off)\n```\n[l](Unsorted/Sailor.md)\n```\n",
                                             "Index.md", "Index.md", moved, &changes);
    CHECK(out == "[l](W/NPCs/Sailor.md) [a](/W/NPCs/Sailor.md#x) [w](https://a.b/c.md) [p](50% off)\n```\n"
                 "[l](Unsorted/Sailor.md)\n```\n");
    CHECK(changes == 2);
    // The moved note's own links.
    out = dnd::moveMarkdownLinks("[port](../W/Places/Port%20Town.md)", "Unsorted/Sailor.md", "W/NPCs/Sailor.md", moved);
    CHECK(out == "[port](../Places/Port%20Town.md)");
}
