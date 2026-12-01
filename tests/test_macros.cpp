#include "test_framework.h"

#include "core/macros.h"

#include <cstdio>

TEST(macros_file_round_trip) {
    const std::string path = "test_macros.txt";
    const std::vector<dnd::DiceMacro> macros = {{"Fireball", "8d6"}, {"Sneak attack (L5)", "3d6"}, {"Stats", "4d6kh3"}};
    CHECK(dnd::saveMacroFile(path, macros));
    CHECK(dnd::loadMacroFile(path) == macros);
    CHECK(dnd::loadMacroFile("missing.txt").empty());
    std::remove(path.c_str());
}

TEST(macros_note_round_trip) {
    const std::vector<dnd::DiceMacro> macros = {{"Fireball", "8d6"}, {"Pipe | test", "1d4"}};
    const std::string text = dnd::macroNoteText(macros);
    CHECK(text.find("| Fireball | 8d6 |") != std::string::npos);
    CHECK(dnd::parseMacroNote(text) == macros);
    // Hand-edited in Obsidian: extra columns and rows still parse.
    const auto edited =
        dnd::parseMacroNote("# M\n\n| Name | Formula | Notes |\n|:--|:--|--|\n| Smite | 2d8 | radiant |\n");
    CHECK(edited.size() == 1 && edited[0].formula == "2d8");
}
