#include "core/link_text.h"

#include "core/rng.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace dnd {

namespace {

// A line without its end, and the end ("\n", "\r\n" or nothing).
struct Line {
    std::string text, end;
};

std::vector<Line> splitLines(const std::string& text) {
    std::vector<Line> out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t nl = text.find('\n', at);
        const std::size_t stop = nl == std::string::npos ? text.size() : nl;
        const bool cr = nl != std::string::npos && stop > at && text[stop - 1] == '\r';
        out.push_back({text.substr(at, stop - at - (cr ? 1 : 0)), nl == std::string::npos ? "" : cr ? "\r\n" : "\n"});
        at = nl == std::string::npos ? text.size() : nl + 1;
    }
    return out;
}

std::string join(const std::vector<Line>& lines) {
    std::string out;
    for (const Line& l : lines) out += l.text + l.end;
    return out;
}

bool startsWith(const std::string& text, const char* with) { return text.rfind(with, 0) == 0; }

bool isFence(const std::string& line) {
    const auto last = line.find_last_not_of(" \t");
    return last != std::string::npos && line.compare(0, last + 1, "---") == 0;
}

// The line that closes the properties, 0 when the note has none, and nullopt when what's on top can't be told.
std::optional<std::size_t> propertiesEnd(const std::vector<Line>& lines) {
    if (lines.empty() || trim(lines[0].text) != "---") return 0;
    if (!isFence(lines[0].text)) return std::nullopt; // " ---"
    std::size_t end = 1;
    while (end < lines.size() && trim(lines[end].text) != "---") ++end;
    if (end == lines.size() || !isFence(lines[end].text)) return std::nullopt;
    bool key = false, other = false;
    for (std::size_t i = 1; i < end; ++i) {
        const std::string& t = lines[i].text;
        if (trim(t).empty()) continue;
        if (t[0] == ' ' || t[0] == '\t' || t[0] == '-') { // of the key above
            other |= !key;
            continue;
        }
        if (t[0] == '#') continue;
        const auto colon = t.find(':');
        if (colon != std::string::npos && colon > 0 &&
            (colon + 1 == t.size() || t[colon + 1] == ' ' || t[colon + 1] == '\t' || t[0] == '"' || t[0] == '\''))
            key = true;
        else
            other = true;
    }
    const bool blank = std::all_of(lines.begin() + 1, lines.begin() + static_cast<std::ptrdiff_t>(end),
                                   [](const Line& l) { return trim(l.text).empty(); });
    if (other || (!key && !blank)) return std::nullopt;
    return end;
}

// Whether a link's target is a file and not a note: "Map.png", but not "St. Brenn" or "Act 1.5".
bool namesFile(const std::string& target) {
    const auto dot = target.find_last_of('.');
    return dot != std::string::npos && dot > 0 && dot + 1 < target.size() && dot + 5 >= target.size() &&
           std::isalpha(static_cast<unsigned char>(target[dot + 1])) && target.find(' ', dot) == std::string::npos &&
           toLower(target.substr(dot)) != ".md";
}

// Every [[link]] of a line.
void editWikiLinks(std::string& line, LinkPlace place, const LinkEdit& edit) {
    for (std::size_t at = 0; (at = line.find("[[", at)) != std::string::npos;) {
        const std::size_t from = at + 2, close = line.find("]]", from);
        if (close == std::string::npos) return;
        std::size_t to = std::min(close, line.find_first_of("#|", from));
        if (to < close && line[to] == '|' && to > from && line[to - 1] == '\\') --to; // "\|" in a table
        const std::string whole = line.substr(from, to - from);
        std::string target = trim(whole);
        const bool md = target.size() > 3 && toLower(target.substr(target.size() - 3)) == ".md";
        if (md) target.erase(target.size() - 3);
        at = close + 2;
        if (target.empty()) continue;
        const std::string now = edit({place, namesFile(target) ? LinkKind::File : LinkKind::Note, target});
        if (now == target) continue;
        const std::string fresh = now + (md ? ".md" : "");
        line.replace(from, whole.size(), fresh);
        at = at - whole.size() + fresh.size();
    }
}

