#pragma once

// Player-safe handouts from vault notes: DM-only parts (Obsidian %% comments %%, inline or across
// lines) are removed, links become plain text and embeds are dropped.

#include <string>

namespace dnd {

// The note's body for players: no frontmatter, no %% comments %%, [[Note|alias]] -> "alias",
// [[Note#Part]] -> "Note", no ![[embeds]], no leading "# <title>" line, at most one blank line in a row.
std::string playerSafeText(const std::string& markdown, const std::string& title = "");

// True if the note has DM-only parts.
bool hasDmComments(const std::string& markdown);

} // namespace dnd
