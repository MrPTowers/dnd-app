#include "core/session_prep.h"

#include "core/note.h"
#include "core/text.h"
#include "core/vault.h"

#include <algorithm>
#include <sstream>

namespace dnd {

namespace {

int headingLevel(const std::string& line) {
    std::size_t n = 0;
    while (n < line.size() && line[n] == '#') ++n;
    return n > 0 && n < line.size() && line[n] == ' ' ? static_cast<int>(n) : 0;
}

} // namespace

PrepSection lastPrepSection(const std::string& markdown) {
    const std::string body = Note::parse(markdown).body;
    std::vector<std::string> lines;
    std::istringstream in(body);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    int top = 0;
    bool fence = false;
    for (const auto& line : lines) {
        if (trim(line).rfind("```", 0) == 0) fence = !fence;
        const int level = fence ? 0 : headingLevel(line);
        if (level > 0 && (top == 0 || level < top)) top = level;
    }
    PrepSection section;
    if (top == 0) {
        section.body = trim(body);
        return section;
    }
    std::size_t start = lines.size();
    fence = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (trim(lines[i]).rfind("```", 0) == 0) fence = !fence;
        if (!fence && headingLevel(lines[i]) == top) start = i;
    }
    section.heading = trim(lines[start].substr(static_cast<std::size_t>(top)));
    std::string text;
    for (std::size_t i = start + 1; i < lines.size(); ++i) text.append(lines[i]).append("\n");
    section.body = trim(text);
    return section;
}

std::vector<std::string> prepLinks(const std::string& text) {
    std::vector<std::string> out;
    for (const auto& link : parseWikiLinks(text)) {
        if (link.embed || link.target.empty()) continue;
        if (std::find(out.begin(), out.end(), link.target) == out.end()) out.push_back(link.target);
    }
    return out;
}

std::vector<std::string> openTodos(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        const std::string t = trim(line);
        if (t.size() > 5 && (t[0] == '-' || t[0] == '*') && t.compare(1, 4, " [ ]") == 0) {
            const std::string item = trim(t.substr(5));
            if (!item.empty()) out.push_back(item);
        }
    }
    return out;
}

std::vector<SessionPin> parsePins(const std::string& text) {
    std::vector<SessionPin> pins;
    std::string part;
    auto flush = [&] {
        const std::string t = trim(part);
        part.clear();
        const auto colon = t.find(':');
        if (colon == std::string::npos) return;
        SessionPin pin{t.substr(0, colon), t.substr(colon + 1)};
        if ((pin.kind == "note" || pin.kind == "ref") && !pin.value.empty() &&
            std::find(pins.begin(), pins.end(), pin) == pins.end())
            pins.push_back(pin);
    };
    for (const char c : text) {
        if (c == ';')
            flush();
        else
            part += c;
    }
    flush();
    return pins;
}

std::string serializePins(const std::vector<SessionPin>& pins) {
    std::string out;
    for (const auto& pin : pins) {
        if (!out.empty()) out += ';';
        out.append(pin.kind).append(":").append(pin.value);
    }
    return out;
}

std::string noteCategory(const std::string& folder, const std::vector<std::string>& tags) {
    for (const auto& t : tags) {
        const std::string tag = toLower(t);
        if (tag.find("npc") != std::string::npos || tag.find("character") != std::string::npos) return "NPC";
        if (tag.find("place") != std::string::npos || tag.find("location") != std::string::npos) return "Place";
    }
    const std::string f = toLower(folder);
    if (f.find("npc") != std::string::npos || f.find("character") != std::string::npos) return "NPC";
    if (f.find("place") != std::string::npos || f.find("location") != std::string::npos) return "Place";
    return "";
}

} // namespace dnd