// "key: value" of a block's line: the key in lower case and where the value starts.
std::string blockKey(const std::string& line, std::size_t& value) {
    const auto colon = line.find(':');
    if (colon == std::string::npos) return "";
    value = std::min(line.size(), line.find_first_not_of(" \t", colon + 1));
    return toLower(trim(line.substr(0, colon)));
}

// Gives the part of `line` in [from, to) to `edit`, without the spaces around it. Returns how much longer it is.
std::ptrdiff_t editPart(std::string& line, std::size_t from, std::size_t to, FileLink link, const LinkEdit& edit) {
    const std::string part = line.substr(from, to - from);
    link.target = trim(part);
    if (link.target.empty()) return 0;
    const std::string now = edit(link);
    if (now == link.target) return 0;
    line.replace(from + part.find(link.target), link.target.size(), now);
    return static_cast<std::ptrdiff_t>(now.size()) - static_cast<std::ptrdiff_t>(link.target.size());
}

// The lines of a dnd-map or dnd-route block.
void editMapBlock(std::vector<Line>& lines, std::size_t first, std::size_t last, LinkPlace place,
                  const LinkEdit& edit) {
    NoteIds ids, renamed;
    std::size_t at = 0;
    const auto idLine = [&](const std::string& line, std::size_t& bar) {
        bar = blockKey(line, at) == "id" ? line.find('|', at) : std::string::npos;
        return bar != std::string::npos;
    };
    std::size_t bar = 0;
    for (std::size_t i = first; i < last; ++i)
        if (idLine(lines[i].text, bar))
            ids[trim(lines[i].text.substr(bar + 1))] = trim(lines[i].text.substr(at, bar - at));
    const LinkEdit noted = [&](const FileLink& link) {
        FileLink known = link;
        if (const auto id = ids.find(link.target); id != ids.end()) known.id = id->second;
        std::string now = edit(known);
        if (now != link.target) renamed[link.target] = now;
        return now;
    };
    for (std::size_t i = first; i < last; ++i) {
        std::string& line = lines[i].text;
        const std::string key = blockKey(line, at);
        if (key == "map" || key == "players") {
            editPart(line, at, line.size(), {place, LinkKind::File, ""}, edit);
        } else if (key == "look") { // its name, its picture, the players'
            for (std::size_t from = line.find('|', at); from != std::string::npos;) {
                const std::size_t to = std::min(line.size(), line.find('|', from + 1));
                const auto end = static_cast<std::size_t>(
                    static_cast<std::ptrdiff_t>(to) + editPart(line, from + 1, to, {place, LinkKind::File, ""}, edit));
                from = end < line.size() ? end : std::string::npos;
            }
        } else if (key == "town") {
            editPart(line, at, line.size(), {place, LinkKind::Note, ""}, noted);
        } else if (key == "stops") {
            for (std::size_t from = at; from <= line.size();) {
                const std::size_t to = std::min(line.size(), line.find(';', from));
                from = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(to) +
                                                editPart(line, from, to, {place, LinkKind::Note, ""}, noted)) +
                       1;
            }
        } else if (key == "place") { // name | x,y | note | number | city map | battle maps
            std::vector<std::size_t> bars;
            for (std::size_t b = line.find('|', at); b != std::string::npos; b = line.find('|', b + 1))
                bars.push_back(b);
            const std::size_t n = bars.size();
            // From the end, so that the places before stay right.
            for (std::size_t b = n; b-- > 3;)
                editPart(line, bars[b] + 1, b + 1 < n ? bars[b + 1] : line.size(),
                         {place, b == 3 ? LinkKind::File : LinkKind::BattleMap, ""}, edit);
            if (n >= 2) editPart(line, bars[1] + 1, n > 2 ? bars[2] : line.size(), {place, LinkKind::Note, ""}, noted);
        }
    }
    for (std::size_t i = first; i < last && !renamed.empty(); ++i)
        if (idLine(lines[i].text, bar))
            if (const auto now = renamed.find(trim(lines[i].text.substr(bar + 1))); now != renamed.end())
                lines[i].text = lines[i].text.substr(0, bar + 1) + " " + now->second;
}

