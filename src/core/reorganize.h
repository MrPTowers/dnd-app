#pragma once

// Vault reorganization planner: decides where notes belong, without touching any file.
//
// Each tag's home folder is learned from where most notes with that tag already live
// (e.g. #npc -> "Sagar/Characters/NPCs"). When that folder has region subfolders, the
// region comes from the note's location/region property or the places it links to.
// Session notes go to "<campaign>/Sessions" by their session group. Notes that can't be
// classified are marked unsure so the user can pick a folder.

#include "core/vault.h"

#include <map>
#include <string>
#include <vector>

namespace dnd {

struct ReorgOptions {
    // Only notes directly or indirectly inside these folders are considered ("" = notes at
    // the vault root only).
    std::vector<std::string> includedFolders;
    // Session group code -> campaign folder ("HP" -> "Sagar/Campaigns/The Halting Problem").
    std::map<std::string, std::string> sessionGroups;
};

struct PlannedMove {
    std::string from;   // note path relative to the vault
    std::string to;     // new path ("" when unsure)
    std::string kind;   // tag or type that decided it ("npc", "session", ...)
    std::string reason; // short explanation for the preview
    bool unsure = false;
};

// Folders that are never reorganized: Templates, .obsidian, attachment folders and the
// app's own "DnD Toolbox" data folders.
bool isProtectedFolder(const std::string& folder);

// The world folder: the top-level folder holding most tagged notes ("Sagar"), or "".
std::string detectWorldFolder(const VaultIndex& vault);

// Home folder for a tag: where at least 75% of its notes live (ignoring notes inside
// `ignoredFolders`, i.e. the folders being reorganized), else a default under the world
// folder for the kinds the app creates (shop, item, monster). "" if unknown.
std::string homeFolderFor(const VaultIndex& vault, const std::string& tag, const std::string& world,
                          const std::vector<std::string>& ignoredFolders = {});

// Region subfolder of `home` that best matches the note's location/region property and the
// notes it links to ("" if none matches). Close spellings count ("Tegenmar" ~ "Tengenmar").
std::string regionFor(const VaultIndex& vault, const VaultNote& note, const std::string& home);

// Plans moves for the notes in the included folders. Notes already in their home folder are
// left out; unclassifiable notes are returned with unsure = true.
std::vector<PlannedMove> planReorganization(const VaultIndex& vault, const ReorgOptions& options);

// Edit distance, for matching region names.
int editDistance(const std::string& a, const std::string& b);

} // namespace dnd
