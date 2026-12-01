#pragma once

// Saved dice formulas ("Fireball" -> "8d6"). App-wide macros live in a small file in the
// user config folder; campaign macros in "<campaign>/DnD Toolbox/Dice Macros.md" as a
// markdown table that can be edited in Obsidian.

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct DiceMacro {
    std::string name;
    std::string formula;
    bool operator==(const DiceMacro& o) const { return name == o.name && formula == o.formula; }
};

// One macro per line, "name<TAB>formula".
std::vector<DiceMacro> loadMacroFile(const std::string& path);
bool saveMacroFile(const std::string& path, const std::vector<DiceMacro>& macros);

// Markdown note with a "| Name | Formula |" table.
std::vector<DiceMacro> parseMacroNote(const std::string& text);
std::string macroNoteText(const std::vector<DiceMacro>& macros, const std::string& existingText = "");

} // namespace dnd
