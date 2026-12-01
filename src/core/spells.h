#pragma once

#include "core/rng.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

using SpellList = std::vector<std::string>;

// One spell per line; blank lines are skipped and whitespace is trimmed.
// Returns std::nullopt if the file can't be opened.
std::optional<SpellList> loadSpellList(const std::string& path);
bool saveSpellList(const std::string& path, const SpellList& spells);

// Picks min(count, spells.size()) distinct spells in random order.
SpellList pickSpells(const SpellList& spells, int count, Rng& rng);

// Adds a spell if it's non-empty and not already present (case-insensitive).
// Returns true if it was added.
bool addSpell(SpellList& spells, const std::string& name);

// ---- Spell list files (one .txt file per character, inside a directory) ---------------

// Names (file names without ".txt") of the lists in dir, sorted case-insensitively.
std::vector<std::string> listSpellListNames(const std::string& dir);

// A list name is usable as a file name: non-empty, at most 64 characters, no path
// separators or characters that are invalid on Windows.
bool isValidListName(const std::string& name);

std::string spellListPath(const std::string& dir, const std::string& name);

} // namespace dnd
