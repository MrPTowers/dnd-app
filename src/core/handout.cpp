#include "core/handout.h"

#include "core/map_route.h"
#include "core/note.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <filesystem>
#include <random>
#include <sstream>
#include <utility>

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

namespace {
// "## DM notes" (any case, trailing spaces) -> true for that heading.
bool isSectionHeading(const std::string& line, const std::string& heading) {
    std::string t = trim(line);
    if (t.rfind("## ", 0) != 0) return false;
    return toLower(trim(t.substr(3))) == toLower(heading);
}
bool isTopHeading(const std::string& line) { // a level 1 or 2 heading ends a section
    return line.rfind("# ", 0) == 0 || line.rfind("## ", 0) == 0;
}
// The section's lines [begin, end) in `lines`; begin = the heading's index, npos when missing.
std::pair<std::size_t, std::size_t> sectionRange(const std::vector<std::string>& lines, const std::string& heading) {
    bool fence = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (trim(lines[i]).rfind("```", 0) == 0) fence = !fence;
        if (fence || !isSectionHeading(lines[i], heading)) continue;
        std::size_t end = i + 1;
        bool inner = false;
        for (; end < lines.size(); ++end) {
            if (trim(lines[end]).rfind("```", 0) == 0) inner = !inner;
            if (!inner && isTopHeading(lines[end])) break;
        }
        return {i, end};
    }
    return {std::string::npos, std::string::npos};
}
std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}
} // namespace

std::string noteSection(const std::string& markdown, const std::string& heading) {
    const auto lines = splitLines(markdown);
    const auto [begin, end] = sectionRange(lines, heading);
    if (begin == std::string::npos) return "";
    std::string out;
    for (std::size_t i = begin + 1; i < end; ++i) out += lines[i] + "\n";
    return trim(out);
}

std::string withNoteSection(const std::string& markdown, const std::string& heading, const std::string& body) {
    auto lines = splitLines(markdown);
    const std::string text = trim(body);
    std::vector<std::string> section;
    if (!text.empty()) {
        section.push_back("## " + heading);
        for (const auto& l : splitLines(text)) section.push_back(l);
    }
    const auto [begin, end] = sectionRange(lines, heading);
    if (begin != std::string::npos) {
        if (!section.empty() && end < lines.size()) section.emplace_back(""); // a blank line before the next heading
        std::size_t to = end;
        // Removing it: take the blank lines before it too.
        std::size_t from = begin;
        if (section.empty())
            while (from > 0 && trim(lines[from - 1]).empty()) --from;
        lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(from), lines.begin() + static_cast<std::ptrdiff_t>(to));
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(from), section.begin(), section.end());
    } else if (!section.empty()) {
        while (!lines.empty() && trim(lines.back()).empty()) lines.pop_back();
        if (!lines.empty()) lines.emplace_back("");
        lines.insert(lines.end(), section.begin(), section.end());
    }
    std::string out;
    for (const auto& l : lines) out += l + "\n";
    return out;
}

std::string pictureTitle(const std::string& path) {
    std::string title = std::filesystem::u8path(path).stem().u8string();
    const std::string mark = " (players)";
    if (title.size() > mark.size() && title.compare(title.size() - mark.size(), mark.size(), mark) == 0)
        title.resize(title.size() - mark.size());
    const std::string inLook = ", players)"; // "Testburg (winter night, players)" (#264)
    if (title.size() > inLook.size() && title.compare(title.size() - inLook.size(), inLook.size(), inLook) == 0)
        title.replace(title.size() - inLook.size(), inLook.size(), ")");
    return title;
}

