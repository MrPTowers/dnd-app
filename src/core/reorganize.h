#pragma once

// Vault reorganization planner: decides where notes belong, without touching any file.
//
// Each tag's home folder is learned from where most notes with that tag already live
// (e.g. #npc -> "Sagar/Characters/NPCs"). When that folder has region subfolders, the
// region comes from the note's location/region property or the places it links to.
// Session notes go to "<campaign>/Sessions" by their session group. Notes that can't be
// classified are marked unsure so the user can pick a folder.

#include "core/vault.h"
#include "core/worlds.h"

#include <map>
#include <string>
#include <vector>

namespace dnd {

struct ReorgOptions {
    // Only notes directly or indirectly inside these folders are considered. Notes at the
    // vault root itself are DM tools and never move.
    std::vector<std::string> includedFolders;
    // Session group code -> campaign folder ("HP" -> "Sagar/Campaigns/The Halting Problem").
    std::map<std::string, std::string> sessionGroups;
    // Campaign folders. Everything else in the world folder is shared by all campaigns, so
    // shared notes never move into a campaign (sessions and PCs of that campaign excepted).
    std::vector<std::string> campaignFolders;
    // With several worlds (#528): the one being tidied. Notes of the others stay where they are.
    WorldScope scope;
};

struct PlannedMove {
    std::string from;   // note path relative to the vault
    std::string to;     // new path ("" when unsure)
    std::string kind;   // tag or type that decided it ("npc", "session", ...)
    std::string reason; // short explanation for the preview
    bool unsure = false;
    std::string scope; // where it lands: "world", a campaign's name, or "" (outside the world)
};

// Campaign folder containing `path` ("" if none).
std::string campaignFolderOf(const std::string& path, const std::vector<std::string>& campaignFolders);

// Folders that are never reorganized: Templates, .obsidian, attachment folders and the
// app's own "DnD Toolbox" data folders.
bool isProtectedFolder(const std::string& folder);

// The world folder: the top-level folder holding most tagged notes ("Sagar"), or "".
std::string detectWorldFolder(const VaultIndex& vault);

// Home folder for a tag: where at least 75% of its notes live (ignoring notes inside
// `ignoredFolders`, i.e. the folders being reorganized), else a default under the world
// folder for the kinds the app creates (shop, item, monster). "" if unknown. Notes of other worlds than
// `scope`'s don't count.
std::string homeFolderFor(const VaultIndex& vault, const std::string& tag, const std::string& world,
                          const std::vector<std::string>& ignoredFolders = {}, const WorldScope& scope = {});

// Region subfolder of `home` that best matches the note's location/region property and the
// notes it links to ("" if none matches). Close spellings count ("Tegenmar" ~ "Tengenmar").
std::string regionFor(const VaultIndex& vault, const VaultNote& note, const std::string& home);

// Plans moves for the notes in the included folders. Notes already in their home folder are
// left out; unclassifiable notes are returned with unsure = true.
std::vector<PlannedMove> planReorganization(const VaultIndex& vault, const ReorgOptions& options);

// Edit distance, for matching region names.
int editDistance(const std::string& a, const std::string& b);

// ---- Applying a plan ---------------------------------------------------------------------------

// Rewrites links in `text` (a note that was at `oldNotePath` and is now at `newNotePath`)
// after the moves in `moved` (old path -> new path, vault-relative):
//  - [[Folder/Note]] / ![[Folder/Note]] path-style wikilinks to moved notes get the new path
//    (plain [[Note]] links still resolve by name and are left alone);
//  - markdown links to .md files (vault-relative or relative to the note) are recomputed,
//    including relative links inside a moved note itself.
// Returns the new text; `changes` counts rewritten links.
std::string rewriteLinks(const std::string& text, const std::string& oldNotePath, const std::string& newNotePath,
                         const std::map<std::string, std::string>& moved, int* changes = nullptr);

struct ReorgResult {
    int moved = 0;
    int linksRewritten = 0;
    int attachmentsMoved = 0;
    std::vector<std::string> errors;
    std::string logDir; // backup + move log folder ("" if nothing was done)
};

// True if Obsidian is running (moving files under it can make it duplicate or lose notes).
bool isObsidianRunning();

// Moves the approved notes (and attachments that sit next to a moved note and are used only
// by moved notes), rewrites links everywhere, and keeps a backup of every file it changes or
// moves plus a move log in a new folder under `backupRoot`, so the whole thing can be undone.
ReorgResult applyReorganization(const VaultIndex& vault, const std::vector<PlannedMove>& moves,
                                const std::string& backupRoot);

// Reverts a reorganization from its log folder: moves files back and restores the backed-up
// originals. Files changed since are reported and left alone.
ReorgResult undoReorganization(const std::string& vaultRoot, const std::string& logDir);

// Reorganizations that can be undone (log folders under `backupRoot`), newest first.
std::vector<std::string> listReorganizations(const std::string& backupRoot);
// Number of files a logged reorganization moved.
int reorganizationSize(const std::string& logDir);

} // namespace dnd
