#include "core/campaign.h"
#include "core/markdown_table.h"

#include "core/character.h"
#include "core/note.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>
#include <system_error>

namespace dnd {

int levelFromClassLine(const std::string& classLine) {
    int total = 0;
    for (std::size_t open = classLine.find('('); open != std::string::npos; open = classLine.find('(', open + 1)) {
        std::size_t i = open + 1;
        while (i < classLine.size() && classLine[i] == ' ') ++i;
        int value = 0, digits = 0;
        while (i < classLine.size() && std::isdigit(static_cast<unsigned char>(classLine[i])) && digits < 3) {
            value = value * 10 + (classLine[i] - '0');
            ++i;
            ++digits;
        }
        while (i < classLine.size() && classLine[i] == ' ') ++i;
        if (digits > 0 && i < classLine.size() && classLine[i] == ')') total += value;
    }
    return std::min(total, 20);
}

namespace fs = std::filesystem;

namespace {

constexpr const char* kDataFolder = "DnD Toolbox";

std::string join(const std::string& a, const std::string& b) { return (fs::u8path(a) / fs::u8path(b)).u8string(); }

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string line;
    std::istringstream in(text);
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

bool skipDirectory(const fs::path& p) {
    const std::string name = p.filename().u8string();
    return name.empty() || name[0] == '.' || name == kDataFolder;
}

// Markdown table cells: "| a | b \| c |" -> {"a", "b | c"}.
int toInt(const std::string& text, int fallback) {
    std::string t = trim(text);
    if (!t.empty() && t[0] == '+') t.erase(0, 1);
    try {
        std::size_t used = 0;
        const int v = std::stoi(t, &used);
        return used == t.size() ? v : fallback;
    } catch (...) {
        return fallback;
    }
}

std::string signedText(int v) { return (v >= 0 ? "+" : "") + std::to_string(v); }

std::uint32_t parseConditions(const std::string& text) {
    std::uint32_t bits = 0;
    std::istringstream in(text);
    std::string part;
    while (std::getline(in, part, ',')) {
        part = trim(part);
        for (std::size_t i = 0; i < kConditionNames.size(); ++i)
            if (equalsIgnoreCase(part, kConditionNames[i])) bits |= 1u << i;
    }
    return bits;
}

std::string conditionsText(const Combatant& c) {
    std::string out;
    for (std::size_t i = 0; i < kConditionNames.size(); ++i)
        if (c.hasCondition(i)) out += (out.empty() ? "" : ", ") + std::string(kConditionNames[i]);
    return out;
}

void stampNoteType(Note& note, const char* type, const char* tag) {
    note.set(kNoteTypeKey, type);
    note.set(kNoteVersionKey, kNoteFormatVersion);
    std::vector<std::string> tags = note.getList("tags");
    if (std::find(tags.begin(), tags.end(), tag) == tags.end()) {
        tags.emplace_back(tag);
        note.setList("tags", tags);
    }
}

std::vector<fs::path> markdownFiles(const fs::path& dir) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec))
        if (entry.is_regular_file(ec) && entry.path().extension() == ".md") files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    return files;
}

SaveResult saveNote(const std::string& path, const std::string& text, FileStamp& stamp, bool overwrite,
                    std::string* error) {
    if (overwrite) {
        if (!writeFileAtomic(path, text, error)) return SaveResult::Error;
        stamp = fileStamp(path);
        return SaveResult::Saved;
    }
    return saveIfUnchanged(path, text, stamp, &stamp, error);
}

} // namespace

// ---- Vault helpers --------------------------------------------------------------------------

bool isObsidianVault(const std::string& path) {
    std::error_code ec;
    return !path.empty() && fs::is_directory(fs::u8path(path) / ".obsidian", ec);
}

std::string windowsPathToWsl(const std::string& path) {
    if (path.size() < 3 || !std::isalpha(static_cast<unsigned char>(path[0])) || path[1] != ':' ||
        (path[2] != '\\' && path[2] != '/'))
        return path;
    std::string out = "/mnt/";
    out += static_cast<char>(std::tolower(static_cast<unsigned char>(path[0])));
    for (std::size_t i = 2; i < path.size(); ++i) out += path[i] == '\\' ? '/' : path[i];
    return out;
}

std::vector<std::string> parseObsidianConfig(const std::string& text) {
    std::vector<std::string> vaults;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.contains("vaults") || !j["vaults"].is_object()) return vaults;
    for (const auto& [id, vault] : j["vaults"].items())
        if (vault.is_object() && vault.contains("path") && vault["path"].is_string())
            vaults.push_back(vault["path"].get<std::string>());
    return vaults;
}

