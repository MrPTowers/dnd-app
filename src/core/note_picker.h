#pragma once

// Picking a note to link to, and making the one that isn't there yet: which notes are offered, in which order, and what
// a new note of a type starts with.

#include "core/folder_layout.h"
#include "core/vault.h"
#include "core/worlds.h"

#include <set>
#include <string>
#include <vector>

namespace dnd {

struct NotePick {
    enum class Group { Fits, Placed, Other, OtherWorld };
    Group group = Group::Other;
    int type = 0; // which of the wanted types, in Fits
    std::string path, title;
    bool sameList(const NotePick& o) const { return group == o.group && type == o.type; }
    std::string where; // its folder, when another note has the same title or it's in another world
};
// Every note but templates and the app's own: those of the wanted types first (layoutTypes), type by type, then the
// ones of them in `placed`, the rest of the world, and other worlds.
std::vector<NotePick> notePicks(const VaultIndex& vault, const WorldScope& scope, const std::vector<std::string>& types,
                                const std::set<std::string>& placed = {});
// Which of them a search shows, in the order to list them: in each group, titles that start with it come before those
// that contain it.
std::vector<std::size_t> searchPicks(const std::vector<NotePick>& picks, const std::string& query);

// The vault's template for a type, nullptr when it has none.
const VaultNote* templateOfType(const VaultIndex& vault, const std::string& type);
// The text of a new note: from the vault's template, or else the app's. What it's in (`at`: its town, region, nation or
// landmass) goes in its properties.
std::string newNoteText(const VaultIndex& vault, FolderLayout& layout, const std::string& type,
                        const std::string& title, const std::string& date, const VaultNote* at = nullptr);
// The same for a note made from any text.
std::string putNoteIn(const VaultIndex& vault, FolderLayout& layout, const std::string& type, const std::string& text,
                      const VaultNote* at);
// How links name a note that's about to be made at this path.
std::string newLinkName(const VaultIndex& vault, const std::string& path);
// The types a note of this type can be in: a building is in a settlement.
std::vector<std::string> typesAround(const std::string& type);

} // namespace dnd
