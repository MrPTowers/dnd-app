#pragma once

// Markdown table rows, as Obsidian writes them: "| a | b |" with "\|" for a pipe inside a cell.

#include <string>
#include <vector>

namespace dnd {

// The cells of a row, trimmed: "| a | b |" -> {"a", "b"} (the outer pipes are optional at the end).
// requireLeadingPipe: a line that doesn't start with '|' has no cells; otherwise "a | b" is a row too.
// With it, a row whose last cell is empty and has no closing pipe drops that cell ("|" -> {}).
std::vector<std::string> tableRowCells(const std::string& line, bool requireLeadingPipe = true);
// A separator row's cells ("---", ":--:"): every cell made only of '-', ':' and spaces, none empty.
bool isTableSeparator(const std::vector<std::string>& cells);
// Text for one cell: pipes escaped, line breaks as spaces.
std::string escapeTableCell(const std::string& text);

} // namespace dnd