std::vector<std::string> detectObsidianVaults() {
    std::vector<std::string> configs;
#if defined(_WIN32)
    if (const char* appData = std::getenv("APPDATA"))
        configs.push_back(std::string(appData) + "\\obsidian\\obsidian.json");
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        configs.push_back(std::string(xdg) + "/obsidian/obsidian.json");
    if (const char* home = std::getenv("HOME")) {
        configs.push_back(std::string(home) + "/.config/obsidian/obsidian.json");
        configs.push_back(std::string(home) + "/Library/Application Support/obsidian/obsidian.json");
    }
    // Under WSL, Obsidian usually runs on the Windows side.
    std::error_code ec;
    for (const auto& user : fs::directory_iterator("/mnt/c/Users", ec))
        configs.push_back((user.path() / "AppData/Roaming/obsidian/obsidian.json").u8string());
#endif
    std::vector<std::string> vaults;
    for (const std::string& config : configs) {
        const auto text = readFile(config);
        if (!text) continue;
        for (std::string path : parseObsidianConfig(*text)) {
#if !defined(_WIN32)
            path = windowsPathToWsl(path);
#endif
            std::error_code ec;
            if (fs::is_directory(fs::u8path(path), ec) && std::find(vaults.begin(), vaults.end(), path) == vaults.end())
                vaults.push_back(path);
        }
    }
    return vaults;
}

std::vector<std::string> findCampaignFolders(const std::string& vaultRoot, std::vector<std::string>* campaignsFolders) {
    if (campaignsFolders) campaignsFolders->clear();
    std::set<std::string> found;
    std::error_code ec;
    const fs::path root = fs::u8path(vaultRoot);
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        if (!it->is_directory(ec)) continue;
        if (skipDirectory(it->path())) {
            it.disable_recursion_pending();
            continue;
        }
        const fs::path rel = it->path().lexically_relative(root); // no file system calls (#463)
        if (campaignsFolders && it->path().filename() == "Campaigns")
            campaignsFolders->push_back(rel.generic_u8string());
        if (it->path().parent_path().filename() == "Campaigns") found.insert(rel.generic_u8string());
        if (fs::exists(it->path() / kDataFolder / "Campaign.md", ec)) found.insert(rel.generic_u8string());
    }
    return {found.begin(), found.end()};
}

namespace {
std::function<std::vector<VaultNoteRef>()>& pcNoteSource() {
    static std::function<std::vector<VaultNoteRef>()> source;
    return source;
}
} // namespace

void setPcNoteSource(std::function<std::vector<VaultNoteRef>()> source) { pcNoteSource() = std::move(source); }

std::vector<VaultNoteRef> findNotesWithTag(const std::string& vaultRoot, const std::string& tag) {
    std::vector<VaultNoteRef> notes;
    std::error_code ec;
    const fs::path root = fs::u8path(vaultRoot);
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; it != end; it.increment(ec)) {
        if (ec) break;
        if (it->is_directory(ec)) {
            if (skipDirectory(it->path())) it.disable_recursion_pending();
            continue;
        }
        if (it->path().extension() != ".md") continue;
        const auto text = readFile(it->path().u8string());
        if (!text || text->rfind("---", 0) != 0) continue;
        const auto tags = Note::parse(*text).tags();
        if (std::find(tags.begin(), tags.end(), tag) == tags.end()) continue;
        notes.push_back({it->path().stem().u8string(), fs::relative(it->path(), root, ec).generic_u8string()});
    }
    std::sort(notes.begin(), notes.end(),
              [](const VaultNoteRef& a, const VaultNoteRef& b) { return a.title < b.title; });
    return notes;
}

std::string safeNoteName(const std::string& name) {
    std::string out;
    for (char c : trim(name)) {
        if (std::string("/\\:*?\"<>|#^[]").find(c) != std::string::npos || static_cast<unsigned char>(c) < 32) continue;
        out += c;
    }
    while (!out.empty() && (out.front() == '.' || out.front() == ' ')) out.erase(0, 1);
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    if (out.size() > 100) out.resize(100);
    return out.empty() ? "Untitled" : out;
}

std::string wikilinkTarget(const std::string& text) {
    std::string t = trim(text);
    if (t.size() >= 4 && t.rfind("[[", 0) == 0 && t.compare(t.size() - 2, 2, "]]") == 0) {
        t = t.substr(2, t.size() - 4);
        const auto bar = t.find('|');
        if (bar != std::string::npos) t = t.substr(0, bar);
        const auto hash = t.find('#');
        if (hash != std::string::npos) t = t.substr(0, hash);
    }
    return trim(t);
}

// ---- Note formats ---------------------------------------------------------------------------

