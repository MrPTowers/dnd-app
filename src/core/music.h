#pragma once

// The vault's music note (e.g. Music.md): tracks listed under headings, each a numbered item
// "Name: description" with its Spotify / YouTube link on the next line. Scenes (combat, tavern,
// travel...) are mapped to headings in Settings so the app can suggest tracks.

#include <map>
#include <string>
#include <vector>

namespace dnd {

struct MusicTrack {
    std::string heading; // "Ambient / City" (the parent heading, then the nearest one)
    std::string name;
    std::string description;
    std::string url;
};

// Tracks with a link (placeholder items without one are skipped). HTML tags in names are removed.
std::vector<MusicTrack> parseMusicNote(const std::string& markdown);
// The headings that have tracks, in note order.
std::vector<std::string> musicHeadings(const std::vector<MusicTrack>& tracks);

// Scenes the app can suggest music for.
const std::vector<std::string>& musicScenes();
// "Combat=Battle / Fast,Battle / Grand;Tavern=Ambient / Chill" <-> scene -> headings.
std::map<std::string, std::vector<std::string>> parseSceneMap(const std::string& text);
std::string serializeSceneMap(const std::map<std::string, std::vector<std::string>>& map);

} // namespace dnd
