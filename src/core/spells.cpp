#include "core/spells.h"

#include <algorithm>
#include <cctype>
#include <fstream>

namespace dnd {

namespace {
std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

bool equalsIgnoreCase(const std::string& a, const std::string& b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
               return std::tolower(x) == std::tolower(y);
           });
}
} // namespace

std::optional<SpellList> loadSpellList(const std::string& path) {
    std::ifstream in(path);
    if (!in) return std::nullopt;
    SpellList spells;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (!line.empty()) spells.push_back(line);
    }
    return spells;
}

bool saveSpellList(const std::string& path, const SpellList& spells) {
    std::ofstream out(path);
    if (!out) return false;
    for (const auto& spell : spells) out << spell << '\n';
    return static_cast<bool>(out);
}

SpellList pickSpells(const SpellList& spells, int count, Rng& rng) {
    SpellList picked = spells;
    std::shuffle(picked.begin(), picked.end(), rng.engine());
    const auto n = static_cast<std::size_t>(std::max(0, count));
    if (picked.size() > n) picked.resize(n);
    return picked;
}

bool addSpell(SpellList& spells, const std::string& name) {
    const std::string clean = trim(name);
    if (clean.empty()) return false;
    for (const auto& existing : spells)
        if (equalsIgnoreCase(existing, clean)) return false;
    spells.push_back(clean);
    return true;
}

} // namespace dnd