namespace {
std::string intList(const std::array<int, 9>& values) {
    int last = 8;
    while (last >= 0 && values[static_cast<std::size_t>(last)] == 0) --last;
    std::string out;
    for (int i = 0; i <= last; ++i) out += (i ? ", " : "") + std::to_string(values[static_cast<std::size_t>(i)]);
    return out;
}

std::array<int, 9> parseIntList(const std::string& text) {
    std::array<int, 9> out{};
    std::size_t i = 0, start = 0;
    while (i < 9 && start <= text.size()) {
        const auto comma = text.find(',', start);
        const std::string part = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        if (!trim(part).empty() || comma != std::string::npos) out[i++] = std::max(0, toInt(trim(part), 0));
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

// "Rage: 2/3 long" (remaining / max, rest) <-> Resource.
std::string resourceText(const PartyMember::Resource& r) {
    return r.name + ": " + std::to_string(std::max(0, r.max - r.used)) + "/" + std::to_string(r.max) +
           (r.shortRest ? " short" : " long");
}

int leadingNumber(const std::string& text, int fallback) {
    const std::string t = trim(text);
    std::size_t end = 0;
    while (end < t.size() && std::isdigit(static_cast<unsigned char>(t[end]))) ++end;
    return end == 0 ? fallback : std::atoi(t.substr(0, end).c_str());
}

std::optional<PartyMember::Resource> parseResource(std::string text) {
    text = trim(text);
    if (text.size() >= 2 && (text.front() == '"' || text.front() == '\'') && text.back() == text.front())
        text = text.substr(1, text.size() - 2);
    const auto colon = text.rfind(':');
    if (colon == std::string::npos) return std::nullopt;
    PartyMember::Resource r;
    r.name = trim(text.substr(0, colon));
    const std::string rest = trim(text.substr(colon + 1));
    const auto slash = rest.find('/');
    if (r.name.empty() || slash == std::string::npos) return std::nullopt;
    const int remaining = leadingNumber(rest.substr(0, slash), 0);
    r.max = std::max(1, leadingNumber(rest.substr(slash + 1), 1));
    r.used = std::clamp(r.max - remaining, 0, r.max);
    r.shortRest = containsIgnoreCase(rest, "short");
    return r;
}
} // namespace

bool PartyMember::hasSpellSlots() const {
    return pactSlots > 0 || std::any_of(slotsMax.begin(), slotsMax.end(), [](int v) { return v > 0; });
}

void PartyMember::shortRest() {
    pactUsed = 0;
    for (auto& r : resources)
        if (r.shortRest) r.used = 0;
}

void PartyMember::longRest() {
    slotsUsed.fill(0);
    pactUsed = 0;
    for (auto& r : resources) r.used = 0;
}

StandardSlots standardSlots(const std::string& className, int level, int edition) {
    static constexpr std::array<std::array<int, 9>, 20> full = {
        {{2, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 0, 0, 0, 0, 0, 0, 0}, {4, 2, 0, 0, 0, 0, 0, 0, 0},
         {4, 3, 0, 0, 0, 0, 0, 0, 0}, {4, 3, 2, 0, 0, 0, 0, 0, 0}, {4, 3, 3, 0, 0, 0, 0, 0, 0},
         {4, 3, 3, 1, 0, 0, 0, 0, 0}, {4, 3, 3, 2, 0, 0, 0, 0, 0}, {4, 3, 3, 3, 1, 0, 0, 0, 0},
         {4, 3, 3, 3, 2, 0, 0, 0, 0}, {4, 3, 3, 3, 2, 1, 0, 0, 0}, {4, 3, 3, 3, 2, 1, 0, 0, 0},
         {4, 3, 3, 3, 2, 1, 1, 0, 0}, {4, 3, 3, 3, 2, 1, 1, 0, 0}, {4, 3, 3, 3, 2, 1, 1, 1, 0},
         {4, 3, 3, 3, 2, 1, 1, 1, 0}, {4, 3, 3, 3, 2, 1, 1, 1, 1}, {4, 3, 3, 3, 3, 1, 1, 1, 1},
         {4, 3, 3, 3, 3, 2, 1, 1, 1}, {4, 3, 3, 3, 3, 2, 2, 1, 1}}};
    StandardSlots out;
    level = std::clamp(level, 1, 20);
    const std::string c = toLower(className);
    auto has = [&c](const char* word) { return c.find(word) != std::string::npos; };
    int casterLevel = 0;
    if (has("warlock")) {
        out.pactSlots = level == 1 ? 1 : level <= 10 ? 2 : level <= 16 ? 3 : 4;
        out.pactLevel = std::min(5, (level + 1) / 2);
        return out;
    }
    if (has("bard") || has("cleric") || has("druid") || has("sorcerer") || has("wizard"))
        casterLevel = level;
    else if (has("artificer"))
        casterLevel = (level + 1) / 2;
    else if (has("paladin") || has("ranger"))
        casterLevel = edition == 2014 && level == 1 ? 0 : (level + 1) / 2;
    else if (has("eldritch knight") || has("arcane trickster"))
        casterLevel = level < 3 ? 0 : (level + 2) / 3;
    if (casterLevel > 0) out.slots = full[static_cast<std::size_t>(casterLevel - 1)];
    return out;
}

std::string partyMemberNoteText(const PartyMember& m, const std::string& existingText) {
    Note note = existingText.empty() ? Note::parse("# " + m.name +
                                                   "\n\nParty member managed by DnD Toolbox. Edit the properties above "
                                                   "here or in the app.\n")
                                     : Note::parse(existingText);
    stampNoteType(note, "party-member", "dnd-toolbox/party");
    note.set("player", m.player);
    note.set("class", m.className);
    note.set("level", m.level);
    note.set("ac", m.armorClass);
    note.set("max-hp", m.maxHp);
    note.set("initiative", m.initiativeModifier);
    note.set("passive-perception", m.passivePerception);
    if (m.pcNote.empty())
        note.remove("pc-note");
    else
        note.set("pc-note", "[[" + m.pcNote + "]]");
    // Spellcasting and resources: only written when used, so plain members stay tidy.
    auto setOrRemove = [&note](const char* key, const std::string& value) {
        if (value.empty())
            note.remove(key);
        else
            note.set(key, value);
    };
    setOrRemove("spell-slots", intList(m.slotsMax));
    setOrRemove("spell-slots-used", m.hasSpellSlots() ? intList(m.slotsUsed) : "");
    setOrRemove("pact-slots", m.pactSlots > 0 ? std::to_string(m.pactSlots) : "");
    setOrRemove("pact-level", m.pactSlots > 0 ? std::to_string(m.pactLevel) : "");
    setOrRemove("pact-used", m.pactSlots > 0 ? std::to_string(m.pactUsed) : "");
    std::vector<std::string> resources;
    resources.reserve(m.resources.size());
    for (const auto& r : m.resources) resources.push_back(resourceText(r));
    if (resources.empty())
        note.remove("resources");
    else
        note.setList("resources", resources);
    setOrRemove("spell-list", m.spellList);
    return note.serialize();
}

PartyMember parsePartyMemberNote(const std::string& text, const std::string& name) {
    Note note = Note::parse(text);
    migrateNote(note);
    PartyMember m;
    m.name = name;
    m.player = note.get("player", "");
    m.className = note.get("class", "");
    m.level = std::clamp(note.getInt("level", 1), 1, 30);
    m.armorClass = note.getInt("ac", 10);
    m.maxHp = std::max(1, note.getInt("max-hp", 10));
    m.initiativeModifier = note.getInt("initiative", 0);
    m.passivePerception = note.getInt("passive-perception", 10);
    m.pcNote = wikilinkTarget(note.get("pc-note", ""));
    m.slotsMax = parseIntList(note.get("spell-slots", ""));
    m.slotsUsed = parseIntList(note.get("spell-slots-used", ""));
    for (std::size_t i = 0; i < 9; ++i) m.slotsUsed[i] = std::min(m.slotsUsed[i], m.slotsMax[i]);
    m.pactSlots = std::max(0, note.getInt("pact-slots", 0));
    m.pactLevel = std::clamp(note.getInt("pact-level", 1), 1, 5);
    m.pactUsed = std::clamp(note.getInt("pact-used", 0), 0, m.pactSlots);
    for (const auto& item : note.getList("resources"))
        if (auto r = parseResource(item)) m.resources.push_back(*r);
    m.spellList = note.get("spell-list", "");
    return m;
}

std::string encounterNoteText(const SavedEncounter& e, const std::string& existingText) {
    Note note = existingText.empty() ? Note::parse("") : Note::parse(existingText);
    stampNoteType(note, "encounter", "dnd-toolbox/encounter");
    note.set("status", e.status);
    note.set("round", e.round);
    note.set("turn", e.activeIndex >= 0 ? e.activeIndex + 1 : 0);
    if (e.map.empty())
        note.remove("map");
    else
        note.set("map", e.map);

    std::string body = "# " + e.name + "\n\n";
    body += "| Name | Type | Init mod | Initiative | HP | Max HP | AC | Conditions | XP | Monster |\n";
    body += "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n";
    for (const Combatant& c : e.combatants) {
        body += "| " + escapeTableCell(c.name) + " | " +
                (c.isPlayer ? "PC"
                 : c.isLair ? "Lair"
                            : "NPC") +
                " | " + signedText(c.initiativeModifier) + " | " + std::to_string(c.initiative) + " | " +
                std::to_string(c.hp) + " | " + std::to_string(c.maxHp) + " | " + std::to_string(c.armorClass) + " | " +
                escapeTableCell(conditionsText(c)) + " | " + (c.xp > 0 ? std::to_string(c.xp) : "") + " | " +
                escapeTableCell(c.monster) + " |\n";
    }
    if (!e.notes.empty()) body += "\n" + e.notes;
    if (body.back() != '\n') body += '\n';
    note.body = body;
    return note.serialize();
}

SavedEncounter parseEncounterNote(const std::string& text, const std::string& name) {
    Note note = Note::parse(text);
    migrateNote(note);
    SavedEncounter e;
    e.name = name;
    e.status = note.get("status", "planned");
    e.round = std::max(0, note.getInt("round", 0));
    e.activeIndex = note.getInt("turn", 0) - 1;
    e.map = note.get("map", "");

    const std::vector<std::string> lines = splitLines(note.body);
    std::size_t i = 0;
    // Find the header row ("| Name | ...") and remember each column's position.
    std::vector<std::string> header;
    for (; i < lines.size(); ++i) {
        header = tableRowCells(lines[i]);
        if (!header.empty() && equalsIgnoreCase(header[0], "Name")) break;
    }
    auto column = [&](const char* label) {
        for (std::size_t c = 0; c < header.size(); ++c)
            if (equalsIgnoreCase(header[c], label)) return static_cast<int>(c);
        return -1;
    };
    const int cType = column("Type"), cMod = column("Init mod"), cInit = column("Initiative"), cHp = column("HP"),
              cMax = column("Max HP"), cAc = column("AC"), cCond = column("Conditions"), cXp = column("XP"),
              cMonster = column("Monster");
    std::size_t tableEnd = i;
    if (i < lines.size()) {
        int nextId = 1;
        for (tableEnd = i + 1; tableEnd < lines.size(); ++tableEnd) {
            const auto cells = tableRowCells(lines[tableEnd]);
            if (cells.empty()) break;
            if (cells[0].rfind("---", 0) == 0 || cells[0].rfind(":--", 0) == 0) continue; // separator row
            auto cell = [&](int c) {
                return c >= 0 && c < static_cast<int>(cells.size()) ? cells[static_cast<std::size_t>(c)] : "";
            };
            Combatant cb;
            cb.id = nextId++;
            cb.name = wikilinkTarget(cells[0]);
            cb.isPlayer = equalsIgnoreCase(cell(cType), "PC");
            cb.initiativeModifier = toInt(cell(cMod), 0);
            cb.initiative = toInt(cell(cInit), 0);
            cb.maxHp = std::max(1, toInt(cell(cMax), toInt(cell(cHp), 1)));
            cb.hp = std::clamp(toInt(cell(cHp), cb.maxHp), 0, cb.maxHp);
            cb.armorClass = toInt(cell(cAc), 10);
            cb.conditions = parseConditions(cell(cCond));
            cb.isLair = equalsIgnoreCase(cell(cType), "Lair");
            cb.xp = std::max(0, toInt(cell(cXp), 0));
            cb.monster = cell(cMonster);
            if (!cb.name.empty()) e.combatants.push_back(cb);
        }
    }
    // Everything after the table is the user's notes.
    std::string notes;
    for (std::size_t k = tableEnd; k < lines.size(); ++k) notes += lines[k] + "\n";
    const auto first = notes.find_first_not_of('\n');
    e.notes = first == std::string::npos ? "" : notes.substr(first);
    if (e.activeIndex >= static_cast<int>(e.combatants.size())) e.activeIndex = -1;
    return e;
}

// ---- Campaign ---------------------------------------------------------------------------------

std::optional<Campaign> Campaign::open(const std::string& vaultRoot, const std::string& folder, bool create,
                                       std::string* error) {
    std::error_code ec;
    const fs::path dir = fs::u8path(vaultRoot) / fs::u8path(folder);
    if (folder.empty() || !fs::is_directory(dir, ec)) {
        if (error) *error = "folder not found: " + dir.u8string();
        return std::nullopt;
    }
    Campaign c;
    c.vaultRoot_ = vaultRoot;
    c.folder_ = folder;
    const std::string marker = join(c.dataDir(), "Campaign.md");
    if (create && !fs::exists(fs::u8path(marker), ec)) {
        Note note = Note::parse("# " + c.name() +
                                " - DnD Toolbox\n\nThis folder holds DnD Toolbox data for the campaign: "
                                "party members, saved encounters and the loot log. Everything here "
                                "is ordinary markdown and can be edited in Obsidian.\n");
        stampNoteType(note, "campaign", "dnd-toolbox/campaign");
        note.set("campaign", c.name());
        if (!writeFileAtomic(marker, note.serialize(), error)) return std::nullopt;
    }
    return c;
}

std::string Campaign::name() const { return fs::u8path(folder_).filename().u8string(); }

std::string Campaign::dataDir() const { return join(join(vaultRoot_, folder_), kDataFolder); }

std::string Campaign::sessionGroup() const {
    const auto text = readFile(join(dataDir(), "Campaign.md"));
    return text ? Note::parse(*text).get("session-group", "") : "";
}

std::string Campaign::property(const std::string& key) const {
    const auto text = readFile(join(dataDir(), "Campaign.md"));
    return text ? Note::parse(*text).get(key, "") : "";
}

bool Campaign::setProperty(const std::string& key, const std::string& value, std::string* error) const {
    const std::string path = join(dataDir(), "Campaign.md");
    Note note = Note::parse(readFile(path).value_or(""));
    if (value.empty())
        note.remove(key);
    else
        note.set(key, value);
    return writeFileAtomic(path, note.serialize(), error);
}

bool Campaign::setSessionGroup(const std::string& group, std::string* error) const {
    const std::string path = join(dataDir(), "Campaign.md");
    Note note = Note::parse(readFile(path).value_or(""));
    if (group.empty())
        note.remove("session-group");
    else
        note.set("session-group", group);
    return writeFileAtomic(path, note.serialize(), error);
}

namespace {
// Moves every file under `from` to the same place under `to`, then removes the emptied folders.
int moveTree(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    if (!fs::is_directory(from, ec)) return 0;
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(from, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec))
        if (it->is_regular_file(ec)) files.push_back(it->path());
    int moved = 0;
    for (const fs::path& file : files) {
        fs::path target = to / fs::relative(file, from, ec);
        if (fs::exists(target, ec)) {
            if (readFile(target.u8string()) == readFile(file.u8string())) {
                fs::remove(file, ec); // the same copy is there already
                continue;
            }
            const fs::path stem = target.parent_path() / target.stem();
            for (int n = 2; fs::exists(target, ec); ++n)
                target = fs::path(stem.u8string() + " (" + std::to_string(n) + ")" + file.extension().u8string());
        }
        fs::create_directories(target.parent_path(), ec);
        fs::rename(file, target, ec);
        if (ec) { // across drives: copy, then remove
            ec.clear();
            fs::copy_file(file, target, ec);
            if (!ec) fs::remove(file, ec);
        }
        if (!ec) ++moved;
    }
    // Emptied folders, deepest first.
    std::vector<fs::path> dirs{from};
    for (auto it = fs::recursive_directory_iterator(from, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec))
        if (it->is_directory(ec)) dirs.push_back(it->path());
    std::sort(dirs.begin(), dirs.end(),
              [](const fs::path& a, const fs::path& b) { return a.native().size() > b.native().size(); });
    for (const auto& d : dirs)
        if (fs::is_empty(d, ec)) fs::remove(d, ec);
    return moved;
}
} // namespace

int moveBackupsOutOfGraph(const std::string& vaultRoot) {
    if (vaultRoot.empty()) return 0;
    const fs::path root = fs::u8path(vaultRoot);
    const fs::path backups = root / kVaultBackupFolder;
    int moved = moveTree(root / "DnD Toolbox Backups", backups);
    // Campaign archives: any "DnD Toolbox/Archive" folder (dot folders skipped).
    std::vector<fs::path> archives;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        const std::string name = it->path().filename().u8string();
        if (!name.empty() && name[0] == '.') {
            it.disable_recursion_pending();
            continue;
        }
        if (name == "Archive" && it->path().parent_path().filename() == kDataFolder) archives.push_back(it->path());
    }
    for (const auto& a : archives) {
        const fs::path campaign = fs::relative(a.parent_path().parent_path(), root, ec);
        moved += moveTree(a, backups / campaign / "Archive");
    }
    return moved;
}

