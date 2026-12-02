#include "core/names.h"

#include <algorithm>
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
    struct Section {
        NameTable table;
        std::vector<std::string> variants; // "variants:" line (races only)
    };
    std::vector<Section> sections;
    std::vector<std::string>* current = nullptr; // category receiving continuation lines
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            Section section;
            const std::string name = trim(line.substr(1, line.size() - 2));
            const auto slash = name.find('/');
            section.table.race = trim(name.substr(0, slash));
            if (slash != std::string::npos) section.table.variant = trim(name.substr(slash + 1));
            sections.push_back(std::move(section));
            current = nullptr;
            continue;
        }
        if (sections.empty()) continue;
        Section& sec = sections.back();
        NameTable& t = sec.table;
        const auto colon = line.find(':');
        if (colon != std::string::npos) {
            const std::string category = lower(trim(line.substr(0, colon)));
            if (category == "masculine")
                current = &t.masculine;
            else if (category == "feminine")
                current = &t.feminine;
            else if (category == "surname" || category == "surnames")
                current = &t.surnames;
            else if (category == "neutral" || category == "any")
                current = &t.neutral;
            else if (category == "variants" && t.variant.empty())
                current = &sec.variants;
            else
                current = nullptr;
            line = line.substr(colon + 1);
        }
        if (current) appendCsv(*current, line);
    }

    // Races in order, each followed by its variants ("variants:" order, then other variant sections).
    auto same = [](const std::string& a, const std::string& b) { return lower(a) == lower(b); };
    std::vector<NameTable> tables;
    for (const Section& race : sections) {
        if (!race.table.variant.empty()) continue;
        NameTable base = race.table;
        base.ancestry = base.race;
        tables.push_back(base);
        std::vector<NameTable> variants;
        for (const auto& v : race.variants) {
            NameTable t = base;
            t.variant = v;
            variants.push_back(std::move(t));
        }
        for (const Section& sec : sections) {
            if (sec.table.variant.empty() || !same(sec.table.race, base.race)) continue;
            auto it = std::find_if(variants.begin(), variants.end(),
                                   [&](const NameTable& t) { return same(t.variant, sec.table.variant); });
            if (it == variants.end()) it = variants.insert(variants.end(), base);
            NameTable t = sec.table;
            t.race = base.race;
            if (t.masculine.empty()) t.masculine = base.masculine;
            if (t.feminine.empty()) t.feminine = base.feminine;
            if (t.surnames.empty()) t.surnames = base.surnames;
            if (t.neutral.empty()) t.neutral = base.neutral;
            *it = std::move(t);
        }
        for (auto& t : variants) {
            t.ancestry = base.race + " (" + t.variant + ")";
            tables.push_back(std::move(t));
        }
    }
    return tables;
}

std::vector<std::string> nameRaces(const std::vector<NameTable>& tables) {
    std::vector<std::string> races;
    for (const auto& t : tables)
        if (t.variant.empty()) races.push_back(t.race);
    return races;
}

std::vector<const NameTable*> raceTables(const std::vector<NameTable>& tables, const std::string& race) {
    std::vector<const NameTable*> out;
    for (const auto& t : tables)
        if (lower(t.race) == lower(race)) out.push_back(&t);
    return out;
}

const NameTable* findNameTable(const std::vector<NameTable>& tables, const std::string& race,
                               const std::string& variant, Rng& rng) {
    const auto ofRace = raceTables(tables, race);
    if (!ofRace.empty()) {
        if (variant.empty())
            return ofRace[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(ofRace.size()) - 1))];
        for (const NameTable* t : ofRace)
            if (lower(t->variant) == lower(variant)) return t;
    }
    for (const auto& t : tables)
        if (lower(t.ancestry) == lower(race)) return &t;
    return nullptr;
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
        std::vector<const std::vector<std::string>*> lists;
        for (const auto* l : {&table.masculine, &table.feminine, &table.neutral})
            if (!l->empty()) lists.push_back(l);
        if (lists.empty()) return "";
        firstNames = lists[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(lists.size()) - 1))];
        break;
    }
    }
    if (firstNames->empty()) firstNames = &table.neutral;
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
