#include "core/statblock.h"

#include "core/bestiary.h"
#include "core/homebrew.h"
#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace dnd {

namespace {
std::string unquote(std::string v) {
    v = trim(v);
    if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'') && v.back() == v.front())
        v = v.substr(1, v.size() - 2);
    return v;
}

std::size_t indentOf(const std::string& line) {
    const auto first = line.find_first_not_of(' ');
    return first == std::string::npos ? line.size() : first;
}

// A YAML list of {name, desc} maps under a top-level key:
//   actions:
//     - name: Scimitar
//       desc: "Melee Weapon Attack: ..."
Statblock::Features featureList(const std::string& yaml, const std::string& key) {
    Statblock::Features out;
    std::istringstream in(yaml);
    std::string line;
    bool inside = false;
    std::string* lastField = nullptr;
    std::size_t fieldIndent = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (trim(line).empty()) continue;
        const std::size_t indent = indentOf(line);
        if (indent == 0 && line[0] != '-') {
            inside = line.rfind(key + ":", 0) == 0;
            lastField = nullptr;
            continue;
        }
        if (!inside) continue;
        std::string t = trim(line);
        if (t.rfind("- ", 0) == 0 || t == "-") {
            out.emplace_back();
            t = trim(t.substr(1));
            fieldIndent = indent + 2;
            lastField = nullptr;
            if (t.empty()) continue;
        }
        if (out.empty()) continue;
        const auto colon = t.find(':');
        const std::string field = colon == std::string::npos ? "" : toLower(trim(t.substr(0, colon)));
        if ((field == "name" || field == "desc") && indent <= fieldIndent + 2) {
            std::string value = unquote(t.substr(colon + 1));
            if (value == "|" || value == ">" || value == "|-" || value == ">-") value.clear();
            std::string& target = field == "name" ? out.back().first : out.back().second;
            target = value;
            lastField = &target;
        } else if (lastField != nullptr) { // continuation of a long description
            if (!lastField->empty()) *lastField += ' ';
            *lastField += unquote(t);
        }
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const auto& f) { return f.first.empty() && f.second.empty(); }),
              out.end());
    return out;
}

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
    s.alignment = note.get("alignment", "");
    s.speed = note.get("speed", "");
    s.senses = note.get("senses", "");
    s.languages = note.get("languages", "");
    s.resistances = note.get("damage_resistances", "");
    s.immunities = note.get("damage_immunities", "");
    s.vulnerabilities = note.get("damage_vulnerabilities", "");
    s.conditionImmunities = note.get("condition_immunities", "");
    s.traits = featureList(yaml, "traits");
    s.actions = featureList(yaml, "actions");
    s.bonusActions = featureList(yaml, "bonus_actions");
    s.reactions = featureList(yaml, "reactions");
    s.legendary = featureList(yaml, "legendary_actions");
    return s;
}

Monster monsterFromStatblock(const Statblock& s) {
    Monster m;
    m.name = s.name;
    m.source = kVaultSource;
    m.sizeType = s.sizeType;
    m.alignment = s.alignment;
    m.armorClass = s.armorClass;
    m.hitPoints = s.hitPoints;
    m.hitDice = s.hitDice;
    m.speed = s.speed;
    m.stats = s.stats;
    m.initiativeBonus = s.initiativeModifier;
    m.senses = s.senses;
    m.languages = s.languages;
    m.resistText = s.resistances;
    m.immuneText = s.immunities;
    m.vulnerableText = s.vulnerabilities;
    m.conditionImmune = s.conditionImmunities;
    const std::string lowerSenses = toLower(s.senses);
    if (const auto pos = lowerSenses.find("passive perception"); pos != std::string::npos)
        m.passivePerception = leadingInt(s.senses.substr(pos + 18), 10);
    else
        m.passivePerception = 10 + ((s.stats[4] - 10) >= 0 ? (s.stats[4] - 10) / 2 : -((11 - s.stats[4]) / 2));
    if (!s.challenge.empty()) m.challenge = s.challenge;
    m.xp = xpForChallenge(m.challenge);
    auto features = [](const Statblock::Features& in) {
        std::vector<MonsterFeature> out;
        out.reserve(in.size());
        for (const auto& [name, desc] : in) out.push_back({name, {desc}});
        return out;
    };
    m.traits = features(s.traits);
    m.actions = features(s.actions);
    m.bonusActions = features(s.bonusActions);
    m.reactions = features(s.reactions);
    m.legendary = features(s.legendary);
    if (!m.legendary.empty()) m.legendaryActions = 3;
    for (const auto& t : m.traits)
        if (toLower(t.name).find("legendary resistance") != std::string::npos)
            m.legendaryResistances = std::max(1, leadingInt(t.name.substr(t.name.find('(') + 1), 3));
    m.environments = {"any"};
    return m;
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
    const auto text = [&out](const char* key, const std::string& value) {
        if (!trim(value).empty()) out += std::string(key) + ": " + yamlScalar(value) + "\n";
    };
    text("alignment", s.alignment);
    text("speed", s.speed);
    text("damage_vulnerabilities", s.vulnerabilities);
    text("damage_resistances", s.resistances);
    text("damage_immunities", s.immunities);
    text("condition_immunities", s.conditionImmunities);
    text("senses", s.senses);
    text("languages", s.languages);
    if (!s.challenge.empty()) out += "cr: " + yamlScalar(s.challenge) + "\n";
    const auto list = [&out](const char* key, const Statblock::Features& features) {
        if (features.empty()) return;
        out += std::string(key) + ":\n";
        for (const auto& [name, desc] : features)
            out += "  - name: " + yamlScalar(name) + "\n    desc: " + yamlScalar(desc) + "\n";
    };
    list("traits", s.traits);
    list("actions", s.actions);
    list("bonus_actions", s.bonusActions);
    list("reactions", s.reactions);
    list("legendary_actions", s.legendary);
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
    // The improved-template mark belongs to the template, not to the notes made from it.
    if (text.find("dnd-toolbox-template") != std::string::npos) {
        Note note = Note::parse(text);
        if (note.has("dnd-toolbox-template")) {
            note.remove("dnd-toolbox-template");
            return note.serialize();
        }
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
