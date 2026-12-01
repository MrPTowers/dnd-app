#include "core/statblock.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace dnd {

namespace {
int leadingInt(const std::string& text, int fallback) {
    const std::string t = trim(text);
    std::size_t i = 0;
    if (i < t.size() && (t[i] == '+' || t[i] == '-')) ++i;
    std::size_t j = i;
    while (j < t.size() && std::isdigit(static_cast<unsigned char>(t[j]))) ++j;
    if (j == i) return fallback;
    try {
        return std::stoi(t.substr(0, j));
    } catch (...) {
        return fallback;
    }
}
} // namespace

std::optional<Statblock> parseStatblock(const std::string& yaml) {
    // Reuse the frontmatter parser: wrap the block in fences.
    const Note note = Note::parse("---\n" + yaml + (yaml.empty() || yaml.back() == '\n' ? "" : "\n") + "---\n");
    Statblock s;
    s.name = note.get("name", "");
    if (s.name.empty()) return std::nullopt;
    s.armorClass = leadingInt(note.get("ac", "10"), 10);
    s.hitPoints = std::max(1, leadingInt(note.get("hp", "1"), 1));
    s.hitDice = note.get("hit_dice", "");
    const auto stats = note.getList("stats");
    for (std::size_t i = 0; i < stats.size() && i < 6; ++i) s.stats[i] = leadingInt(stats[i], 10);
    const int dexMod = (s.stats[1] - 10) >= 0 ? (s.stats[1] - 10) / 2 : -((11 - s.stats[1]) / 2);
    s.initiativeModifier = note.has("modifier") ? leadingInt(note.get("modifier", "0"), dexMod) : dexMod;
    s.challenge = note.get("cr", "");
    const std::string size = note.get("size", ""), type = note.get("type", "");
    s.sizeType = trim(size + " " + type);
    return s;
}

std::string statblockBlock(const Statblock& s) {
    std::string out = "```statblock\n";
    out += "name: " + yamlScalar(s.name) + "\n";
    if (!s.sizeType.empty()) out += "type: " + yamlScalar(s.sizeType) + "\n";
    out += "ac: " + std::to_string(s.armorClass) + "\n";
    out += "hp: " + std::to_string(s.hitPoints) + "\n";
    if (!s.hitDice.empty()) out += "hit_dice: " + yamlScalar(s.hitDice) + "\n";
    out += "modifier: " + std::to_string(s.initiativeModifier) + "\n";
    out += "stats: [";
    for (std::size_t i = 0; i < 6; ++i) out += (i ? ", " : "") + std::to_string(s.stats[i]);
    out += "]\n";
    if (!s.challenge.empty()) out += "cr: " + yamlScalar(s.challenge) + "\n";
    return out + "```\n";
}

std::vector<VaultStatblock> findStatblocks(const VaultIndex& vault) {
    std::vector<VaultStatblock> found;
    for (const auto& n : vault.notes()) {
        const auto text = vault.text(n.path);
        if (!text || text->find("```statblock") == std::string::npos) continue;
        std::istringstream in(*text);
        std::string line, block;
        bool inside = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!inside && trim(line) == "```statblock") {
                inside = true;
                block.clear();
            } else if (inside && trim(line).rfind("```", 0) == 0) {
                inside = false;
                if (auto s = parseStatblock(block)) found.push_back({n.path, *s});
            } else if (inside) {
                block += line + "\n";
            }
        }
    }
    return found;
}

std::string applyTemplate(std::string text, const std::string& title, const std::string& date) {
    auto replaceAll = [&](const std::string& from, const std::string& to) {
        for (std::size_t pos = 0; (pos = text.find(from, pos)) != std::string::npos; pos += to.size())
            text.replace(pos, from.size(), to);
    };
    replaceAll("<% tp.file.title %>", title);
    replaceAll("<%tp.file.title%>", title);
    replaceAll("{{title}}", title);
    replaceAll("{{date}}", date);
    for (std::size_t open; (open = text.find("<%")) != std::string::npos;) {
        const std::size_t close = text.find("%>", open);
        const std::string expr = text.substr(open, close == std::string::npos ? std::string::npos : close + 2 - open);
        const bool isDate = expr.find("tp.date.now") != std::string::npos;
        text.replace(open, expr.size(), isDate ? date : "");
    }
    return text;
}

bool isImprovedTemplate(const std::string& templateText) {
    return Note::parse(templateText).has("dnd-toolbox-template");
}

std::string improveCharacterTemplate(const std::string& templateText, bool pc) {
    Note note = Note::parse(templateText);
    if (note.has("dnd-toolbox-template")) return templateText;

    const std::vector<std::pair<const char*, const char*>> npcProps = {
        {"race", ""},        {"age", ""},      {"gender", ""},     {"location", ""}, {"faction", ""},
        {"status", "alive"}, {"campaign", ""}, {"first-seen", ""}, {"last-seen", ""}};
    const std::vector<std::pair<const char*, const char*>> pcProps = {
        {"player", ""}, {"class", ""},        {"level", "1"},   {"race", ""},      {"age", ""},
        {"gender", ""}, {"status", "active"}, {"campaign", ""}, {"first-seen", ""}};
    for (const auto& [key, value] : pc ? pcProps : npcProps)
        if (!note.has(key)) note.set(key, value);
    note.set("dnd-toolbox-template", 1);

    // Body: drop the empty field lines that became properties, insert the quick reference.
    const std::vector<std::string> moved = pc ? std::vector<std::string>{"Player", "Class", "Race", "Age", "Gender"}
                                              : std::vector<std::string>{"Race", "Age", "Gender", "Voice"};
    std::istringstream in(note.body);
    std::string line, body;
    bool inserted = false;
    while (std::getline(in, line)) {
        std::string t = trim(line);
        bool skip = false;
        for (const auto& field : moved)
            if (t == field + ":") skip = true; // only empty template fields; filled ones are kept
        if (skip) continue;
        body += line + "\n";
        if (!inserted && t.rfind("# ", 0) == 0) {
            body += pc ? "\n> [!summary] Quick reference\n> **Look:** \n> **Personality:** \n> **Goals:** \n"
                       : "\n> [!summary] Quick reference\n> **Voice:** \n> **Mannerism:** \n> **Wants:** \n";
            inserted = true;
        }
    }
    note.body = body;
    return note.serialize();
}

std::string folderForTag(const VaultIndex& vault, const std::string& tag) {
    const auto notes = vault.withTag(tag);
    if (notes.empty()) return "";
    std::map<std::string, int> covered; // folder -> notes at or below it
    for (const auto* n : notes) {
        if (n->folder.rfind("Templates", 0) == 0) continue;
        std::string f = n->folder;
        while (true) {
            ++covered[f];
            if (f.empty()) break;
            const auto slash = f.find_last_of('/');
            f = slash == std::string::npos ? "" : f.substr(0, slash);
        }
    }
    std::string best;
    for (const auto& [folder, count] : covered)
        if (count * 2 >= static_cast<int>(notes.size()) && folder.size() > best.size()) best = folder;
    return best;
}

} // namespace dnd