// Old campaigns kept party members as notes in "Party/"; they become characters and the notes
// move to "Archive/Party/" (kept, not deleted).
void Campaign::migratePartyNotes() const {
    const fs::path partyDir = fs::u8path(join(dataDir(), "Party"));
    for (const fs::path& file : markdownFiles(partyDir)) {
        const auto text = readFile(file.u8string());
        if (!text) continue;
        const PartyMember m = parsePartyMemberNote(*text, file.stem().u8string());
        const std::string target = join(join(dataDir(), "Characters"), safeNoteName(m.name) + ".json");
        std::error_code ec;
        if (!fs::exists(fs::u8path(target), ec) &&
            !writeFileAtomic(target, characterToJson(characterFromPartyMember(m))))
            continue; // try again next time
        const fs::path archive =
            fs::u8path(vaultRoot_) / kVaultBackupFolder / fs::u8path(folder_) / "Archive" / "Party";
        fs::create_directories(archive, ec);
        fs::rename(file, archive / file.filename(), ec);
    }
    std::error_code ec;
    if (fs::is_empty(partyDir, ec)) fs::remove(partyDir, ec);
}

std::vector<Character> Campaign::loadCharacters() const {
    migratePartyNotes();
    std::vector<Character> out;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(fs::u8path(join(dataDir(), "Characters")), ec))
        if (entry.is_regular_file(ec) && entry.path().extension() == ".json") files.push_back(entry.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        const auto text = readFile(file.u8string());
        if (!text) continue;
        auto c = characterFromJson(*text);
        if (!c) continue;
        if (c->name.empty()) c->name = file.stem().u8string();
        c->file = file.u8string();
        out.push_back(std::move(*c));
    }
    return out;
}

