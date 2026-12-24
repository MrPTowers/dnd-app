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
constexpr const char* kSourceKey = "battle-map";
constexpr const char* kSlabFence = "```talespire-slab";

// A slab's codes: one block, or a "## Part 2: ..." section for each part.
std::string slabCodeText(const Slab& slab) {
    if (slab.parts.empty()) return std::string(kSlabFence) + "\n" + trim(slab.code) + "\n```\n";
    std::string out;
    for (std::size_t i = 0; i < slab.parts.size(); ++i)
        out += (i ? "\n## Part " : "## Part ") + std::to_string(i + 1) + ": " + trim(slab.parts[i].where) + "\n\n" +
               kSlabFence + "\n" + trim(slab.parts[i].code) + "\n```\n";
    return out;
}

std::string slabListText(const std::string& heading, const std::vector<std::string>& items) {
    std::string out = heading + "\n\n";
    for (const auto& item : items) out += "- " + item + "\n";
    return out;
}
} // namespace

std::string slabNoteText(const Slab& slab) {
    Note note = Note::parse("");
    std::vector<std::string> tags = {"slab", "dnd-toolbox/slab"};
    for (const auto& t : slab.tags)
        if (!t.empty() && std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    note.setList("tags", tags);
    if (!slab.image.empty()) note.set("image", "[[" + slab.image + "]]");
    if (!slab.source.empty()) note.set(kSourceKey, slab.source);
    std::string body = "# " + slab.name + "\n\n";
    if (!slab.image.empty()) body += "![[" + slab.image + "]]\n\n";
    if (!trim(slab.description).empty()) body += trim(slab.description) + "\n\n";
    body += slabCodeText(slab);
    if (!slab.skipped.empty()) body += "\n" + slabListText(std::string("## ") + kLeftOutHeading, slab.skipped);
    if (!slab.secrets.empty())
        body += std::string("\n## ") + kDmNotesHeading + "\n\n" +
                slabListText(std::string("### ") + kSecretsHeading, slab.secrets);
    note.body = body;
    return note.serialize();
}

std::string updateSlabNote(const std::string& markdown, const Slab& slab) {
    Note note = Note::parse(markdown);
    if (!slab.source.empty()) note.set(kSourceKey, slab.source);
    std::vector<std::string> lines;
    std::istringstream in(note.body);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    const auto blank = [&](std::size_t i) { return trim(lines[i]).empty(); };
    // Past a list under the heading at `i`: the blank lines before it and its items.
    const auto afterList = [&](std::size_t i) {
        std::size_t j = i + 1;
        while (j < lines.size() && blank(j)) ++j;
        if (j == lines.size() || trim(lines[j]).rfind("- ", 0) != 0) return i + 1;
        while (j < lines.size() && trim(lines[j]).rfind("- ", 0) == 0) ++j;
        return j;
    };
    // Past the slab block opening at `i`.
    const auto afterBlock = [&](std::size_t i) {
        for (++i; i < lines.size(); ++i)
            if (trim(lines[i]).rfind("```", 0) == 0) return i + 1;
        return i;
    };
    const std::string leftOut = slabListText(std::string("## ") + kLeftOutHeading, slab.skipped);
    const std::string secrets = slabListText(std::string("### ") + kSecretsHeading, slab.secrets);
    std::string out;
    bool codeDone = false, leftOutDone = slab.skipped.empty(), secretsDone = slab.secrets.empty();
    // A section of its own, a blank line before and after it.
    const auto add = [&](const std::string& text, std::size_t next) {
        if (!out.empty() && out.back() == '\n' && (out.size() < 2 || out[out.size() - 2] != '\n')) out += "\n";
        out += text;
        if (next < lines.size() && !blank(next)) out += "\n";
    };
    // Something taken out: the blank lines after it go too when there's one before it.
    const auto skipBlank = [&](std::size_t next) {
        const bool before = out.empty() || (out.size() > 1 && out.compare(out.size() - 2, 2, "\n\n") == 0);
        while (before && next < lines.size() && blank(next)) ++next;
        return next;
    };
    std::string section;
    for (std::size_t i = 0; i < lines.size();) {
        const std::string t = trim(lines[i]);
        if (t.rfind("## ", 0) == 0) {
            section = trim(t.substr(3));
            std::size_t block = i + 1;
            while (block < lines.size() && blank(block)) ++block;
            const bool part =
                section.rfind("Part ", 0) == 0 && block < lines.size() && trim(lines[block]) == kSlabFence;
            if (part) {
                i = afterBlock(block);
                if (codeDone) {
                    i = skipBlank(i);
                } else {
                    add(slabCodeText(slab), i);
                    codeDone = true;
                }
                continue;
            }
            if (section == kLeftOutHeading) {
                const std::size_t next = afterList(i);
                i = next;
                if (leftOutDone) {
                    i = skipBlank(i);
                } else {
                    add(leftOut, i);
                    leftOutDone = true;
                }
                continue;
            }
            if (codeDone && !leftOutDone) { // none before: it goes after the codes and what's written under them
                bool later = false;
                for (std::size_t j = i; j < lines.size(); ++j)
                    later = later || trim(lines[j]) == std::string("## ") + kLeftOutHeading;
                if (!later) {
                    add(leftOut, i);
                    leftOutDone = true;
                }
            }
            if (section == kDmNotesHeading) {
                bool there = false; // its secret doors list, further down this section
                bool other = false; // anything else in the section
                for (std::size_t j = i + 1; j < lines.size() && trim(lines[j]).rfind("## ", 0) != 0;) {
                    if (trim(lines[j]) == std::string("### ") + kSecretsHeading) {
                        there = true;
                        j = afterList(j);
                        continue;
                    }
                    other = other || !blank(j);
                    ++j;
                }
                if (secretsDone && there && !other) { // it held only the list that's gone
                    for (++i; i < lines.size() && trim(lines[i]).rfind("## ", 0) != 0;) ++i;
                    continue;
                }
                out += lines[i++] + "\n";
                if (!there && !secretsDone) {
                    add(secrets, i);
                    secretsDone = true;
                }
                continue;
            }
        } else if (t == std::string("### ") + kSecretsHeading && section == kDmNotesHeading) {
            i = afterList(i);
            if (secretsDone) {
                i = skipBlank(i);
            } else {
                add(secrets, i);
                secretsDone = true;
            }
            continue;
        } else if (t == kSlabFence && !codeDone) {
            i = afterBlock(i);
            add(slabCodeText(slab), i);
            codeDone = true;
            continue;
        } else if (t.rfind("```", 0) == 0) { // a block of the user's own
            const std::size_t next = afterBlock(i);
            for (; i < next && i < lines.size(); ++i) out += lines[i] + "\n";
            continue;
        }
        out += lines[i++] + "\n";
    }
    if (!codeDone) add(slabCodeText(slab), lines.size());
    if (!leftOutDone) add(leftOut, lines.size());
    if (!secretsDone) add(std::string("## ") + kDmNotesHeading + "\n\n" + secrets, lines.size());
    note.body = out;
    return note.serialize();
}

std::string renameSlabNoteMap(const std::string& markdown, const std::string& source, const std::string& from,
                              const std::string& to) {
    Note note = Note::parse(markdown);
    note.set(kSourceKey, source);
    std::istringstream in(note.body);
    std::string out;
    for (std::string line; std::getline(in, line);) {
        // "Crypt slab", or "Crypt slab 2" when the name was taken.
        const std::string title = "# " + from + " slab", heading = trim(line);
        if (heading.rfind(title, 0) == 0 &&
            (heading == title || (heading[title.size()] == ' ' && heading.size() > title.size() + 1 &&
                                  heading.find_first_not_of("0123456789", title.size() + 1) == std::string::npos)))
            line = "# " + to + " slab" + heading.substr(title.size());
        if (trim(line) == "Built from the battle map " + from + ".") line = "Built from the battle map " + to + ".";
        out += line + "\n";
    }
    note.body = out;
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
    slab.source = trim(note.get(kSourceKey, ""));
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
    bool listed = false, listOver = false; // a list ends at its first blank line: what follows is the user's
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
            inSecrets = listed = listOver = false;
        } else if (t.rfind("### ", 0) == 0) {
            inSecrets = section == kDmNotesHeading && trim(t.substr(4)) == kSecretsHeading;
            listed = false;
            listOver = !inSecrets;
        } else if (t.rfind("```", 0) == 0) {
            inBlock = true;
            partBlock = t == "```talespire-slab" && section.rfind("Part ", 0) == 0;
            if (partBlock) {
                const auto colon = section.find(':');
                parts.push_back({colon == std::string::npos ? "" : trim(section.substr(colon + 1)), ""});
            }
        } else if (t.rfind("- ", 0) == 0) {
            if (listOver) continue;
            listed = true;
            if (section == kLeftOutHeading) slab.skipped.push_back(trim(t.substr(2)));
            if (inSecrets) slab.secrets.push_back(trim(t.substr(2)));
        } else {
            listOver = listOver || listed || !t.empty();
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
