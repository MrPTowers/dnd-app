#include "core/music.h"

#include "core/text.h"

#include <nlohmann/json.hpp>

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

std::string joinLines(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& l : lines) out.append(l).append("\n");
    return out;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Heading level (1-6) of a line, 0 if it isn't one.
int headingLevel(const std::string& line) {
    const std::string t = trim(line);
    std::size_t n = 0;
    while (n < t.size() && t[n] == '#') ++n;
    return n > 0 && n <= 6 && (n == t.size() || t[n] == ' ') ? static_cast<int>(n) : 0;
}

std::string headingText(const std::string& line) {
    const std::string t = trim(line);
    return trim(t.substr(t.find_first_not_of('#') == std::string::npos ? t.size() : t.find_first_not_of('#')));
}

// Length of the "12." / "3)" number at the start of a trimmed line (0 if none).
std::size_t itemNumberLength(const std::string& t) {
    std::size_t i = 0;
    while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) ++i;
    return i > 0 && i < t.size() && (t[i] == '.' || t[i] == ')') ? i + 1 : 0;
}

bool isIndented(const std::string& line) { return !line.empty() && (line[0] == '\t' || line[0] == ' '); }

std::vector<std::string> splitTags(const std::string& text) {
    std::vector<std::string> tags;
    std::string part;
    std::istringstream in(text);
    while (std::getline(in, part, ','))
        if (!trim(part).empty()) tags.push_back(trim(part));
    return tags;
}

std::string tagsLine(const std::vector<std::string>& tags) {
    std::string out = "\t- tags: ";
    for (std::size_t i = 0; i < tags.size(); ++i) out += (i ? ", " : "") + tags[i];
    return out;
}

// Frontmatter lines to skip at the top (0 if none).
std::size_t bodyStart(const std::vector<std::string>& lines) {
    if (lines.empty() || trim(lines[0]) != "---") return 0;
    for (std::size_t i = 1; i < lines.size(); ++i)
        if (trim(lines[i]) == "---") return i + 1;
    return 0;
}

// "1. <span style=...>Name</span>: description" with the name and description swapped in, keeping
// the number and any span around the name.
std::string itemLine(const std::string& old, int number, const std::string& name, const std::string& description) {
    std::string open, close;
    if (!old.empty()) {
        const std::string t = trim(old);
        const std::size_t num = itemNumberLength(t);
        const std::string rest = trim(t.substr(num));
        if (rest.rfind("<span", 0) == 0) {
            const auto gt = rest.find('>');
            const auto end = rest.find("</span>");
            if (gt != std::string::npos && end != std::string::npos && end > gt) {
                open = rest.substr(0, gt + 1);
                close = "</span>";
            }
        }
        if (number <= 0) number = std::atoi(t.c_str());
    }
    std::string line = std::to_string(std::max(1, number)) + ". " + open + name + close + ":";
    if (!description.empty()) line += " " + description;
    return line;
}

} // namespace

std::vector<MusicTrack> parseMusicNote(const std::string& markdown) {
    std::vector<MusicTrack> tracks;
    const std::vector<std::string> lines = splitLines(markdown);
    std::string group, mood;
    MusicTrack pending;
    bool open = false;
    auto close = [&] {
        if (open && !pending.url.empty() && !pending.name.empty()) tracks.push_back(pending);
        open = false;
    };
    for (std::size_t i = bodyStart(lines); i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const std::string t = trim(line);
        if (const int level = headingLevel(line)) {
            close();
            if (level == 1) {
                group = headingText(line);
                mood.clear();
            } else {
                mood = headingText(line);
            }
            continue;
        }
        if (t.empty()) continue;
        if (const std::size_t num = itemNumberLength(t); num > 0 && !isIndented(line)) {
            close();
            const std::string plain = stripTags(t.substr(num));
            const auto colon = plain.find(':');
            pending = {};
            pending.group = group;
            pending.mood = mood.empty() ? group : mood;
            pending.heading = group;
            if (!group.empty() && !mood.empty()) pending.heading.append(" / ").append(mood);
            if (group.empty()) pending.heading = mood;
            pending.name = trim(plain.substr(0, colon));
            pending.description = colon == std::string::npos ? "" : trim(plain.substr(colon + 1));
            pending.firstLine = pending.lastLine = static_cast<int>(i);
            open = true;
            continue;
        }
        if (!open) continue;
        if (!isIndented(line) && t[0] != '-') { // other text ends the item
            close();
            continue;
        }
        std::string sub = t[0] == '-' ? trim(t.substr(1)) : t;
        if (lower(sub).rfind("tags:", 0) == 0) {
            pending.tags = splitTags(sub.substr(5));
            pending.lastLine = static_cast<int>(i);
        } else if (const auto http = sub.find("http"); http != std::string::npos && pending.url.empty()) {
            std::string url = sub.substr(http);
            pending.url = url.substr(0, url.find_first_of(" )>]"));
            pending.lastLine = static_cast<int>(i);
        } else {
            pending.lastLine = static_cast<int>(i);
        }
    }
    close();
    return tracks;
}

