#pragma once

// The vault's music note (e.g. Music.md): tracks listed under headings, each a numbered item
// "Name: description" with its Spotify / YouTube link on a sub-bullet and optional extra moods on
// another ("- tags: tavern, night"). Top headings (# Ambient) group the moods (###### City);
// tracks right under a top heading form a mood named after it.

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct MusicTrack {
    std::string group;   // top heading: "Ambient" ("" if none)
    std::string mood;    // its sub-heading: "City" (the group itself for tracks right under it)
    std::string heading; // "Ambient / City"
    std::string name;
    std::string description;
    std::string url;
    std::vector<std::string> tags;     // extra moods
    int firstLine = -1, lastLine = -1; // the track's lines in the note (0-based, inclusive)
};

// Tracks with a link (placeholder items without one are skipped). HTML tags in names are removed.
std::vector<MusicTrack> parseMusicNote(const std::string& markdown);

struct MusicMood {
    std::string group;               // "Ambient", or "Other" for moods that only exist as tags
    std::string name;                // "City"
    std::vector<std::size_t> tracks; // indices into the tracks (by heading, then by tag)
};
// Moods in note order (headings), then tag-only moods under "Other". Tags that match a mood's
// name (ignoring case) add the track to that mood.
std::vector<MusicMood> musicMoods(const std::vector<MusicTrack>& tracks);

// "spotify" / "youtube" / "" from a link.
std::string musicService(const std::string& url);
// The oEmbed address that gives a link's title ("" for other sites).
std::string musicOEmbedUrl(const std::string& url);
// The "title" from an oEmbed answer.
std::optional<std::string> musicOEmbedTitle(const std::string& json);

// The note with a track added at the end of `track.group` / `track.mood` (headings are created
// when missing; the new item copies the styling of the mood's last item).
std::string musicNoteWithTrack(const std::string& note, const MusicTrack& track);
// The note with `old` (as parsed from this note) replaced by `updated`. A changed group or mood
// moves the track.
std::string musicNoteWithEdit(const std::string& note, const MusicTrack& old, const MusicTrack& updated);
// The note without `track`.
std::string musicNoteWithout(const std::string& note, const MusicTrack& track);

} // namespace dnd
