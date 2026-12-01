#include "core/spells.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <system_error>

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

std::vector<std::string> listSpellListNames(const std::string& dir) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == ".txt")
            names.push_back(entry.path().stem().string());
    }
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        std::string la = a, lb = b;
        for (char& c : la) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : lb) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return la < lb;
    });
    return names;
}

bool isValidListName(const std::string& name) {
    if (name.empty() || name.size() > 64 || trim(name) != name || name == "." || name == "..") return false;
    for (unsigned char c : name)
        if (c < 32 || std::string("/\\:*?\"<>|").find(static_cast<char>(c)) != std::string::npos) return false;
    return true;
}

std::string spellListPath(const std::string& dir, const std::string& name) { return dir + "/" + name + ".txt"; }

} // namespace dnd
