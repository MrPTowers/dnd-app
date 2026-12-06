#include "core/markdown_table.h"

#include "core/text.h"

namespace dnd {

std::vector<std::string> tableRowCells(const std::string& line, bool requireLeadingPipe) {
    std::vector<std::string> cells;
    std::string t = trim(line);
    if (!t.empty() && t.front() == '|')
        t.erase(0, 1);
    else if (requireLeadingPipe)
        return cells;
    std::string cell;
    bool endedWithPipe = false;
    for (std::size_t i = 0; i < t.size(); ++i) {
        endedWithPipe = false;
        if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
            cell += '|';
            ++i;
        } else if (t[i] == '|') {
            cells.push_back(trim(cell));
            cell.clear();
            endedWithPipe = true;
        } else {
            cell += t[i];
        }
    }
    if (!endedWithPipe && !(requireLeadingPipe && trim(cell).empty())) cells.push_back(trim(cell));
    return cells;
}

bool isTableSeparator(const std::vector<std::string>& cells) {
    if (cells.empty()) return false;
    for (const auto& c : cells)
        if (c.empty() || c.find_first_not_of("-: ") != std::string::npos) return false;
    return true;
}

std::string escapeTableCell(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '|') out += '\\';
        out += c == '\n' ? ' ' : c;
    }
    return out;
}

} // namespace dnd
