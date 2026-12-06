#include "core/npc.h"

#include "core/text.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace dnd {

static const char* npcFieldKey(NpcField field);

namespace {

struct FieldInfo {
    const char* label;
    const char* key;
};

constexpr std::array<FieldInfo, kNpcFieldCount> kFields = {{{"Name", "name"},
                                                            {"Ancestry", "ancestry"},
                                                            {"Gender", "gender"},
                                                            {"Occupation", "occupation"},
                                                            {"Appearance", "appearance"},
                                                            {"Personality", "trait"},
                                                            {"Motivation", "motivation"},
                                                            {"Mannerism", "mannerism"},
                                                            {"Voice", "voice"},
                                                            {"Quirk", "quirk"}}};

// "Blacksmith | Commoner" -> {"Blacksmith", "Commoner"}.
std::pair<std::string, std::string> splitStatblock(const std::string& entry) {
    const auto bar = entry.find('|');
    if (bar == std::string::npos) return {trim(entry), ""};
    return {trim(entry.substr(0, bar)), trim(entry.substr(bar + 1))};
}

const std::string& pick(const std::vector<std::string>& list, Rng& rng) {
    static const std::string empty;
    if (list.empty()) return empty;
    return list[static_cast<std::size_t>(rng.uniform(0, static_cast<int>(list.size()) - 1))];
}

std::string keyForHeading(const std::string& heading) {
    std::string h = toLower(trim(heading));
    if (h == "personality" || h == "personality trait" || h == "personality traits" || h == "traits") return "trait";
    for (const auto& f : kFields)
        if (h == f.key || h == toLower(f.label) || h == std::string(f.key) + "s") return f.key;
    return h;
}

const NameTable* tableFor(const std::vector<NameTable>& names, const std::string& ancestry) {
    for (const auto& t : names)
        if (equalsIgnoreCase(t.ancestry, ancestry)) return &t;
    return nullptr;
}

} // namespace

const char* npcFieldLabel(NpcField field) { return kFields[static_cast<std::size_t>(field)].label; }
const char* npcFieldKey(NpcField field) { return kFields[static_cast<std::size_t>(field)].key; }

void NpcTables::merge(const NpcTables& other) {
    for (const auto& [key, entries] : other.lists) {
        auto& list = lists[key];
        for (const auto& e : entries)
            if (std::find(list.begin(), list.end(), e) == list.end()) list.push_back(e);
    }
}

NpcTables parseNpcTables(std::istream& in) {
    NpcTables tables;
    std::string line, section;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = keyForHeading(t.substr(1, t.size() - 2));
            continue;
        }
        if (!section.empty()) tables.lists[section].push_back(t);
    }
    return tables;
}

NpcTables loadNpcTables(const std::string& path) {
    std::ifstream in(path);
    if (!in) return {};
    return parseNpcTables(in);
}

NpcTables parseNpcNote(const std::string& markdown) {
    NpcTables tables;
    std::istringstream in(markdown);
    std::string line, section;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.rfind('#', 0) == 0) {
            const auto start = t.find_first_not_of('#');
            section = start == std::string::npos ? "" : keyForHeading(t.substr(start));
            continue;
        }
        if (section.empty() || section == "name" || section == "ancestry" || section == "gender") continue;
        if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0) {
            std::string entry = trim(t.substr(2));
            if (entry.rfind("[ ] ", 0) == 0 || entry.rfind("[x] ", 0) == 0) entry = trim(entry.substr(4));
            if (!entry.empty()) tables.lists[section].push_back(entry);
        }
    }
    return tables;
}

std::string npcNoteTemplate() {
    std::string text = "---\ntags:\n  - dnd-toolbox/npc-tables\n---\n# NPC Tables\n\n"
                       "Entries here are added to DnD Toolbox's NPC generator. One bullet per entry; occupations can "
                       "name a stat block after \" | \" (e.g. \"Lighthouse keeper | Commoner\").\n";
    for (std::size_t i = 3; i < kNpcFieldCount; ++i) text += std::string("\n## ") + kFields[i].label + "\n\n";
    return text;
}

void rerollNpcField(Npc& npc, NpcField field, const NpcTables& tables, const std::vector<NameTable>& names,
                    const NpcOptions& options, Rng& rng) {
    auto listFor = [&tables](const char* key) -> const std::vector<std::string>& {
        static const std::vector<std::string> empty;
        const auto it = tables.lists.find(key);
        return it == tables.lists.end() ? empty : it->second;
    };
    switch (field) {
    case NpcField::Ancestry: {
        if (names.empty()) {
            npc.get(field) = options.ancestry;
            break;
        }
        // Any ancestry: a random race first, so races with many variants aren't favoured.
        const std::string race = options.ancestry.empty() ? pick(nameRaces(names), rng) : options.ancestry;
        const NameTable* table = findNameTable(names, race, options.ancestry.empty() ? "" : options.variant, rng);
        npc.get(field) = table ? table->ancestry : race;
        break;
    }
    case NpcField::Gender: {
        const NameGender g = options.gender != NameGender::Any ? options.gender
                             : rng.uniform(0, 1) == 0          ? NameGender::Masculine
                                                               : NameGender::Feminine;
        npc.get(field) = g == NameGender::Masculine ? "Male" : "Female";
        break;
    }
    case NpcField::Name: {
        const NameTable* table = tableFor(names, npc.get(NpcField::Ancestry));
        const NameGender g = npc.get(NpcField::Gender) == "Male" ? NameGender::Masculine : NameGender::Feminine;
        std::string name = table ? generateName(*table, g, rng) : "";
        npc.get(field) = name.empty() ? generateSyllableName(rng) : name;
        break;
    }
    case NpcField::Occupation: {
        const auto [occupation, statblock] = splitStatblock(pick(listFor("occupation"), rng));
        npc.get(field) = occupation;
        npc.statblock = statblock.empty() ? "Commoner" : statblock;
        break;
    }
    default: npc.get(field) = pick(listFor(npcFieldKey(field)), rng); break;
    }
}

Npc generateNpc(const NpcTables& tables, const std::vector<NameTable>& names, const NpcOptions& options, Rng& rng,
                const Npc* previous, const std::array<bool, kNpcFieldCount>& locked) {
    Npc npc;
    // Ancestry and gender first: the name depends on them.
    static constexpr NpcField order[] = {
        NpcField::Ancestry, NpcField::Gender,     NpcField::Name,      NpcField::Occupation, NpcField::Appearance,
        NpcField::Trait,    NpcField::Motivation, NpcField::Mannerism, NpcField::Voice,      NpcField::Quirk};
    for (NpcField f : order) {
        const auto i = static_cast<std::size_t>(f);
        if (previous && locked[i]) {
            npc.fields[i] = previous->fields[i];
            if (f == NpcField::Occupation) npc.statblock = previous->statblock;
            continue;
        }
        rerollNpcField(npc, f, tables, names, options, rng);
    }
    return npc;
}

std::vector<std::string> npcSummaryLines(const Npc& npc) {
    std::vector<std::string> lines;
    for (std::size_t i = 1; i < kNpcFieldCount; ++i)
        if (!npc.fields[i].empty()) lines.push_back(std::string("- **") + kFields[i].label + ":** " + npc.fields[i]);
    if (!npc.statblock.empty()) lines.push_back("- **Stat block:** " + npc.statblock);
    return lines;
}

} // namespace dnd
