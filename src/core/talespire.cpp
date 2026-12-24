#include "core/talespire.h"

#include "core/handout.h"
#include "core/markdown_table.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <regex>
#include <sstream>

namespace dnd {

namespace {

std::string encodeName(const std::string& name) {
    std::string out;
    for (const unsigned char c : name) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '(' || c == ')' || c == '\'') {
            out += static_cast<char>(c);
        } else if (c == ':' || c == '/' || c == '?' || c == '#') {
            continue; // would end the name early
        } else {
            char buffer[4];
            std::snprintf(buffer, sizeof(buffer), "%%%02X", c);
            out += buffer;
        }
    }
    return out;
}

} // namespace

std::optional<TaleSpireRoll> taleSpireRoll(const std::string& name, const std::string& formula) {
    std::string f;
    for (const unsigned char c : formula)
        if (!std::isspace(c)) f += static_cast<char>(std::tolower(c));
    if (f.empty()) return std::nullopt;
    TaleSpireRoll roll;
    // Advantage / disadvantage on a d20: TaleSpire rolls both dice, the players read the result.
    static const std::regex advantage(R"(2d20k([hl])1?([+-]\d+)?)");
    std::smatch m;
    if (std::regex_match(f, m, advantage)) {
        roll.dice = "2d20" + m[2].str();
        roll.note = m[1] == "h" ? "advantage: keep the highest d20" : "disadvantage: keep the lowest d20";
    } else {
        static const std::regex sum(R"([+-]?(\d*d\d+|\d+)([+-](\d*d\d+|\d+))*)");
        if (!std::regex_match(f, sum)) return std::nullopt;
        roll.dice = f[0] == '+' ? f.substr(1) : f;
        // A bare "d20" becomes "1d20" (TaleSpire wants a count).
        roll.dice = std::regex_replace(roll.dice, std::regex(R"((^|[+-])d)"), "$011d");
    }
    roll.url = "talespire://dice/" + (name.empty() ? std::string() : encodeName(name) + ":") + roll.dice;
    return roll;
}

namespace {
constexpr const char* kLeftOutHeading = "Left out";
constexpr const char* kSecretsHeading = "Secret doors"; // under "## DM notes", which players never get
} // namespace

std::string slabNoteText(const Slab& slab) {
    Note note = Note::parse("");
    std::vector<std::string> tags = {"slab", "dnd-toolbox/slab"};
    for (const auto& t : slab.tags)
        if (!t.empty() && std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    note.setList("tags", tags);
    if (!slab.image.empty()) note.set("image", "[[" + slab.image + "]]");
    std::string body = "# " + slab.name + "\n\n";
    if (!slab.image.empty()) body += "![[" + slab.image + "]]\n\n";
    if (!trim(slab.description).empty()) body += trim(slab.description) + "\n\n";
    if (slab.parts.empty()) {
        body += "```talespire-slab\n" + trim(slab.code) + "\n```\n";
    } else {
        for (std::size_t i = 0; i < slab.parts.size(); ++i)
            body += (i ? "\n## Part " : "## Part ") + std::to_string(i + 1) + ": " + trim(slab.parts[i].where) +
                    "\n\n```talespire-slab\n" + trim(slab.parts[i].code) + "\n```\n";
    }
    const auto list = [&](const std::string& heading, const std::vector<std::string>& items) {
        if (items.empty()) return;
        body += "\n## " + heading + "\n\n";
        for (const auto& item : items) body += "- " + item + "\n";
    };
    list(kLeftOutHeading, slab.skipped);
    list(std::string(kDmNotesHeading) + "\n\n### " + kSecretsHeading, slab.secrets);
    note.body = body;
    return note.serialize();
}

std::optional<Slab> parseSlabNote(const std::string& markdown, const std::string& title) {
    const Note note = Note::parse(markdown);
    const auto start = note.body.find("```talespire-slab");
    if (start == std::string::npos) return std::nullopt;
    const auto codeStart = note.body.find('\n', start);
    if (codeStart == std::string::npos) return std::nullopt;
    const auto codeEnd = note.body.find("```", codeStart);
    Slab slab;
    slab.code = trim(
        note.body.substr(codeStart + 1, codeEnd == std::string::npos ? std::string::npos : codeEnd - codeStart - 1));
    slab.name = title;
    for (const auto& t : note.getList("tags"))
        if (t != "slab" && t != "dnd-toolbox/slab") slab.tags.push_back(t);
    std::string image = trim(note.get("image", ""));
    if (image.rfind("[[", 0) == 0 && image.size() > 4) image = image.substr(2, image.size() - 4);
    slab.image = image;
    // Name from the first heading; description = plain lines before the block (no embeds/headings).
    std::istringstream in(note.body.substr(0, start));
    std::string line, description;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.rfind("# ", 0) == 0) {
            if (slab.name == title) slab.name = trim(t.substr(2));
            continue;
        }
        if (t.empty() || t[0] == '#' || t.rfind("![[", 0) == 0) continue;
        description += (description.empty() ? "" : " ") + t;
    }
    slab.description = description;
    // The parts ("## Part 2: ..." and its block) and the lists after them.
    std::istringstream rest(note.body);
    std::string section;
    std::vector<Slab::Part> parts;
    bool inBlock = false, partBlock = false, inSecrets = false;
    while (std::getline(rest, line)) {
        const std::string t = trim(line);
        if (inBlock) {
            if (t.rfind("```", 0) == 0)
                inBlock = false;
            else if (partBlock)
                parts.back().code += t;
            continue;
        }
        if (t.rfind("## ", 0) == 0) {
            section = trim(t.substr(3));
            inSecrets = false;
        } else if (t.rfind("### ", 0) == 0) {
            inSecrets = section == kDmNotesHeading && trim(t.substr(4)) == kSecretsHeading;
        } else if (t.rfind("```", 0) == 0) {
            inBlock = true;
            partBlock = t == "```talespire-slab" && section.rfind("Part ", 0) == 0;
            if (partBlock) {
                const auto colon = section.find(':');
                parts.push_back({colon == std::string::npos ? "" : trim(section.substr(colon + 1)), ""});
            }
        } else if (t.rfind("- ", 0) == 0) {
            if (section == kLeftOutHeading) slab.skipped.push_back(trim(t.substr(2)));
            if (inSecrets) slab.secrets.push_back(trim(t.substr(2)));
        }
    }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Slab::Part& x) { return x.code.empty(); }),
                parts.end());
    if (parts.size() > 1) slab.parts = std::move(parts);
    return slab;
}

