#pragma once

// "Routes" (#549): a note that links to every route and map note of the vault. Those name their stops and places
// without linking to them, so in Obsidian's graph they're a group of their own, apart from the lore.

#include <string>

namespace dnd {

class VaultIndex;

inline constexpr const char* kRoutesNoteTag = "dnd-toolbox/routes";

// Its path: found by its tag, so it can be renamed or moved. "" when there's none.
std::string findRoutesNote(const VaultIndex& vault);

// The note from `existing`, with its two lists of links brought up to date and everything else kept. `existing` empty:
// a new one. "" when there's nothing to list and nothing to update.
std::string routesNoteText(const std::string& existing, const VaultIndex& vault, const std::string& path);

} // namespace dnd