std::vector<PartyMember> Campaign::loadParty() const {
    std::vector<PartyMember> party;
    for (const Character& c : loadCharacters()) {
        PartyMember m = toPartyMember(c);
        m.stamp = fileStamp(m.file);
        party.push_back(std::move(m));
    }
    return party;
}

SaveResult Campaign::saveCharacter(Character& character, FileStamp& stamp, bool overwrite, std::string* error) const {
    character.name = safeNoteName(character.name);
    const std::string target = join(join(dataDir(), "Characters"), character.name + ".json");
    std::optional<Character> before;
    if (!character.file.empty())
        if (const auto text = readFile(character.file)) before = characterFromJson(*text);
    // Renamed: move the file.
    if (!character.file.empty() && fs::u8path(character.file) != fs::u8path(target)) {
        std::error_code ec;
        if (fs::exists(fs::u8path(target), ec)) {
            if (error) *error = "a character called " + character.name + " already exists";
            return SaveResult::Error;
        }
        fs::rename(fs::u8path(character.file), fs::u8path(target), ec);
        if (ec) {
            if (error) *error = ec.message();
            return SaveResult::Error;
        }
        stamp = fileStamp(target);
    }
    character.file = target;
    const SaveResult result = saveNote(target, characterToJson(character), stamp, overwrite, error);
    if (result == SaveResult::Saved) updatePcNote(character, before ? &*before : nullptr);
    return result;
}

