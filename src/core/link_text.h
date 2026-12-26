#pragma once

// Links to notes and files, in every kind of text that has them: [[links]] in a note and its properties, the
// ```dnd-map, ```dnd-route and ```leaflet blocks, and the map maker's .worldmap files. One function goes through them
// all, to read or to change them. And the permanent ID of a note, which maps keep beside its name, so that a link
// still finds its note when that's renamed or moved.

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace dnd {

class Rng;

// ---- A note's ID ------------------------------------------------------------------------------

inline constexpr const char* kNoteIdKey = "dnd-id"; // its property
// 8 lower-case letters and digits, a letter first, so that it's never read as a number.
std::string newNoteId(Rng& rng);
bool validNoteId(const std::string& id);
// The note with this ID among its properties, in place of one it had; the rest stays as it was, byte for byte.
// Nullopt for a note whose top would be spoiled by it: properties that are never closed, a "---" line that isn't the
// start of properties, a byte order mark or text that isn't UTF-8.
std::optional<std::string> withNoteId(const std::string& text, const std::string& id);

// The IDs of the notes a map links to, by the name it links them with.
using NoteIds = std::map<std::string, std::string>;

// ---- Links ------------------------------------------------------------------------------------

enum class LinkPlace { Text, Property, Map, Route, Leaflet, WorldMap };
enum class LinkKind {
    Note,      // a title or a path, without .md
    File,      // a picture or another file of the vault
    OwnFile,   // a picture a .worldmap file was published as
    NotePath,  // a note as a path with .md: a .worldmap file's own note
    BattleMap, // a campaign's battle map: a path (#264)
    Beside     // a file's name, in the folder of the .worldmap file: the picture it traces over
};
struct FileLink {
    LinkPlace place = LinkPlace::Text;
    LinkKind kind = LinkKind::Note;
    std::string target;
    std::string id = {}; // the note's, when the map knows it
    bool operator==(const FileLink& o) const {
        return place == o.place && kind == o.kind && target == o.target && id == o.id;
    }
};
// Gives a link's new target: the same one to leave it.
using LinkEdit = std::function<std::string(const FileLink&)>;

// The note with its links changed. What isn't changed stays as it was, byte for byte. Links in other code blocks are
// left alone.
std::string editNoteLinks(const std::string& text, const LinkEdit& edit);
// The same of a .worldmap file; damaged ones come back as they are.
std::string editWorldMapLinks(const std::string& bytes, const LinkEdit& edit);

// Links written as [words](Folder/Note.md) or ![](picture.png), from the vault's top or from the note's folder, after
// the files in `moved` (old path -> new path) have moved, the note itself from `oldPath` to `newPath`. `changes` counts
// the changed ones.
std::string moveMarkdownLinks(const std::string& text, const std::string& oldPath, const std::string& newPath,
                              const std::map<std::string, std::string>& moved, int* changes = nullptr);

// The links of a note's blocks (dnd-map, dnd-route, leaflet), in order; for [[links]] there's parseWikiLinks.
std::vector<FileLink> noteBlockLinks(const std::string& text);
// All links of a .worldmap file. Its first line is enough.
std::vector<FileLink> worldMapLinks(const std::string& bytes);

} // namespace dnd