void editLeafletBlock(std::vector<Line>& lines, std::size_t first, std::size_t last, const LinkEdit& edit) {
    std::size_t at = 0;
    for (std::size_t i = first; i < last; ++i) {
        std::string& line = lines[i].text;
        const std::string key = blockKey(line, at);
        if (key != "marker" && key != "image") continue;
        if (line.find("[[", at) != std::string::npos) {
            editWikiLinks(line, LinkPlace::Leaflet, edit);
        } else if (key == "image") {
            editPart(line, at, line.size(), {LinkPlace::Leaflet, LinkKind::File, ""}, edit);
        } else { // type, lat, long, note
            std::size_t comma = at;
            for (int n = 0; n < 3 && comma != std::string::npos; ++n) comma = line.find(',', comma + (n ? 1 : 0));
            if (comma == std::string::npos) continue;
            editPart(line, comma + 1, std::min(line.size(), line.find(',', comma + 1)),
                     {LinkPlace::Leaflet, LinkKind::Note, ""}, edit);
        }
    }
}

std::string folderPart(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash);
}

std::vector<std::string> components(const std::string& path) {
    std::vector<std::string> out;
    for (std::size_t from = 0; from <= path.size();) {
        const std::size_t to = std::min(path.size(), path.find('/', from));
        out.push_back(path.substr(from, to - from));
        from = to + 1;
    }
    return out;
}

// "a/b/../c/./d" -> "a/c/d"
std::string normalizePath(const std::string& path) {
    std::vector<std::string> out;
    for (const auto& part : components(path)) {
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (!out.empty()) out.pop_back();
            continue;
        }
        out.push_back(part);
    }
    std::string joined;
    for (const auto& part : out) joined += (joined.empty() ? "" : "/") + part;
    return joined;
}

// Relative path from folder `from` to vault path `to`.
std::string relativePath(const std::string& from, const std::string& to) {
    const auto a = from.empty() ? std::vector<std::string>{} : components(from);
    const auto b = components(to);
    std::size_t common = 0;
    while (common < a.size() && common + 1 < b.size() && a[common] == b[common]) ++common;
    std::string rel;
    for (std::size_t i = common; i < a.size(); ++i) rel += "../";
    for (std::size_t i = common; i < b.size(); ++i) rel += b[i] + (i + 1 < b.size() ? "/" : "");
    return rel;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            const int v = std::stoi(s.substr(i + 1, 2), nullptr, 16);
            out += static_cast<char>(v);
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string urlEncodeSpaces(const std::string& s) {
    std::string out;
    for (char c : s) out += c == ' ' ? std::string("%20") : std::string(1, c);
    return out;
}

const std::string* lookupMoved(const std::map<std::string, std::string>& moved, const std::string& path) {
    for (const auto& [from, to] : moved)
        if (equalsIgnoreCase(from, path)) return &to;
    return nullptr;
}

constexpr const char* kWorldMapStart = "DND-WORLDMAP 1\n"; // world_map_file.cpp writes it

// The first line's JSON: where it starts and ends.
bool worldMapHead(const std::string& bytes, std::size_t& from, std::size_t& to) {
    if (!startsWith(bytes, kWorldMapStart)) return false;
    from = std::string(kWorldMapStart).size();
    to = std::min(bytes.size(), bytes.find('\n', from));
    return from < to;
}

} // namespace

std::string newNoteId(Rng& rng) {
    static const std::string kLetters = "abcdefghijklmnopqrstuvwxyz0123456789";
    std::string id;
    for (int i = 0; i < 8; ++i) id += kLetters[static_cast<std::size_t>(rng.uniform(0, i == 0 ? 25 : 35))];
    return id;
}