void Campaign::updatePcNote(const Character& c, const Character* before) const {
    if (c.pcNote.empty() || !characterHasSheet(c)) return; // nothing worth writing over the user's note
    if (before && before->pcNote == c.pcNote && characterHasSheet(*before) &&
        pcNoteWithSummary("", *before) == pcNoteWithSummary("", c))
        return; // the summary didn't change (HP, slots and the like aren't in it)
    for (const auto& ref : pcNoteSource() ? pcNoteSource()() : findNotesWithTag(vaultRoot_, "pc")) {
        if (ref.title != c.pcNote) continue;
        const std::string path = join(vaultRoot_, ref.relativePath);
        const auto text = readFile(path);
        if (!text) return;
        const std::string updated = pcNoteWithSummary(*text, c);
        if (updated != *text) writeFileAtomic(path, updated);
        return;
    }
}

SaveResult Campaign::saveMember(PartyMember& member, bool overwrite, std::string* error) const {
    Character c;
    if (!member.file.empty()) {
        if (const auto text = readFile(member.file))
            if (auto loaded = characterFromJson(*text)) c = std::move(*loaded);
        c.file = member.file;
        applyPartyMember(c, member);
    } else {
        c = characterFromPartyMember(member);
    }
    const SaveResult result = saveCharacter(c, member.stamp, overwrite, error);
    member.name = c.name;
    member.file = c.file;
    return result;
}

