#include "core/talespire.h"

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
    body += "```talespire-slab\n" + trim(slab.code) + "\n```\n";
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

} // namespace dnd
