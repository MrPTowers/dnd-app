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

TEST(music_usage_and_frequent) {
    std::vector<dnd::MusicTrack> tracks;
    for (int i = 0; i < 10; ++i) {
        dnd::MusicTrack t;
        t.group = "Ambient";
        t.mood = "City";
        t.heading = "Ambient / City";
        t.name = "Track " + std::to_string(i);
        t.url = "https://youtu.be/" + std::to_string(i);
        tracks.push_back(t);
    }

    dnd::MusicUsage u;
    u.recordPlay("Track 2");
    u.recordPlay("Track 2");
    u.recordPlay("Track 5");
    u.recordPlay("Track 1");
    u.recordPlay("Track 1");
    u.recordPlay("Track 1");
    u.recordPlay("Removed Track");
    CHECK(u.playCount("Track 1") == 3);
    CHECK(u.playCount("Track 0") == 0);

    // Most played first, note order on ties; removed track is ignored.
    auto freq = dnd::frequentMusicTracks(tracks, u, 8);
    CHECK((freq == std::vector<std::size_t>{1, 2, 5}));

    // Pinned tracks come first regardless of play count; unstar removes.
    CHECK(u.togglePin("Track 9"));
    CHECK(u.togglePin("Track 2"));
    CHECK(u.isPinned("Track 9") && u.isPinned("Track 2"));
    freq = dnd::frequentMusicTracks(tracks, u, 8);
    CHECK((freq == std::vector<std::size_t>{9, 2, 1, 5}));
    CHECK(!u.togglePin("Track 9"));
    freq = dnd::frequentMusicTracks(tracks, u, 8);
    CHECK((freq == std::vector<std::size_t>{2, 1, 5}));
    // Removed from Frequently used (#370): unpinned and its plays forgotten.
    u.forget("Track 2");
    CHECK(!u.isPinned("Track 2") && u.playCount("Track 2") == 0);
    freq = dnd::frequentMusicTracks(tracks, u, 8);
    CHECK((freq == std::vector<std::size_t>{1, 5}));

    // Capped at maxCount for unpinned tracks, while all pinned tracks stay.
    for (int i = 0; i < 10; ++i) u.recordPlay(tracks[static_cast<std::size_t>(i)].name);
    CHECK(dnd::frequentMusicTracks(tracks, u, 4).size() == 4);
    for (int i = 0; i < 6; ++i)
        if (!u.isPinned(tracks[static_cast<std::size_t>(i)].name))
            u.togglePin(tracks[static_cast<std::size_t>(i)].name);
    CHECK(dnd::frequentMusicTracks(tracks, u, 4).size() == 6);

    // Per-vault persistence round-trip preserves other vaults and tolerates trailing slashes.
    std::string json = dnd::serializeMusicUsage("", "/vaults/a/", u);
    dnd::MusicUsage other;
    other.recordPlay("Other Song");
    other.togglePin("Other Song");
    json = dnd::serializeMusicUsage(json, "/vaults/b", other);

    const dnd::MusicUsage loadedA = dnd::parseMusicUsage(json, "/vaults/a");
    const dnd::MusicUsage loadedB = dnd::parseMusicUsage(json, "/vaults/b/");
    CHECK(loadedA.playCount("Track 1") == u.playCount("Track 1"));
    CHECK(loadedA.pinned == u.pinned);
    CHECK(loadedB.playCount("Other Song") == 1 && loadedB.isPinned("Other Song"));
    CHECK(dnd::parseMusicUsage("not json", "/vaults/a").plays.empty());
}

