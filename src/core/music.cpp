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
        if (toLower(sub).rfind("tags:", 0) == 0) {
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
            if (toLower(m.name) == toLower(name)) return &m;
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
    const std::string u = toLower(url);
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
        if (toLower(sub).rfind("tags:", 0) == 0) continue;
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

namespace {

std::string normalizeVaultKey(const std::string& key) {
    std::string k = trim(key);
    while (k.size() > 1 && (k.back() == '/' || k.back() == '\\')) k.pop_back();
    return k;
}

} // namespace

bool MusicUsage::isPinned(const std::string& name) const {
    return std::find(pinned.begin(), pinned.end(), name) != pinned.end();
}

int MusicUsage::playCount(const std::string& name) const {
    const auto it = plays.find(name);
    return it == plays.end() ? 0 : it->second;
}

void MusicUsage::recordPlay(const std::string& name) {
    if (!name.empty()) ++plays[name];
}

bool MusicUsage::togglePin(const std::string& name) {
    if (name.empty()) return false;
    const auto it = std::find(pinned.begin(), pinned.end(), name);
    if (it != pinned.end()) {
        pinned.erase(it);
        return false;
    }
    pinned.push_back(name);
    return true;
}

void MusicUsage::forget(const std::string& name) {
    plays.erase(name);
    pinned.erase(std::remove(pinned.begin(), pinned.end(), name), pinned.end());
}

std::vector<std::size_t> searchMusicTracks(const std::vector<MusicTrack>& tracks, const std::string& query) {
    std::vector<std::string> words;
    {
        std::string word;
        for (const char ch : toLower(query) + " ") {
            if (ch == ' ' || ch == '\t') {
                if (!word.empty()) words.push_back(word);
                word.clear();
            } else {
                word += ch;
            }
        }
    }
    if (words.empty()) return {};
    const std::string whole = toLower(trim(query));
    std::vector<std::pair<int, std::size_t>> found; // rank, index
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const MusicTrack& t = tracks[i];
        const std::string name = toLower(t.name);
        std::string all = name + "\n" + toLower(t.description) + "\n" + toLower(t.group) + "\n" + toLower(t.mood);
        for (const auto& tag : t.tags) all += "\n" + toLower(tag);
        if (!std::all_of(words.begin(), words.end(),
                         [&](const std::string& w) { return all.find(w) != std::string::npos; }))
            continue;
        const int rank = name.rfind(whole, 0) == 0 ? 0 : name.find(whole) != std::string::npos ? 1 : 2;
        found.emplace_back(rank, i);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::size_t> out;
    out.reserve(found.size());
    for (const auto& f : found) out.push_back(f.second);
    return out;
}

std::string musicCopyText(const std::string& botCommand, const std::string& url) {
    const std::string command = trim(botCommand);
    return command.empty() ? url : command + " " + url;
}

int combatMusicMood(const std::vector<MusicMood>& moods, bool boss) {
    for (std::size_t i = 0; i < moods.size(); ++i) {
        const std::string name = toLower(moods[i].name), group = toLower(moods[i].group);
        if (moods[i].tracks.empty()) continue;
        const bool isBoss = name.find("boss") != std::string::npos;
        if (boss) {
            if (isBoss) return static_cast<int>(i);
            continue;
        }
        if (isBoss) continue;
        for (const char* word : {"battle", "combat", "fight"})
            if (group.find(word) != std::string::npos || name.find(word) != std::string::npos)
                return static_cast<int>(i);
    }
    return -1;
}

MusicCue findMusicCue(const std::vector<MusicTrack>& tracks, const std::vector<MusicMood>& moods,
                      const std::string& text) {
    MusicCue cue;
    const std::string want = toLower(trim(text));
    if (want.empty()) return cue;
    for (std::size_t i = 0; i < tracks.size() && cue.track < 0; ++i)
        if (toLower(tracks[i].name) == want) cue.track = static_cast<int>(i);
    if (cue.track >= 0) return cue;
    for (std::size_t i = 0; i < moods.size() && cue.mood < 0; ++i)
        if (toLower(moods[i].name) == want || toLower(musicMoodKey(moods[i])) == want) cue.mood = static_cast<int>(i);
    return cue;
}

std::string musicMoodKey(const MusicMood& mood) {
    return mood.group.empty() ? mood.name : mood.group + " / " + mood.name;
}

MusicUsage parseMusicUsage(const std::string& json, const std::string& vaultKey) {
    MusicUsage out;
    const std::string key = normalizeVaultKey(vaultKey);
    if (key.empty() || json.empty()) return out;
    const auto root = nlohmann::json::parse(json, nullptr, false);
    if (!root.is_object() || !root.contains(key) || !root[key].is_object()) return out;
    const auto& entry = root[key];
    if (entry.contains("plays") && entry["plays"].is_object()) {
        for (const auto& [name, val] : entry["plays"].items()) {
            if (!name.empty() && val.is_number_integer()) {
                const int count = val.get<int>();
                if (count > 0) out.plays[name] = count;
            }
        }
    }
    if (entry.contains("lastMood") && entry["lastMood"].is_string())
        out.lastMood = entry["lastMood"].get<std::string>();
    if (entry.contains("pinned") && entry["pinned"].is_array()) {
        for (const auto& item : entry["pinned"]) {
            if (item.is_string()) {
                const std::string name = item.get<std::string>();
                if (!name.empty() && !out.isPinned(name)) out.pinned.push_back(name);
            }
        }
    }
    return out;
}

std::string serializeMusicUsage(const std::string& existingJson, const std::string& vaultKey, const MusicUsage& usage) {
    nlohmann::json root = nlohmann::json::object();
    if (!existingJson.empty()) {
        const auto parsed = nlohmann::json::parse(existingJson, nullptr, false);
        if (parsed.is_object()) root = parsed;
    }
    const std::string key = normalizeVaultKey(vaultKey);
    if (!key.empty()) {
        nlohmann::json plays = nlohmann::json::object();
        for (const auto& [name, count] : usage.plays)
            if (!name.empty() && count > 0) plays[name] = count;
        nlohmann::json pinned = nlohmann::json::array();
        for (const auto& name : usage.pinned)
            if (!name.empty()) pinned.push_back(name);
        if (plays.empty() && pinned.empty() && usage.lastMood.empty()) {
            root.erase(key);
        } else {
            nlohmann::json entry = nlohmann::json::object();
            if (!plays.empty()) entry["plays"] = std::move(plays);
            if (!pinned.empty()) entry["pinned"] = std::move(pinned);
            if (!usage.lastMood.empty()) entry["lastMood"] = usage.lastMood;
            root[key] = std::move(entry);
        }
    }
    return root.dump(2) + "\n";
}

std::vector<std::size_t> frequentMusicTracks(const std::vector<MusicTrack>& tracks, const MusicUsage& usage,
                                             std::size_t maxCount) {
    std::vector<std::size_t> out;
    std::vector<bool> used(tracks.size(), false);

    // Pinned tracks come first, in pin order, regardless of play count.
    for (const auto& name : usage.pinned) {
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            if (!used[i] && tracks[i].name == name) {
                used[i] = true;
                out.push_back(i);
                break;
            }
        }
    }
    if (out.size() >= maxCount) return out;

    // Then the most played remaining tracks (ties broken by note order).
    std::vector<std::size_t> candidates;
    for (std::size_t i = 0; i < tracks.size(); ++i)
        if (!used[i] && usage.playCount(tracks[i].name) > 0) candidates.push_back(i);
    std::stable_sort(candidates.begin(), candidates.end(), [&](std::size_t a, std::size_t b) {
        return usage.playCount(tracks[a].name) > usage.playCount(tracks[b].name);
    });
    for (const std::size_t idx : candidates) {
        if (out.size() >= maxCount) break;
        out.push_back(idx);
    }
    return out;
}

} // namespace dnd