std::vector<MusicMood> musicMoods(const std::vector<MusicTrack>& tracks) {
    std::vector<MusicMood> moods;
    auto find = [&](const std::string& name) -> MusicMood* {
        for (auto& m : moods)
            if (lower(m.name) == lower(name)) return &m;
        return nullptr;
    };
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const MusicTrack& t = tracks[i];
        MusicMood* m = nullptr;
        for (auto& existing : moods)
            if (existing.group == t.group && existing.name == t.mood) m = &existing;
        if (!m) {
            moods.push_back({t.group, t.mood, {}});
            m = &moods.back();
        }
        m->tracks.push_back(i);
    }
    for (std::size_t i = 0; i < tracks.size(); ++i)
        for (const auto& tag : tracks[i].tags) {
            MusicMood* m = find(tag);
            if (!m) {
                moods.push_back({"Other", tag, {}});
                m = &moods.back();
            }
            if (std::find(m->tracks.begin(), m->tracks.end(), i) == m->tracks.end()) m->tracks.push_back(i);
        }
    return moods;
}

std::string musicService(const std::string& url) {
    const std::string u = lower(url);
    if (u.find("spotify.com") != std::string::npos) return "spotify";
    if (u.find("youtube.com") != std::string::npos || u.find("youtu.be") != std::string::npos) return "youtube";
    return "";
}

std::string musicOEmbedUrl(const std::string& url) {
    std::string encoded;
    for (const unsigned char c : url) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += static_cast<char>(c);
        } else {
            char buffer[4];
            std::snprintf(buffer, sizeof(buffer), "%%%02X", c);
            encoded += buffer;
        }
    }
    const std::string service = musicService(url);
    if (service == "spotify") return "https://open.spotify.com/oembed?url=" + encoded;
    if (service == "youtube") return "https://www.youtube.com/oembed?format=json&url=" + encoded;
    return "";
}

std::optional<std::string> musicOEmbedTitle(const std::string& json) {
    const auto j = nlohmann::json::parse(json, nullptr, false);
    if (!j.is_object() || !j.contains("title") || !j["title"].is_string()) return std::nullopt;
    std::string title = trim(j["title"].get<std::string>());
    if (title.empty()) return std::nullopt;
    return title;
}

