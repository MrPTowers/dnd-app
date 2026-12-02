#include "core/music.h"
#include "test_framework.h"

namespace {
const std::string kNote = "---\ntags:\n  - utility\n---\nSong choices\n\n# Ambient\n\n###### City\n"
                          "1. <span style='color: #C64B8C';>Two Cents Party</span>: Arcadia city walk\n"
                          "\t- https://open.spotify.com/track/abc?si=1\n"
                          "\t- tags: Tavern, night\n"
                          "2. <span style='color: #C64B8C';>Name</span>:\n\t- \n"
                          "# Battle\n1. Warm up: Before a fight\n\t- https://youtu.be/w\n"
                          "###### Fast\n"
                          "1. <span>Clash</span>: Big fights\n\t- https://www.youtube.com/watch?v=x\n";
}

TEST(music_note_parse) {
    const auto tracks = dnd::parseMusicNote(kNote);
    CHECK(tracks.size() == 3);
    CHECK(tracks[0].group == "Ambient" && tracks[0].mood == "City" && tracks[0].heading == "Ambient / City");
    CHECK(tracks[0].name == "Two Cents Party" && tracks[0].description == "Arcadia city walk");
    CHECK(tracks[0].url == "https://open.spotify.com/track/abc?si=1");
    CHECK((tracks[0].tags == std::vector<std::string>{"Tavern", "night"}));
    CHECK(tracks[0].firstLine == 9 && tracks[0].lastLine == 11);
    CHECK(tracks[1].group == "Battle" && tracks[1].mood == "Battle" && tracks[1].name == "Warm up");
    CHECK(tracks[2].mood == "Fast" && tracks[2].name == "Clash");
}

TEST(music_moods) {
    const auto moods = dnd::musicMoods(dnd::parseMusicNote(kNote));
    CHECK(moods.size() == 5); // City, Battle, Fast, then the tags Tavern and night under Other
    CHECK(moods[0].name == "City" && moods[1].name == "Battle" && moods[2].name == "Fast");
    CHECK(moods[3].group == "Other" && moods[3].name == "Tavern" && moods[3].tracks.size() == 1);
    CHECK(dnd::musicService("https://open.spotify.com/track/1") == "spotify");
    CHECK(dnd::musicService("https://youtu.be/x") == "youtube" && dnd::musicService("https://x.com").empty());
    CHECK(dnd::musicOEmbedUrl("https://youtu.be/a?b=c") ==
          "https://www.youtube.com/oembed?format=json&url=https%3A%2F%2Fyoutu.be%2Fa%3Fb%3Dc");
    CHECK(dnd::musicOEmbedTitle(R"({"title":" Wild Boar Inn ","type":"rich"})") == std::string("Wild Boar Inn"));
    CHECK(!dnd::musicOEmbedTitle("not json"));
}

TEST(music_note_edits) {
    const auto tracks = dnd::parseMusicNote(kNote);
    // Add to an existing mood: numbered and styled after its last item.
    dnd::MusicTrack add;
    add.group = "Ambient";
    add.mood = "City";
    add.name = "Folsense";
    add.description = "Chill walk";
    add.url = "https://youtu.be/f";
    std::string note = dnd::musicNoteWithTrack(kNote, add);
    CHECK(
        note.find("2. <span style='color: #C64B8C';>Folsense</span>: Chill walk\n\t- https://youtu.be/f\n\t- tags:") ==
        std::string::npos);
    CHECK(note.find("\t- tags: Tavern, night\n2. <span style='color: #C64B8C';>Folsense</span>: Chill walk\n"
                    "\t- https://youtu.be/f\n") != std::string::npos);
    auto parsed = dnd::parseMusicNote(note);
    CHECK(parsed.size() == 4 && parsed[1].name == "Folsense" && parsed[1].mood == "City");
    // A new mood inside a group, and a new group.
    add.group = "Battle";
    add.mood = "Boss";
    add.tags = {"Grand"};
    note = dnd::musicNoteWithTrack(note, add);
    add.group = "Sad";
    add.mood = "Tragic";
    add.tags.clear();
    note = dnd::musicNoteWithTrack(note, add);
    parsed = dnd::parseMusicNote(note);
    CHECK(parsed.size() == 6);
    CHECK(parsed[4].group == "Battle" && parsed[4].mood == "Boss" && parsed[4].tags.size() == 1);
    CHECK(parsed[5].group == "Sad" && parsed[5].mood == "Tragic");
    CHECK(note.find("###### Boss\n1. Folsense: Chill walk") != std::string::npos);
    // Edit keeps the number and span; moving changes mood; remove deletes all the track's lines.
    dnd::MusicTrack edited = tracks[0];
    edited.name = "Two Cents";
    edited.tags = {};
    note = dnd::musicNoteWithEdit(kNote, tracks[0], edited);
    CHECK(note.find("1. <span style='color: #C64B8C';>Two Cents</span>: Arcadia city walk\n"
                    "\t- https://open.spotify.com/track/abc?si=1\n2.") != std::string::npos);
    edited.mood = "Fast";
    edited.group = "Battle";
    parsed = dnd::parseMusicNote(dnd::musicNoteWithEdit(kNote, tracks[0], edited));
    CHECK(parsed.size() == 3 && parsed[2].name == "Two Cents" && parsed[2].mood == "Fast");
    parsed = dnd::parseMusicNote(dnd::musicNoteWithout(kNote, tracks[0]));
    CHECK(parsed.size() == 2 && parsed[0].name == "Warm up");
}
