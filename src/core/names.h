#pragma once

#include "core/rng.h"

#include <istream>
#include <string>
#include <vector>

namespace dnd {

enum class NameGender { Any, Masculine, Feminine };

struct NameTable {
    std::string ancestry;
    std::vector<std::string> masculine;
    std::vector<std::string> feminine;
    std::vector<std::string> surnames;
};

// Parses the "[Ancestry]\ncategory: a, b, c" format used by assets/data/names.txt.
std::vector<NameTable> parseNameTables(std::istream& in);
std::vector<NameTable> loadNameTables(const std::string& path);

// "First Last" (or just "First" if the table has no surnames).
// Returns an empty string if the table has no first names for the gender.
std::string generateName(const NameTable& table, NameGender gender, Rng& rng);

// Invented name made from random syllables, capitalized (e.g. "Valdrith").
std::string generateSyllableName(Rng& rng);

} // namespace dnd