bool validNoteId(const std::string& id) {
    return id.size() == 8 && id[0] >= 'a' && id[0] <= 'z' &&
           std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); });
}

std::optional<std::string> withNoteId(const std::string& text, const std::string& id) {
    if (startsWith(text, "\xEF\xBB\xBF") || startsWith(text, "\xFF\xFE") || startsWith(text, "\xFE\xFF") ||
        text.find('\0') != std::string::npos)
        return std::nullopt;
    std::vector<Line> lines = splitLines(text);
    const auto end = propertiesEnd(lines);
    if (!end) return std::nullopt;
    const std::string property = std::string(kNoteIdKey) + ": " + id;
    const std::string nl = lines.empty() || lines[0].end.empty() ? "\n" : lines[0].end;
    if (*end == 0) return "---" + nl + property + nl + "---" + nl + text;
    for (std::size_t i = 1; i < *end; ++i)
        if (startsWith(lines[i].text, (std::string(kNoteIdKey) + ":").c_str())) {
            if (lines[i].text != property) lines[i].text = property;
            return join(lines);
        }
    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(*end), {property, nl});
    return join(lines);
}

std::string editNoteLinks(const std::string& text, const LinkEdit& edit) {
    if (text.find("[[") == std::string::npos && text.find("```") == std::string::npos &&
        text.find("~~~leaflet") == std::string::npos)
        return text;
    std::vector<Line> lines = splitLines(text);
    const std::size_t top = propertiesEnd(lines).value_or(0);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string t = trim(lines[i].text);
        const bool leaflet = startsWith(t, "```leaflet") || startsWith(t, "~~~leaflet");
        if ((top == 0 || i > top) && (startsWith(t, "```") || leaflet)) {
            std::size_t close = i + 1;
            while (close < lines.size() && !startsWith(trim(lines[close].text), "```") &&
                   !(leaflet && startsWith(trim(lines[close].text), "~~~")))
                ++close;
            if (leaflet)
                editLeafletBlock(lines, i + 1, close, edit);
            else if (startsWith(t, "```dnd-map"))
                editMapBlock(lines, i + 1, close, LinkPlace::Map, edit);
            else if (startsWith(t, "```dnd-route"))
                editMapBlock(lines, i + 1, close, LinkPlace::Route, edit);
            i = close;
            continue;
        }
        editWikiLinks(lines[i].text, i < top ? LinkPlace::Property : LinkPlace::Text, edit);
    }
    return join(lines);
}

std::string editWorldMapLinks(const std::string& bytes, const LinkEdit& edit) {
    std::size_t from = 0, to = 0;
    if (!worldMapHead(bytes, from, to)) return bytes;
    auto head = nlohmann::json::parse(bytes.begin() + static_cast<std::ptrdiff_t>(from),
                                      bytes.begin() + static_cast<std::ptrdiff_t>(to), nullptr, false);
    if (!head.is_object()) return bytes;
    nlohmann::json ids = head.contains("ids") && head["ids"].is_object() ? head["ids"] : nlohmann::json::object();
    const nlohmann::json was = ids;
    bool changed = false;
    const auto one = [&](nlohmann::json& in, const char* key, LinkKind kind) {
        const auto it = in.find(key);
        if (it == in.end() || !it->is_string() || it->get_ref<const std::string&>().empty()) return;
        FileLink link{LinkPlace::WorldMap, kind, it->get<std::string>()};
        if (const auto id = was.find(link.target); kind == LinkKind::Note && id != was.end() && id->is_string())
            link.id = id->get<std::string>();
        const std::string now = edit(link);
        if (now == link.target) return;
        changed = true;
        *it = now;
        if (kind != LinkKind::Note || link.id.empty()) return;
        ids.erase(link.target);
        ids[now] = link.id;
    };
    one(head, "image", LinkKind::OwnFile);
    one(head, "playersImage", LinkKind::OwnFile);
    one(head, "note", LinkKind::NotePath);
    one(head, "town", LinkKind::Note);
    one(head, "partOf", LinkKind::File);
    if (head.contains("guide") && head["guide"].is_object()) one(head["guide"], "image", LinkKind::Beside);
    for (const char* list : {"stamps", "labels", "regions", "placed", "parts", "looks"}) {
        const auto it = head.find(list);
        if (it == head.end() || !it->is_array()) continue;
        for (auto& j : *it) {
            if (!j.is_object()) continue;
            if (std::string(list) == "looks") {
                one(j, "image", LinkKind::OwnFile);
                one(j, "players", LinkKind::OwnFile);
                continue;
            }
            one(j, "note", LinkKind::Note);
            one(j, "city", LinkKind::File);
            one(j, "map", LinkKind::File);
            if (const auto battles = j.find("battles"); battles != j.end() && battles->is_array())
                for (auto& b : *battles) {
                    if (!b.is_string()) continue;
                    const std::string now = edit({LinkPlace::WorldMap, LinkKind::BattleMap, b.get<std::string>()});
                    changed = changed || now != b.get_ref<const std::string&>();
                    b = now;
                }
        }
    }
    if (!changed) return bytes;
    if (!ids.empty()) head["ids"] = ids;
    return bytes.substr(0, from) + head.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) +
           bytes.substr(to);
}