std::string musicNoteWithTrack(const std::string& note, const MusicTrack& track) {
    std::vector<std::string> lines = splitLines(note);
    const auto tracks = parseMusicNote(note);
    // The mood's last track: insert after it, numbered after it, styled like it.
    const MusicTrack* last = nullptr;
    for (const auto& t : tracks)
        if (t.group == track.group && t.mood == track.mood) last = &t;
    std::vector<std::string> block;
    const std::string style = last ? lines[static_cast<std::size_t>(last->firstLine)] : "";
    block.push_back(itemLine(style, last ? std::atoi(trim(style).c_str()) + 1 : 1, track.name, track.description));
    block.push_back("\t- " + track.url);
    if (!track.tags.empty()) block.push_back(tagsLine(track.tags));
    if (last) {
        lines.insert(lines.begin() + last->lastLine + 1, block.begin(), block.end());
        return joinLines(lines);
    }
    // No track in that mood yet: find (or make) its heading.
    int subLevel = 0; // the note's level for mood headings
    for (std::size_t i = bodyStart(lines); i < lines.size() && !subLevel; ++i)
        if (const int level = headingLevel(lines[i]); level > 1) subLevel = level;
    if (!subLevel) subLevel = 3;
    std::size_t groupStart = lines.size(), groupEnd = lines.size();
    bool groupFound = track.group.empty();
    if (!track.group.empty())
        for (std::size_t i = bodyStart(lines); i < lines.size(); ++i)
            if (headingLevel(lines[i]) == 1) {
                if (groupFound) {
                    groupEnd = i;
                    break;
                }
                if (headingText(lines[i]) == track.group) {
                    groupFound = true;
                    groupStart = i;
                }
            }
    if (!groupFound) { // a new group at the end
        if (!lines.empty() && !trim(lines.back()).empty()) lines.emplace_back();
        lines.push_back("# " + track.group);
        if (track.mood != track.group)
            lines.push_back(std::string(static_cast<std::size_t>(subLevel), '#') + " " + track.mood);
        lines.insert(lines.end(), block.begin(), block.end());
        return joinLines(lines);
    }
    if (track.mood == track.group) { // right under the group heading
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(groupStart + 1), block.begin(), block.end());
        return joinLines(lines);
    }
    // Look for the mood heading inside the group.
    const std::size_t from = track.group.empty() ? bodyStart(lines) : groupStart + 1;
    for (std::size_t i = from; i < groupEnd; ++i)
        if (headingLevel(lines[i]) > 1 && headingText(lines[i]) == track.mood) {
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(i + 1), block.begin(), block.end());
            return joinLines(lines);
        }
    std::vector<std::string> withHeading = {std::string(static_cast<std::size_t>(subLevel), '#') + " " + track.mood};
    withHeading.insert(withHeading.end(), block.begin(), block.end());
    std::size_t at = groupEnd;
    while (at > from && trim(lines[at - 1]).empty()) --at; // before the blank lines ending the group
    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), withHeading.begin(), withHeading.end());
    return joinLines(lines);
}

std::string musicNoteWithout(const std::string& note, const MusicTrack& track) {
    std::vector<std::string> lines = splitLines(note);
    if (track.firstLine < 0 || track.lastLine >= static_cast<int>(lines.size()) || track.lastLine < track.firstLine)
        return note;
    lines.erase(lines.begin() + track.firstLine, lines.begin() + track.lastLine + 1);
    return joinLines(lines);
}

std::string musicNoteWithEdit(const std::string& note, const MusicTrack& old, const MusicTrack& updated) {
    if (old.group != updated.group || old.mood != updated.mood)
        return musicNoteWithTrack(musicNoteWithout(note, old), updated);
    std::vector<std::string> lines = splitLines(note);
    if (old.firstLine < 0 || old.lastLine >= static_cast<int>(lines.size())) return note;
    std::vector<std::string> block;
    block.push_back(itemLine(lines[static_cast<std::size_t>(old.firstLine)], 0, updated.name, updated.description));
    // Keep any other sub-bullets (notes the DM wrote), replacing the link and tags.
    bool linkDone = false;
    for (int i = old.firstLine + 1; i <= old.lastLine; ++i) {
        const std::string& line = lines[static_cast<std::size_t>(i)];
        std::string sub = trim(line);
        if (!sub.empty() && sub[0] == '-') sub = trim(sub.substr(1));
        if (lower(sub).rfind("tags:", 0) == 0) continue;
        if (!linkDone && sub.find("http") != std::string::npos) {
            block.push_back("\t- " + updated.url);
            linkDone = true;
            continue;
        }
        block.push_back(line);
    }
    if (!linkDone) block.insert(block.begin() + 1, "\t- " + updated.url);
    if (!updated.tags.empty()) block.push_back(tagsLine(updated.tags));
    lines.erase(lines.begin() + old.firstLine, lines.begin() + old.lastLine + 1);
    lines.insert(lines.begin() + old.firstLine, block.begin(), block.end());
    return joinLines(lines);
}

} // namespace dnd
