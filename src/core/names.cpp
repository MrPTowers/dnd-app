#include "core/names.h"

#include <array>
#include <cctype>
#include <fstream>
#include <sstream>

namespace dnd {

namespace {
std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void appendCsv(std::vector<std::string>& out, const std::string& csv) {
    std::stringstream ss(csv);
    std::string item;
    while (std::getline(ss, item, ',')) {
        item = trim(item);
        if (!item.empty()) out.push_back(item);
    }
}

template <typename T>
const T& pick(const std::vector<T>& v, Rng& rng) {
    return v[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(v.size()) - 1))];
}
} // namespace

std::vector<NameTable> parseNameTables(std::istream& in) {
    std::vector<NameTable> tables;
    std::vector<std::string>* current = nullptr; // category receiving continuation lines
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            tables.push_back({trim(line.substr(1, line.size() - 2)), {}, {}, {}});
            current = nullptr;
            continue;
        }
        if (tables.empty()) continue;
        NameTable& t = tables.back();
        const auto colon = line.find(':');
        if (colon != std::string::npos) {
            const std::string category = lower(trim(line.substr(0, colon)));
            if (category == "masculine")
                current = &t.masculine;
            else if (category == "feminine")
                current = &t.feminine;
            else if (category == "surname" || category == "surnames")
                current = &t.surnames;
            else
                current = nullptr;
            line = line.substr(colon + 1);
        }
        if (current) appendCsv(*current, line);
    }
    return tables;
}

std::vector<NameTable> loadNameTables(const std::string& path) {
    std::ifstream in(path);
    if (!in) return {};
    return parseNameTables(in);
}

std::string generateName(const NameTable& table, NameGender gender, Rng& rng) {
    const std::vector<std::string>* firstNames = nullptr;
    switch (gender) {
    case NameGender::Masculine: firstNames = &table.masculine; break;
    case NameGender::Feminine: firstNames = &table.feminine; break;
    case NameGender::Any: {
        const bool pickMasc = table.feminine.empty() || (!table.masculine.empty() && rng.uniform(0, 1) == 0);
        firstNames = pickMasc ? &table.masculine : &table.feminine;
        break;
    }
    }
    if (firstNames->empty()) return "";
    std::string name = pick(*firstNames, rng);
    if (!table.surnames.empty()) name += " " + pick(table.surnames, rng);
    return name;
}

std::string generateSyllableName(Rng& rng) {
    static const std::vector<std::string> onsets = {"b",  "br", "c",  "d", "dr", "f", "g", "gr", "h",
                                                    "k",  "kh", "l",  "m", "n",  "p", "r", "s",  "sh",
                                                    "st", "t",  "th", "v", "vr", "w", "z", ""};
    static const std::vector<std::string> vowels = {"a", "e", "i", "o", "u", "ae", "ai", "ei", "ia", "y", "ou"};
    static const std::vector<std::string> codas = {"", "", "", "n", "r", "l", "th", "s", "x", "nd", "rn", "ld", "k"};
    const int syllables = rng.uniform(2, 3);
    std::string name;
    for (int i = 0; i < syllables; ++i) {
        name += pick(onsets, rng);
        name += pick(vowels, rng);
        if (i == syllables - 1 || rng.uniform(0, 2) == 0) name += pick(codas, rng);
    }
    name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    return name;
}

} // namespace dnd
