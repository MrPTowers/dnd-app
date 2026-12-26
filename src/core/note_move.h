#pragma once

// Renaming or moving one note, with its own folder ("Port Ash/Port Ash.md", or "Port Ash.md" beside "Port Ash/") when
// it has one, and every link to what moves.

#include "core/reorganize.h"
#include "core/vault.h"

#include <string>
#include <vector>

namespace dnd {

// The folder a note has to itself, "" for none. A campaign's or world's folder, or another with the app's data in it,
// isn't moved this way.
std::string ownFolderOf(const VaultIndex& vault, const VaultNote& note);
// The folder a note is in for the user: a note inside its own folder is where that folder is.
std::string folderAround(const VaultIndex& vault, const VaultNote& note, bool withFolder);

struct NoteMovePlan {
    std::string to;                 // the note's new path
    std::vector<PlannedMove> moves; // it, and everything in its folder
    std::string leaves;             // the folder that goes along, by its old path
    std::string problem;            // why it can't be done, "" when it can
};
// `folder`: where it goes, as folderAround has it.
NoteMovePlan planNoteMove(const VaultIndex& vault, const VaultNote& note, const std::string& name,
                          const std::string& folder, bool withFolder);

// applyReorganization, and the folders it leaves empty are gone.
ReorgResult moveNote(const VaultIndex& vault, const NoteMovePlan& plan, const std::string& backupRoot);

} // namespace dnd
