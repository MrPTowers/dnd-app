#include "core/handout.h"

#include "core/note.h"
#include "core/text.h"

#include <sstream>

namespace dnd {

namespace {

std::string stripComments(const std::string& text) {
    std::string out;
    bool inComment = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text.compare(i, 2, "%%") == 0) {
            inComment = !inComment;
            ++i;
            continue;
        }
        if (!inComment) out += text[i];
    }
    return out; // an unclosed %% hides the rest, as in Obsidian
}

std::string plainLinks(const std::string& text) {
    std::string out;
    std::size_t i = 0;
    while (i < text.size()) {
        const bool embed = text.compare(i, 3, "![[") == 0;
        if (embed || text.compare(i, 2, "[[") == 0) {
            const std::size_t start = i + (embed ? 3 : 2);
            const std::size_t end = text.find("]]", start);
            if (end != std::string::npos) {
                if (!embed) {
                    const std::string inner = text.substr(start, end - start);
                    const auto bar = inner.find('|');
                    out += bar != std::string::npos ? inner.substr(bar + 1) : inner.substr(0, inner.find('#'));
                }
                i = end + 2;
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

} // namespace

bool hasDmComments(const std::string& markdown) { return markdown.find("%%") != std::string::npos; }

std::string playerSafeText(const std::string& markdown, const std::string& title) {
    const std::string body = plainLinks(stripComments(Note::parse(markdown).body));
    std::istringstream in(body);
    std::string out, line;
    int blank = 0;
    bool first = true;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) line.pop_back();
        if (line.empty()) {
            if (!first && ++blank == 1) out += "\n";
            continue;
        }
        if (first && !title.empty() && toLower(trim(line)) == "# " + toLower(title)) {
            first = false;
            continue;
        }
        first = false;
        blank = 0;
        // Tidy the gaps removed comments leave: "city  , often" -> "city, often" (indentation kept).
        const std::size_t indent = line.find_first_not_of(" \t");
        std::string tidy = line.substr(0, indent);
        for (std::size_t i = indent; i < line.size(); ++i) {
            const char c = line[i];
            if (c == ' ' && !tidy.empty() && tidy.back() == ' ' && tidy.size() > indent) continue;
            if ((c == ',' || c == '.' || c == ';' || c == ':' || c == '!' || c == '?') && tidy.size() > indent &&
                tidy.back() == ' ')
                tidy.pop_back();
            tidy += c;
        }
        out += tidy + "\n";
    }
    return trim(out);
}

} // namespace dnd
