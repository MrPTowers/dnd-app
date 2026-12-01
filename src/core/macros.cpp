#include "core/macros.h"

#include "core/note.h"
#include "core/storage.h"
#include "core/text.h"

#include <sstream>

namespace dnd {

namespace {
std::vector<std::string> cells(const std::string& line) {
    std::vector<std::string> out;
    std::string t = trim(line);
    if (t.empty() || t.front() != '|') return out;
    t.erase(0, 1);
    if (!t.empty() && t.back() == '|') t.pop_back();
    std::string cell;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
            cell += '|';
            ++i;
        } else if (t[i] == '|') {
            out.push_back(trim(cell));
            cell.clear();
        } else {
            cell += t[i];
        }
    }
    out.push_back(trim(cell));
    return out;
}

std::string escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '|') out += '\\';
        out += c;
    }
    return out;
}
} // namespace

std::vector<DiceMacro> loadMacroFile(const std::string& path) {
    std::vector<DiceMacro> macros;
    const auto text = readFile(path);
    if (!text) return macros;
    std::istringstream in(*text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto tab = line.find('\t');
        if (tab == std::string::npos) continue;
        DiceMacro m{trim(line.substr(0, tab)), trim(line.substr(tab + 1))};
        if (!m.name.empty() && !m.formula.empty()) macros.push_back(m);
    }
    return macros;
}

bool saveMacroFile(const std::string& path, const std::vector<DiceMacro>& macros) {
    std::string text;
    for (const auto& m : macros) text += m.name + "\t" + m.formula + "\n";
    return writeFileAtomic(path, text);
}

std::vector<DiceMacro> parseMacroNote(const std::string& text) {
    std::vector<DiceMacro> macros;
    std::istringstream in(Note::parse(text).body);
    std::string line;
    bool inTable = false;
    while (std::getline(in, line)) {
        const auto c = cells(line);
        if (c.empty()) {
            inTable = false;
            continue;
        }
        if (!inTable) {
            inTable = c.size() >= 2 && equalsIgnoreCase(c[0], "Name") && equalsIgnoreCase(c[1], "Formula");
            continue;
        }
        if (c[0].rfind("---", 0) == 0 || c[0].rfind(":--", 0) == 0) continue;
        if (c.size() >= 2 && !c[0].empty() && !c[1].empty()) macros.push_back({c[0], c[1]});
    }
    return macros;
}

std::string macroNoteText(const std::vector<DiceMacro>& macros, const std::string& existingText) {
    Note note = Note::parse(existingText.empty() ? "" : existingText);
    note.set(kNoteTypeKey, "dice-macros");
    note.set(kNoteVersionKey, kNoteFormatVersion);
    std::string body =
        "# Dice macros\n\nRoll these from the DnD Toolbox dice page. Formulas use the Dice Roller syntax.\n\n"
        "| Name | Formula |\n| --- | --- |\n";
    for (const auto& m : macros) body += "| " + escape(m.name) + " | " + escape(m.formula) + " |\n";
    note.body = body;
    return note.serialize();
}

} // namespace dnd
