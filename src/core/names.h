#pragma once

#include "core/rng.h"

#include <istream>
#include <string>
#include <vector>

namespace dnd {

enum class NameGender { Any, Masculine, Feminine };

struct NameTable {
    std::string ancestry; // display name: "Elf" or "Elf (Drow)"
    std::vector<std::string> masculine;
    std::vector<std::string> feminine;
    std::vector<std::string> surnames;
    std::vector<std::string> neutral; // names for any gender (races without gendered names)
    std::string race;                 // "Elf"
    std::string variant;              // "Drow", or "" for the race itself
};

// Parses the format used by assets/data/names.txt:
//   [Race]                 a race; "variants: A, B" lists variants that share its names
//   [Race / Variant]       a variant with its own lists (missing categories come from the race)
//   category: a, b, c      masculine, feminine, surname or neutral; may continue on the next lines
// Each race is followed by its variants in the result.
std::vector<NameTable> parseNameTables(std::istream& in);
std::vector<NameTable> loadNameTables(const std::string& path);

// Races in file order, and the tables of one race (the race itself first, then its variants).
std::vector<std::string> nameRaces(const std::vector<NameTable>& tables);
std::vector<const NameTable*> raceTables(const std::vector<NameTable>& tables, const std::string& race);

// Finds a table: `race` + `variant` exactly, or a random table of the race when `variant` is "".
// Falls back to matching `race` against the display name ("Elf (Drow)"). Case-insensitive.
const NameTable* findNameTable(const std::vector<NameTable>& tables, const std::string& race,
                               const std::string& variant, Rng& rng);

// "First Last" (or just "First" if the table has no surnames).
// Falls back to the neutral names when the table has none for the gender; returns an empty
// string if there is nothing to pick from.
std::string generateName(const NameTable& table, NameGender gender, Rng& rng);

// Invented name made from random syllables, capitalized (e.g. "Valdrith").
std::string generateSyllableName(Rng& rng);

} // namespace dnd
