#include "test_framework.h"

#include "core/config.h"
#include "core/names.h"

#include <algorithm>
#include <cctype>
#include <sstream>

TEST(names_parse_sections_and_continuations) {
    std::istringstream in("# comment\n[Elf]\nmasculine: A, B\n  C\nfeminine: D\nsurname:\n"
                          "[Orc]\nmasculine: E\n");
    const auto tables = dnd::parseNameTables(in);
    CHECK(tables.size() == 2);
    if (tables.size() != 2) return;
    CHECK(tables[0].ancestry == "Elf");
    CHECK(tables[0].masculine.size() == 3);
    CHECK(tables[0].feminine.size() == 1);
    CHECK(tables[0].surnames.empty());
    CHECK(tables[1].masculine.size() == 1);
}

TEST(names_generate_uses_table) {
    dnd::Rng rng(8);
    const dnd::NameTable t{"Test", {"Al"}, {"Bea"}, {"Smith"}, {}, "Test", ""};
    CHECK(dnd::generateName(t, dnd::NameGender::Masculine, rng) == "Al Smith");
    CHECK(dnd::generateName(t, dnd::NameGender::Feminine, rng) == "Bea Smith");
    const dnd::NameTable noSurname{"Test", {"Grok"}, {}, {}, {}, "Test", ""};
    CHECK(dnd::generateName(noSurname, dnd::NameGender::Any, rng) == "Grok");
    CHECK(dnd::generateName(noSurname, dnd::NameGender::Feminine, rng).empty());
    const dnd::NameTable neutral{"Kenku", {}, {}, {}, {"Creaking Door"}, "Kenku", ""};
    CHECK(dnd::generateName(neutral, dnd::NameGender::Masculine, rng) == "Creaking Door");
    CHECK(dnd::generateName(neutral, dnd::NameGender::Any, rng) == "Creaking Door");
}

TEST(names_variants_inherit_from_race) {
    std::istringstream in("[Elf]\nvariants: High, Wood\nmasculine: A\nfeminine: B\nsurname: S\n"
                          "[Elf / Drow]\nmasculine: D\n[Elf / Wood]\nfeminine: W\n[Orc]\nneutral: O\n");
    const auto tables = dnd::parseNameTables(in);
    CHECK(tables.size() == 5);
    if (tables.size() != 5) return;
    CHECK(tables[0].ancestry == "Elf" && tables[0].variant.empty());
    CHECK(tables[1].ancestry == "Elf (High)" && tables[1].masculine[0] == "A");
    CHECK(tables[2].ancestry == "Elf (Wood)" && tables[2].feminine[0] == "W" && tables[2].masculine[0] == "A");
    CHECK(tables[3].ancestry == "Elf (Drow)" && tables[3].masculine[0] == "D" && tables[3].surnames[0] == "S");
    CHECK(tables[4].race == "Orc" && tables[4].neutral[0] == "O");
    CHECK((dnd::nameRaces(tables) == std::vector<std::string>{"Elf", "Orc"}));
    CHECK(dnd::raceTables(tables, "elf").size() == 4);

    dnd::Rng rng(3);
    const dnd::NameTable* drow = dnd::findNameTable(tables, "Elf", "drow", rng);
    CHECK(drow && drow->ancestry == "Elf (Drow)");
    const dnd::NameTable* byName = dnd::findNameTable(tables, "Elf (Wood)", "", rng);
    CHECK(byName && byName->variant == "Wood");
    for (int i = 0; i < 20; ++i) {
        const dnd::NameTable* any = dnd::findNameTable(tables, "Elf", "", rng);
        CHECK(any && any->race == "Elf");
    }
    CHECK(dnd::findNameTable(tables, "Gnome", "", rng) == nullptr);
}

TEST(names_syllable_name_is_capitalized) {
    dnd::Rng rng(9);
    for (int i = 0; i < 100; ++i) {
        const auto name = dnd::generateSyllableName(rng);
        CHECK(name.size() >= 2);
        CHECK(std::isupper(static_cast<unsigned char>(name[0])));
    }
}

TEST(names_bundled_file_loads) {
    const auto tables = dnd::loadNameTables(dnd::assetPath("data/names.txt"));
    CHECK(tables.size() >= 5);
    dnd::Rng rng(1);
    for (const auto& t : tables) {
        CHECK((!t.masculine.empty() && !t.feminine.empty()) || !t.neutral.empty());
        CHECK(!dnd::generateName(t, dnd::NameGender::Any, rng).empty());
    }
    // Every race from the published books (Plane Shift, UA and third-party races are left out).
    const auto races = dnd::nameRaces(tables);
    for (const char* race :
         {"Aarakocra",  "Aasimar",   "Autognome",    "Bugbear",   "Centaur",    "Changeling", "Dhampir",  "Dragonborn",
          "Dwarf",      "Elf",       "Fairy",        "Firbolg",   "Genasi",     "Giff",       "Gith",     "Gnome",
          "Goblin",     "Goliath",   "Grung",        "Hadozee",   "Half-Elf",   "Half-Orc",   "Halfling", "Harengon",
          "Hexblood",   "Hobgoblin", "Human",        "Kalashtar", "Kender",     "Kenku",      "Kobold",   "Leonin",
          "Lizardfolk", "Locathah",  "Loxodon",      "Minotaur",  "Orc",        "Owlin",      "Plasmoid", "Reborn",
          "Satyr",      "Shifter",   "Simic Hybrid", "Tabaxi",    "Thri-kreen", "Tiefling",   "Tortle",   "Triton",
          "Vedalken",   "Verdan",    "Warforged",    "Yuan-ti"})
        CHECK(std::find(races.begin(), races.end(), race) != races.end());
    CHECK(dnd::raceTables(tables, "Elf").size() >= 10);
    CHECK(dnd::raceTables(tables, "Tiefling").size() >= 13);
}