bool Campaign::removeMember(const PartyMember& member) const {
    return !member.file.empty() && removeFile(member.file); // captured for Undo (#455)
}

std::vector<SavedEncounter> Campaign::loadEncounters() const {
    std::vector<SavedEncounter> encounters;
    for (const fs::path& file : markdownFiles(fs::u8path(join(dataDir(), "Encounters")))) {
        const auto text = readFile(file.u8string());
        if (!text) continue;
        SavedEncounter e = parseEncounterNote(*text, file.stem().u8string());
        e.file = file.u8string();
        e.stamp = fileStamp(e.file);
        encounters.push_back(std::move(e));
    }
    return encounters;
}

SaveResult Campaign::saveEncounter(SavedEncounter& encounter, bool overwrite, std::string* error) const {
    encounter.name = safeNoteName(encounter.name);
    if (encounter.file.empty()) encounter.file = join(join(dataDir(), "Encounters"), encounter.name + ".md");
    const std::string existing = readFile(encounter.file).value_or("");
    return saveNote(encounter.file, encounterNoteText(encounter, existing), encounter.stamp, overwrite, error);
}

bool Campaign::removeEncounter(const SavedEncounter& encounter) const {
    return !encounter.file.empty() && removeFile(encounter.file); // captured for Undo (#455)
}

