#pragma once

// Giving a world's notes their permanent IDs (link_text.h), and remembering on this computer where each was last seen:
// that tells which of two notes with one ID is the copy, and what a renamed note was called before.

#include "core/link_text.h"
#include "core/vault.h"
#include "core/worlds.h"

#include <atomic>
#include <map>
#include <string>
#include <vector>

namespace dnd {

class Rng;

// What a world keeps about itself, in "<world>/DnD Toolbox/World.json". Settings of a newer version are kept.
struct WorldSettings {
    bool noteIds = false; // its notes have IDs, and new ones get theirs
    std::string other;    // the rest of the file, as JSON
};
std::string worldSettingsPath(const std::string& world);
WorldSettings parseWorldSettings(const std::string& json);
std::string serializeWorldSettings(const WorldSettings& settings);

// Whether this note of the vault has an ID when its world's notes do: inside the world, campaigns too, but for
// templates and the app's own data.
bool noteTakesId(const std::string& path, const WorldScope& scope);

// Where a note was last seen, and the paths it had before (without .md), the latest last.
struct KnownNote {
    std::string path;
    std::vector<std::string> former;
};
using KnownNotes = std::map<std::string, KnownNote>; // by ID
// Learns from the vault as it is now. True when something changed. An ID never seen before that several notes have
// isn't learned: the user says whose it is (sharedNoteIds).
bool learnKnownNotes(const VaultIndex& vault, KnownNotes& known);
// Those IDs, with the notes that have them.
std::map<std::string, std::vector<std::string>> sharedNoteIds(const VaultIndex& vault, const KnownNotes& known);
// The note that a link meant by the name it had before; nullptr when none or several had it.
const VaultNote* formerlyCalled(const VaultIndex& vault, const KnownNotes& known, const std::string& target);
// What this computer keeps of one vault, as JSON.
struct NoteIdMemory {
    KnownNotes known;
    std::vector<std::string> later; // worlds whose notes the user put off
};
std::string noteIdMemoryFile(const std::string& vaultRoot); // its name in the user's config folder
NoteIdMemory parseNoteIdMemory(const std::string& json);
std::string serializeNoteIdMemory(const NoteIdMemory& memory);

struct NoteIdPlan {
    std::vector<std::string> give;   // notes without an ID, and copies that have another note's
    std::vector<std::string> cannot; // whose top would be spoiled by one: left alone
};
NoteIdPlan planNoteIds(const VaultIndex& vault, const WorldScope& scope, const KnownNotes& known);

// The files a renamed note's links are still wrong in, with their text put right: links by a name it had before, and
// map blocks that know its ID, and world maps likewise. By path in the vault.
std::map<std::string, std::string> renamedLinks(const VaultIndex& vault, const KnownNotes& known);

struct NoteIdWork { // shared with the thread that does it
    std::atomic<int> done{0};
    std::atomic<bool> stop{false};
};
struct NoteIdResult {
    int given = 0;
    std::vector<std::string> skipped; // written to meanwhile, or not writable: they're next another time
    std::string error;                // nothing was changed any more after it
};
// Writes the IDs. Each note is copied to `backupFolder` (absolute) first. `taken`: the vault's IDs.
NoteIdResult giveNoteIds(const std::string& vaultRoot, const std::vector<std::string>& paths,
                         const std::vector<std::string>& taken, const std::string& backupFolder, Rng& rng,
                         NoteIdWork& work);

} // namespace dnd
