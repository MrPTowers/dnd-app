#pragma once

// Whispers (#391): a small private text chat between the DM and each player character. The campaign keeps them
// ("Whispers.json"); each line also goes, hidden in %% comments %%, under "### Whispers" in that day's session note.

#include <string>
#include <vector>

namespace dnd {

struct Whisper {
    std::string character; // the thread: the player character's name
    bool fromDm = false;   // the DM wrote it (else the player)
    std::string text;
    long long timeMs = 0; // wall clock, ms since 1970
    bool read = false;    // seen by the other side
    bool inNote = false;  // written to a session note already
    bool operator==(const Whisper& o) const;
};

struct Whispers {
    std::vector<Whisper> list; // oldest first
    bool operator==(const Whispers& o) const { return list == o.list; }
};

constexpr std::size_t kWhisperMaxText = 500;
constexpr std::size_t kWhisperMaxCount = 2000; // the oldest go first

std::string whispersToJson(const Whispers& w);
Whispers whispersFromJson(const std::string& json);

// Adds a whisper (text trimmed and cut to kWhisperMaxText). False when the text is empty.
bool addWhisper(Whispers& w, const std::string& character, bool fromDm, const std::string& text, long long timeMs);
// Marks the other side's whispers in a thread as read: the DM read the player's (`byDm`), or the reverse. True when
// one changed.
bool markWhispersRead(Whispers& w, const std::string& character, bool byDm);
// Unread whispers: from players for the DM ("" = all threads), or from the DM for a player.
int unreadWhispers(const Whispers& w, const std::string& character, bool forDm);

// For a player's page: [{"fromDm":true,"text":"...","time":1733900000000,"read":false}] of their thread.
std::string whisperThreadJson(const Whispers& w, const std::string& character);

// A player's whisper action: {"op":"whisper","text":"..."} or {"op":"whisperRead"}. `summary` stays empty: whispers
// are private, never in the party feed.
bool isWhisperAction(const std::string& body);
// True when it changed something; `refusal` gets why not.
bool applyWhisperAction(Whispers& w, const std::string& character, const std::string& body, long long timeMs,
                        std::string* refusal = nullptr);

// The session note line, hidden from shared copies: "%% 21:04 Leif to the DM: Can I sneak away? %%".
std::string whisperNoteLine(const Whisper& w, int utcOffsetMinutes);
// Adds lines at the end of the note's "### Whispers" block under "## DnD Toolbox", creating them as needed.
std::string addWhisperLines(const std::string& noteText, const std::vector<std::string>& lines);

} // namespace dnd