bool slabMatches(const Slab& slab, const std::string& query) {
    std::string haystack = toLower(slab.name + " " + slab.description);
    for (const auto& t : slab.tags) haystack += " " + toLower(t);
    std::istringstream words(toLower(query));
    std::string word;
    while (words >> word)
        if (haystack.find(word) == std::string::npos) return false;
    return true;
}

std::map<std::string, std::string> parseMinisTable(const std::string& markdown) {
    std::map<std::string, std::string> minis;
    std::istringstream in(markdown);
    std::string line;
    bool header = true;
    while (std::getline(in, line)) {
        const auto cells = tableRowCells(line);
        if (cells.size() < 2) {
            header = true;
            continue;
        }
        if (isTableSeparator(cells)) continue;
        if (header) { // the first row of each table names the columns
            header = false;
            continue;
        }
        if (!cells[0].empty() && !cells[1].empty()) minis[toLower(cells[0])] = cells[1];
    }
    return minis;
}

std::string minisNoteText() {
    Note note = Note::parse("");
    note.setList("tags", {"talespire", "dnd-toolbox/minis"});
    note.body = "# TaleSpire Minis\n\nWhich TaleSpire creature stands in for each monster. DnD Toolbox reads this "
                "table for the encounter minis list.\n\n| Monster | TaleSpire mini |\n| --- | --- |\n";
    return note.serialize();
}

std::string setMiniRow(const std::string& markdown, const std::string& monster, const std::string& mini) {
    std::istringstream in(markdown.empty() ? minisNoteText() : markdown);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    const std::string row = "| " + monster + " | " + mini + " |";
    int lastRow = -1;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto cells = tableRowCells(lines[i]);
        if (cells.size() < 2) {
            if (lastRow >= 0) break; // end of the first table
            continue;
        }
        lastRow = static_cast<int>(i);
        if (!isTableSeparator(cells) && toLower(cells[0]) == toLower(monster)) {
            lines[i] = row;
            lastRow = -2;
            break;
        }
    }
    if (lastRow == -1) { // no table yet: add one
        lines.emplace_back("");
        lines.emplace_back("| Monster | TaleSpire mini |");
        lines.emplace_back("| --- | --- |");
        lines.push_back(row);
    } else if (lastRow >= 0) {
        lines.insert(lines.begin() + lastRow + 1, row);
    }
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}

std::string miniLookupName(const std::string& name, const std::string& monsterKey) {
    if (!monsterKey.empty()) return trim(monsterKey.substr(0, monsterKey.find('|')));
    std::string base = trim(name);
    const auto space = base.find_last_of(' ');
    if (space != std::string::npos && space + 1 < base.size() &&
        std::all_of(base.begin() + static_cast<std::ptrdiff_t>(space) + 1, base.end(),
                    [](unsigned char c) { return std::isdigit(c); }))
        base = trim(base.substr(0, space));
    return base;
}

} // namespace dnd
