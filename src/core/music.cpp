#include "core/music.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace dnd {

namespace {

std::string stripTags(const std::string& text) {
    std::string out;
    bool inTag = false;
    for (const char c : text) {
        if (c == '<')
            inTag = true;
        else if (c == '>')
            inTag = false;
        else if (!inTag)
            out += c;
    }
    return trim(out);
}

std::vector<std::string> split(const std::string& text, char sep) {
    std::vector<std::string> parts;
    std::string part;
    for (const char c : text) {
        if (c == sep) {
            parts.push_back(trim(part));
            part.clear();
        } else {
            part += c;
        }
    }
    parts.push_back(trim(part));
    return parts;
}

} // namespace

std::vector<MusicTrack> parseMusicNote(const std::string& markdown) {
    std::vector<MusicTrack> tracks;
    std::istringstream in(Note::parse(markdown).body);
    std::string line, parent, current;
    MusicTrack pending;
    bool hasPending = false;
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty()) continue;
        if (t[0] == '#') {
            const auto level = t.find_first_not_of('#');
            const std::string title = level == std::string::npos ? "" : trim(t.substr(level));
            if (level == 1) {
                parent = title;
                current.clear();
            } else {
                current = title;
            }
            hasPending = false;
            continue;
        }
        // "1. Name: description" (also "- Name: description" when not a link)
        std::size_t start = 0;
        while (start < t.size() && std::isdigit(static_cast<unsigned char>(t[start]))) ++start;
        const bool numbered = start > 0 && start < t.size() && (t[start] == '.' || t[start] == ')');
        if (numbered) {
            const std::string item = trim(t.substr(start + 1));
            const std::string plain = stripTags(item);
            const auto colon = plain.find(':');
            pending = {};
            pending.heading = parent.empty() ? current : parent;
            if (!parent.empty() && !current.empty()) pending.heading.append(" / ").append(current);
            pending.name = trim(plain.substr(0, colon));
            pending.description = colon == std::string::npos ? "" : trim(plain.substr(colon + 1));
            hasPending = !pending.name.empty();
            continue;
        }
        if (hasPending) {
            const auto http = t.find("http");
            if (http != std::string::npos) {
                std::string url = t.substr(http);
                url = url.substr(0, url.find_first_of(" )>]"));
                pending.url = url;
                tracks.push_back(pending);
                hasPending = false;
            }
        }
    }
    return tracks;
}

std::vector<std::string> musicHeadings(const std::vector<MusicTrack>& tracks) {
    std::vector<std::string> headings;
    for (const auto& t : tracks)
        if (std::find(headings.begin(), headings.end(), t.heading) == headings.end()) headings.push_back(t.heading);
    return headings;
}

const std::vector<std::string>& musicScenes() {
    static const std::vector<std::string> scenes = {"Combat", "Boss fight",  "Tavern",  "City",   "Travel",
                                                    "Sea",    "Exploration", "Mystery", "Horror", "Wonder",
                                                    "Sad",    "Celebration", "Silly"};
    return scenes;
}

std::map<std::string, std::vector<std::string>> parseSceneMap(const std::string& text) {
    std::map<std::string, std::vector<std::string>> map;
    for (const auto& entry : split(text, ';')) {
        const auto eq = entry.find('=');
        if (eq == std::string::npos) continue;
        const std::string scene = trim(entry.substr(0, eq));
        for (const auto& heading : split(entry.substr(eq + 1), ','))
            if (!scene.empty() && !heading.empty()) map[scene].push_back(heading);
    }
    return map;
}

std::string serializeSceneMap(const std::map<std::string, std::vector<std::string>>& map) {
    std::string out;
    for (const auto& [scene, headings] : map) {
        if (headings.empty()) continue;
        if (!out.empty()) out += ";";
        out += scene + "=";
        for (std::size_t i = 0; i < headings.size(); ++i) out += (i ? "," : "") + headings[i];
    }
    return out;
}

} // namespace dnd