std::string moveMarkdownLinks(const std::string& text, const std::string& oldPath, const std::string& newPath,
                              const std::map<std::string, std::string>& moved, int* changes) {
    const std::string oldFolder = folderPart(oldPath), newFolder = folderPart(newPath);
    if (text.find("](") == std::string::npos) return text;
    std::vector<Line> lines = splitLines(text);
    bool fence = false;
    for (Line& l : lines) {
        if (startsWith(trim(l.text), "```")) {
            fence = !fence;
            continue;
        }
        if (fence) continue;
        std::string& line = l.text;
        for (std::size_t at = 0; (at = line.find("](", at)) != std::string::npos;) {
            const std::size_t from = at + 2, close = line.find(')', from);
            if (close == std::string::npos) break;
            const std::string url = line.substr(from, close - from);
            at = close + 1;
            if (url.empty() || url[0] == '#' || url.find("://") != std::string::npos || startsWith(url, "mailto:"))
                continue;
            const std::size_t hash = std::min(url.size(), url.find('#'));
            const std::string raw = url.substr(0, hash), decoded = urlDecode(raw);
            const bool top = !decoded.empty() && decoded[0] == '/';
            const std::string resolved =
                normalizePath(top                 ? decoded.substr(1)
                              : oldFolder.empty() ? decoded
                                                  : std::string(oldFolder).append("/") + decoded);
            const std::string* to = lookupMoved(moved, resolved);
            if (!to && (oldPath == newPath || top)) continue;
            const std::string target = to ? *to : resolved;
            std::string fresh = top ? "/" + target : relativePath(newFolder, target);
            if (raw.find("%20") != std::string::npos) fresh = urlEncodeSpaces(fresh);
            fresh += url.substr(hash);
            if (fresh == url) continue;
            line.replace(from, url.size(), fresh);
            at = from + fresh.size() + 1;
            if (changes) ++*changes;
        }
    }
    return join(lines);
}

std::vector<FileLink> noteBlockLinks(const std::string& text) {
    std::vector<FileLink> out;
    if (text.find("```dnd-") == std::string::npos && text.find("leaflet") == std::string::npos) return out;
    editNoteLinks(text, [&](const FileLink& link) {
        if (link.place != LinkPlace::Text && link.place != LinkPlace::Property) out.push_back(link);
        return link.target;
    });
    return out;
}

std::vector<FileLink> worldMapLinks(const std::string& bytes) {
    std::vector<FileLink> out;
    editWorldMapLinks(bytes, [&](const FileLink& link) {
        out.push_back(link);
        return link.target;
    });
    return out;
}

} // namespace dnd
