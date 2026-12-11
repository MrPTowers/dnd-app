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

std::vector<MarkdownHeading> markdownHeadings(const std::string& markdown) {
    std::vector<MarkdownHeading> out;
    std::string fence;
    std::size_t start = 0;
    while (start <= markdown.size()) {
        std::size_t end = markdown.find('\n', start);
        if (end == std::string::npos) end = markdown.size();
        std::string line = markdown.substr(start, end - start);
        start = end + 1;
        const auto first = line.find_first_not_of(" \t");
        const auto last = line.find_last_not_of(" \t\r");
        const std::string t = first == std::string::npos ? "" : line.substr(first, last - first + 1);
        if (!fence.empty()) {
            if (t.rfind(fence, 0) == 0) fence.clear();
            continue;
        }
        if (t.rfind("```", 0) == 0 || t.rfind("~~~", 0) == 0) {
            fence = t.substr(0, 3);
            continue;
        }
        const auto hashes = t.find_first_not_of('#');
        if (hashes == 0 || hashes == std::string::npos || hashes > 6 || t[hashes] != ' ') continue;
        std::string text = t.substr(hashes + 1), plain;
        // [[target|alias]] -> alias, [[target]] -> target, [text](url) -> text; drop emphasis marks.
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text.compare(i, 2, "[[") == 0) {
                const auto close = text.find("]]", i);
                if (close != std::string::npos) {
                    std::string link = text.substr(i + 2, close - i - 2);
                    const auto bar = link.find('|');
                    plain += bar == std::string::npos ? link.substr(0, link.find('#')) : link.substr(bar + 1);
                    i = close + 1;
                    continue;
                }
            }
            if (text[i] == '[') {
                const auto mid = text.find("](", i);
                const auto close = mid == std::string::npos ? mid : text.find(')', mid);
                if (close != std::string::npos) {
                    plain += text.substr(i + 1, mid - i - 1);
                    i = close;
                    continue;
                }
            }
            if (text[i] == '*' || text[i] == '_' || text[i] == '`' || text[i] == '=') continue;
            plain += text[i];
        }
        const auto a = plain.find_first_not_of(' '), b = plain.find_last_not_of(' ');
        if (a == std::string::npos) continue;
        out.push_back({static_cast<int>(hashes), plain.substr(a, b - a + 1)});
    }
    return out;
}

} // namespace dnd
