#pragma once

// Links to notes from maps, in one place: giving them the notes' IDs, following notes that were renamed or moved, and
// changing every link in the vault when the app moves something. The text side is link_text.h.

#include "core/link_text.h"
#include "core/vault.h"
#include "core/world_map_file.h"

#include <map>
#include <string>
#include <vector>

namespace dnd {

// Brings a map's table up to date: the IDs of the notes `names` lead to are added. What it had stays, so that undoing
// a change on the map finds its note too.
void learnNoteIds(const VaultIndex& vault, const std::vector<std::string>& names, const std::string& fromPath,
                  NoteIds& ids);

// A link's target now: another name when its note has an ID and was renamed, or moved while another has its title.
// The same for one that still leads there, and for one that leads nowhere.
std::string freshLinkName(const VaultIndex& vault, const FileLink& link, const std::string& fromPath);

// A map's links to notes, made fresh: the names of notes that were renamed or moved since, and the IDs of all of them.
// `fromPath`: the map's note, or its file. True when a name changed.
bool followNotes(const VaultIndex& vault, WorldMapFile& map, const std::string& fromPath);
bool followNotes(const VaultIndex& vault, MapPlaces& places, const std::string& fromPath);

// What moves: old path -> new path in the vault, of notes, pictures and .worldmap files.
using MovedFiles = std::map<std::string, std::string>;

// Every file whose links change when `moved` moves, by its old path, with its new content. Each link leads to the same
// note or file as before: a title that would lead to another note becomes a path. Links in the text as
// [words](path.md) count too.
struct RelinkedFiles {
    std::map<std::string, std::string> contents;
    int links = 0; // how many were changed
};
// Besides, the session page's pins and the revealed handouts keep their notes.
RelinkedFiles relinkVault(const VaultIndex& vault, const MovedFiles& moved);

} // namespace dnd
