#pragma once

// The vault's music note (e.g. Music.md): tracks listed under headings, each a numbered item
// "Name: description" with its Spotify / YouTube link on a sub-bullet and optional extra moods on
// another ("- tags: tavern, night"). Top headings (# Ambient) group the moods (###### City);
// tracks right under a top heading form a mood named after it.

#include <map>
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

// What clicking a track copies (#473): the music bot's command, a space and the link ("/play https://..."), or the
// link alone when no command is set.
std::string musicCopyText(const std::string& botCommand, const std::string& url);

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

// Per-vault play counts and pins for the Music page's "Frequently used" section. Keyed by the
// track names from the Music note; renamed or removed tracks drop out automatically.
struct MusicUsage {
    std::map<std::string, int> plays;
    std::vector<std::string> pinned;
    std::string lastMood; // "Group / Mood" last opened on the Music page (#474)

    bool isPinned(const std::string& name) const;
    int playCount(const std::string& name) const;
    void recordPlay(const std::string& name);
    bool togglePin(const std::string& name); // true if now pinned, false if unpinned
    void forget(const std::string& name);    // out of Frequently used: unpinned, plays back to 0 (#370)
};

// Reads and writes one vault's entry inside a JSON map of vault path -> usage.
MusicUsage parseMusicUsage(const std::string& json, const std::string& vaultKey);
std::string serializeMusicUsage(const std::string& existingJson, const std::string& vaultKey, const MusicUsage& usage);

// Indices into `tracks` for the "Frequently used" section: pinned tracks first (in pin order),
// then the most played unpinned tracks (highest count first, note order on ties), capped at
// `maxCount` total unless more than `maxCount` tracks are pinned.
// Search (#474): tracks whose name, description, mood or tags hold every word of `query` (any case), best first: name
// starts with the query, then the name holds it, then the rest; note order within each. Empty query: none.
std::vector<std::size_t> searchMusicTracks(const std::vector<MusicTrack>& tracks, const std::string& query);
// Music cues (#475). The mood to offer in combat: with `boss`, the first mood named like "Boss"; else the first battle
// mood (its group or name holds battle, combat or fight) that isn't a boss mood. -1 when the note has none.
int combatMusicMood(const std::vector<MusicMood>& moods, bool boss);
// What a scene's music field names: a track (by name) or else a mood (by name, which covers tags). -1 = not found.
struct MusicCue {
    int track = -1, mood = -1;
};
MusicCue findMusicCue(const std::vector<MusicTrack>& tracks, const std::vector<MusicMood>& moods,
                      const std::string& text);

// A mood's key for MusicUsage::lastMood ("Group / Mood", or the mood alone).
std::string musicMoodKey(const MusicMood& mood);

std::vector<std::size_t> frequentMusicTracks(const std::vector<MusicTrack>& tracks, const MusicUsage& usage,
                                             std::size_t maxCount = 8);

} // namespace dnd