std::vector<DiceMacro> Campaign::loadMacros() const {
    const auto text = readFile(join(dataDir(), "Dice Macros.md"));
    return text ? parseMacroNote(*text) : std::vector<DiceMacro>{};
}

bool Campaign::saveMacros(const std::vector<DiceMacro>& macros, std::string* error) const {
    const std::string path = join(dataDir(), "Dice Macros.md");
    return writeFileAtomic(path, macroNoteText(macros, readFile(path).value_or("")), error);
}

std::vector<Handout> Campaign::loadHandouts() const {
    const auto text = readFile(join(dataDir(), "Handouts.json"));
    return text ? handoutsFromJson(*text) : std::vector<Handout>{};
}

bool Campaign::saveHandouts(const std::vector<Handout>& handouts, std::string* error) const {
    return writeFileAtomic(join(dataDir(), "Handouts.json"), handoutsToJson(handouts), error);
}

PartyStash Campaign::loadPartyStash() const {
    const auto text = readFile(join(dataDir(), "Party stash.json"));
    return text ? partyStashFromJson(*text) : PartyStash{};
}

bool Campaign::savePartyStash(const PartyStash& stash, std::string* error) const {
    return writeFileAtomic(join(dataDir(), "Party stash.json"), partyStashToJson(stash), error);
}

Whispers Campaign::loadWhispers() const {
    const auto text = readFile(join(dataDir(), "Whispers.json"));
    return text ? whispersFromJson(*text) : Whispers{};
}

bool Campaign::saveWhispers(const Whispers& whispers, std::string* error) const {
    return writeFileAtomic(join(dataDir(), "Whispers.json"), whispersToJson(whispers), error);
}

bool Campaign::appendLoot(const std::string& date, const std::string& title, const std::vector<std::string>& lines,
                          std::string* error) const {
    const std::string path = join(dataDir(), "Loot Log.md");
    std::string text = readFile(path).value_or("");
    if (text.empty()) {
        Note note = Note::parse("# Loot log\n\nTreasure found in " + name() + ", newest at the bottom.\n");
        stampNoteType(note, "loot-log", "dnd-toolbox/loot");
        text = note.serialize();
    }
    if (text.back() != '\n') text += '\n';
    text += "\n## " + date + " - " + title + "\n\n";
    for (const auto& line : lines) text += "- " + line + "\n";
    return writeFileAtomic(path, text, error);
}

std::vector<LootLogEntry> Campaign::loadLootLog() const {
    std::vector<LootLogEntry> entries;
    const auto text = readFile(join(dataDir(), "Loot Log.md"));
    if (!text) return entries;
    for (const std::string& line : splitLines(Note::parse(*text).body)) {
        if (line.rfind("## ", 0) == 0)
            entries.push_back({trim(line.substr(3)), {}});
        else if (!entries.empty() && line.rfind("- ", 0) == 0)
            entries.back().lines.push_back(trim(line.substr(2)));
    }
    return entries;
}

PlayerPageInfo parsePlayerPage(const std::string& text) {
    PlayerPageInfo info;
    std::string* at = nullptr;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("## ", 0) == 0) {
            const std::string h = toLower(trim(line.substr(3)));
            at = h == "description"   ? &info.description
                 : h == "house rules" ? &info.rules
                 : h == "schedule"    ? &info.schedule
                 : h == "links"       ? &info.links
                                      : nullptr;
            continue;
        }
        if (at) *at += line + "\n";
    }
    for (auto* s : {&info.description, &info.rules, &info.schedule, &info.links}) *s = trim(*s);
    return info;
}

std::string playerPageText(const PlayerPageInfo& info) {
    std::string out = "What the players see on the Campaign tab of their pages.\n";
    const auto section = [&out](const char* title, const std::string& body) {
        out += std::string("\n## ") + title + "\n\n" + trim(body) + (trim(body).empty() ? "" : "\n");
    };
    section("Description", info.description);
    section("House rules", info.rules);
    section("Schedule", info.schedule);
    section("Links", info.links);
    return out;
}

} // namespace dnd