std::string playerSafeText(const std::string& markdown, const std::string& title) {
    const std::string body =
        plainLinks(stripComments(withNoteSection(Note::parse(markdown).body, kDmNotesHeading, "")));
    std::istringstream in(body);
    std::string out, line;
    int blank = 0;
    bool first = true, block = false;
    while (std::getline(in, line)) {
        // A map's data and what's hidden on it (#263) aren't for players.
        if (block || trim(line).rfind("```dnd-map", 0) == 0) {
            block = !block || trim(line).rfind("```", 0) != 0;
            continue;
        }
        if (line.find(kHiddenMark) != std::string::npos) continue;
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

std::string newHandoutId() {
    static const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";
    std::random_device rd;
    std::uniform_int_distribution<int> pick(0, 30);
    std::string id;
    for (int i = 0; i < 10; ++i) id.push_back(alphabet[pick(rd)]);
    return id;
}

bool handoutVisibleTo(const Handout& h, const std::string& character) {
    if (h.players.empty()) return true;
    for (const auto& p : h.players)
        if (!character.empty() && toLower(p) == toLower(character)) return true;
    return false;
}

std::string handoutAudience(const Handout& h) {
    if (h.players.empty()) return "Everyone";
    std::string out;
    for (const auto& p : h.players) out += (out.empty() ? "" : ", ") + p;
    return out;
}

Handout* findNoteHandout(std::vector<Handout>& list, const std::string& notePath) {
    if (notePath.empty()) return nullptr;
    for (auto& h : list)
        if (h.note == notePath) return &h;
    return nullptr;
}

std::string handoutsToJson(const std::vector<Handout>& list) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& h : list)
        arr.push_back({{"id", h.id},
                       {"title", h.title},
                       {"text", h.text},
                       {"note", h.note},
                       {"image", h.image},
                       {"players", h.players},
                       {"revealed", h.revealed},
                       {"shown", h.shown}});
    return nlohmann::json{{"version", 1}, {"handouts", arr}}.dump(2) + "\n";
}

std::vector<Handout> handoutsFromJson(const std::string& json) {
    std::vector<Handout> out;
    const auto j = nlohmann::json::parse(json, nullptr, false);
    if (!j.is_object() || !j.contains("handouts") || !j["handouts"].is_array()) return out;
    for (const auto& e : j["handouts"]) {
        if (!e.is_object()) continue;
        Handout h;
        h.id = e.value("id", std::string());
        h.title = e.value("title", std::string());
        h.text = e.value("text", std::string());
        h.note = e.value("note", std::string());
        h.image = e.value("image", std::string());
        if (e.contains("players") && e["players"].is_array())
            for (const auto& p : e["players"])
                if (p.is_string() && !p.get<std::string>().empty()) h.players.push_back(p.get<std::string>());
        h.revealed = e.value("revealed", std::string());
        h.shown = e.value("shown", 0LL);
        if (h.id.empty()) h.id = newHandoutId();
        if (!h.title.empty()) out.push_back(std::move(h));
    }
    return out;
}

std::string handoutsPageJson(const std::vector<Handout>& list, const std::string& character, bool images) {
    nlohmann::json arr = nlohmann::json::array();
    for (auto it = list.rbegin(); it != list.rend(); ++it) {
        const Handout& h = *it;
        if (character.empty() ? !h.players.empty() : !handoutVisibleTo(h, character)) continue;
        arr.push_back({{"id", h.id},
                       {"title", h.title},
                       {"text", h.text},
                       {"image", images && !h.image.empty()},
                       {"picture", !h.image.empty()},
                       {"revealed", h.revealed},
                       {"shown", h.shown}});
    }
    return arr.dump();
}

std::string withJsonField(const std::string& object, const std::string& key, const std::string& value) {
    const auto end = object.find_last_of('}');
    if (end == std::string::npos) return object;
    const auto start = object.find('{');
    bool empty = true;
    for (auto i = start + 1; i < end; ++i)
        if (!std::isspace(static_cast<unsigned char>(object[i]))) empty = false;
    return object.substr(0, end) + (empty ? "" : ",") + nlohmann::json(key).dump() + ":" + value + object.substr(end);
}

} // namespace dnd
