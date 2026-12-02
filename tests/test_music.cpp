#include "core/music.h"
#include "test_framework.h"

TEST(music_note_parse) {
    const std::string note = "---\ntags:\n  - utility\n---\nSong choices\n\n# Ambient\n\n###### City\n"
                             "1. <span style='color: #C64B8C';>Two Cents Party</span>: Arcadia city walk\n"
                             "\t- https://open.spotify.com/track/abc?si=1\n"
                             "2. <span style='color: #C64B8C';>Name</span>:\n\t- \n"
                             "# Battle\n###### Fast\n"
                             "1. <span>Clash</span>: Big fights\n\t- https://www.youtube.com/watch?v=x\n";
    const auto tracks = dnd::parseMusicNote(note);
    CHECK(tracks.size() == 2);
    CHECK(tracks[0].heading == "Ambient / City");
    CHECK(tracks[0].name == "Two Cents Party");
    CHECK(tracks[0].description == "Arcadia city walk");
    CHECK(tracks[0].url == "https://open.spotify.com/track/abc?si=1");
    CHECK(tracks[1].heading == "Battle / Fast");
    CHECK((dnd::musicHeadings(tracks) == std::vector<std::string>{"Ambient / City", "Battle / Fast"}));
}

TEST(music_scene_map) {
    const auto map = dnd::parseSceneMap("Combat=Battle / Fast,Battle / Grand;Tavern=Ambient / Chill;Bad");
    CHECK(map.size() == 2);
    CHECK(map.at("Combat").size() == 2);
    CHECK(dnd::parseSceneMap(dnd::serializeSceneMap(map)) == map);
}