// Search and the remembered mood (#474).
TEST(music_search) {
    const auto tracks = dnd::parseMusicNote(kNote); // Two Cents Party (City, #tavern), Warm up (Battle), Clash (Fast)
    CHECK(dnd::searchMusicTracks(tracks, "").empty());
    CHECK(dnd::searchMusicTracks(tracks, "   ").empty());
    auto r = dnd::searchMusicTracks(tracks, "CLASH");
    CHECK(r.size() == 1 && tracks[r[0]].name == "Clash");
    r = dnd::searchMusicTracks(tracks, "tavern"); // a tag
    CHECK(r.size() == 1 && tracks[r[0]].name == "Two Cents Party");
    r = dnd::searchMusicTracks(tracks, "battle fights"); // every word, across group and description
    CHECK(r.size() == 1 && tracks[r[0]].name == "Clash");
    r = dnd::searchMusicTracks(tracks, "fight"); // "Before a fight" and "Big fights": note order, both rank 2
    CHECK(r.size() == 2 && tracks[r[0]].name == "Warm up" && tracks[r[1]].name == "Clash");
    r = dnd::searchMusicTracks(tracks, "cl"); // a name starting with it comes before names holding it elsewhere
    CHECK(!r.empty() && tracks[r[0]].name == "Clash");
    CHECK(dnd::searchMusicTracks(tracks, "nothing like this").empty());

    const auto moods = dnd::musicMoods(tracks);
    CHECK(!moods.empty() && dnd::musicMoodKey(moods[0]) == "Ambient / City");
    dnd::MusicUsage u;
    u.lastMood = "Battle / Fast";
    const std::string json = dnd::serializeMusicUsage("", "/vault", u);
    CHECK(dnd::parseMusicUsage(json, "/vault").lastMood == "Battle / Fast");
}

// The bot command (#473).
TEST(music_copy_text) {
    CHECK(dnd::musicCopyText("", "https://youtu.be/x") == "https://youtu.be/x");
    CHECK(dnd::musicCopyText("  ", "https://youtu.be/x") == "https://youtu.be/x");
    CHECK(dnd::musicCopyText(" /play ", "https://youtu.be/x") == "/play https://youtu.be/x");
    CHECK(dnd::musicCopyText("!p", "https://open.spotify.com/track/a") == "!p https://open.spotify.com/track/a");
}

// Music cues (#475).
TEST(music_cues) {
    const auto tracks = dnd::parseMusicNote(kNote);
    const auto moods = dnd::musicMoods(tracks);
    const int battle = dnd::combatMusicMood(moods, false);
    CHECK(battle >= 0 && moods[static_cast<std::size_t>(battle)].group == "Battle");
    CHECK(dnd::combatMusicMood(moods, true) == -1); // no boss mood in this note

    std::vector<dnd::MusicMood> custom(3);
    custom[0] = {"Ambient", "Fight club bar", {0}}; // "fight" in an ambient name still counts as battle
    custom[1] = {"Battle", "Boss", {1}};
    custom[2] = {"Battle", "Fast", {2}};
    CHECK(dnd::combatMusicMood(custom, true) == 1);
    CHECK(dnd::combatMusicMood(custom, false) == 0);
    custom[0].tracks.clear(); // empty moods are skipped
    CHECK(dnd::combatMusicMood(custom, false) == 2);

    auto cue = dnd::findMusicCue(tracks, moods, "clash"); // a track, any case
    CHECK(cue.track >= 0 && tracks[static_cast<std::size_t>(cue.track)].name == "Clash" && cue.mood == -1);
    cue = dnd::findMusicCue(tracks, moods, " Fast ");
    CHECK(cue.track == -1 && cue.mood >= 0 && moods[static_cast<std::size_t>(cue.mood)].name == "Fast");
    cue = dnd::findMusicCue(tracks, moods, "Battle / Fast"); // the full mood key
    CHECK(cue.mood >= 0 && moods[static_cast<std::size_t>(cue.mood)].name == "Fast");
    cue = dnd::findMusicCue(tracks, moods, "tavern"); // a tag mood
    CHECK(cue.mood >= 0);
    cue = dnd::findMusicCue(tracks, moods, "silence");
    CHECK(cue.track == -1 && cue.mood == -1);
}
