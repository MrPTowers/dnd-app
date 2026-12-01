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
    const dnd::NameTable t{"Test", {"Al"}, {"Bea"}, {"Smith"}};
    CHECK(dnd::generateName(t, dnd::NameGender::Masculine, rng) == "Al Smith");
    CHECK(dnd::generateName(t, dnd::NameGender::Feminine, rng) == "Bea Smith");
    const dnd::NameTable noSurname{"Test", {"Grok"}, {}, {}};
    CHECK(dnd::generateName(noSurname, dnd::NameGender::Any, rng) == "Grok");
    CHECK(dnd::generateName(noSurname, dnd::NameGender::Feminine, rng).empty());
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
    for (const auto& t : tables) CHECK(!t.masculine.empty() && !t.feminine.empty());
}
