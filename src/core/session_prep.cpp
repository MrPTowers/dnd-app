#include "core/session_prep.h"

#include "core/note.h"
#include "core/text.h"
#include "core/vault.h"

#include "core/campaign.h"

#include <algorithm>
#include <optional>
#include <sstream>

namespace dnd {

static std::string sceneText(const Scene& scene, int level = 2);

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

namespace {

struct SceneLayout {
    std::vector<std::string> lines;
    std::size_t bodyStart = 0;                               // first line after the frontmatter
    std::size_t sectionStart = 0;                            // tonight's heading line (or bodyStart without headings)
    std::size_t sectionEnd = 0;                              // one past tonight's last line
    int top = 0;                                             // tonight's heading level (0 = no headings)
    std::vector<std::pair<std::size_t, std::size_t>> scenes; // [start, end) of each scene section
};

bool sceneHeading(const std::string& line, int level, std::string* title) {
    if (headingLevel(line) != level) return false;
    const std::string text = trim(line.substr(static_cast<std::size_t>(level)));
    if (toLower(text).rfind("scene:", 0) != 0) return false;
    if (title) *title = trim(text.substr(6));
    return true;
}

SceneLayout sceneLayout(const std::string& noteText) {
    SceneLayout l;
    std::istringstream in(noteText);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        l.lines.push_back(line);
    }
    if (!l.lines.empty() && trim(l.lines[0]) == "---")
        for (std::size_t i = 1; i < l.lines.size(); ++i)
            if (trim(l.lines[i]) == "---") {
                l.bodyStart = i + 1;
                break;
            }
    bool fence = false;
    for (std::size_t i = l.bodyStart; i < l.lines.size(); ++i) {
        if (trim(l.lines[i]).rfind("```", 0) == 0) fence = !fence;
        const int level = fence ? 0 : headingLevel(l.lines[i]);
        if (level > 0 && (l.top == 0 || level < l.top)) l.top = level;
    }
    l.sectionStart = l.bodyStart;
    fence = false;
    if (l.top > 0)
        for (std::size_t i = l.bodyStart; i < l.lines.size(); ++i) {
            if (trim(l.lines[i]).rfind("```", 0) == 0) fence = !fence;
            if (!fence && headingLevel(l.lines[i]) == l.top) l.sectionStart = i;
        }
    l.sectionEnd = l.lines.size();
    const int level = l.top > 0 ? l.top + 1 : 2;
    fence = false;
    for (std::size_t i = l.sectionStart; i < l.sectionEnd; ++i) {
        if (trim(l.lines[i]).rfind("```", 0) == 0) fence = !fence;
        if (fence) continue;
        if (!l.scenes.empty() && l.scenes.back().second == 0) {
            const int h = headingLevel(l.lines[i]);
            if (h > 0 && h <= level) l.scenes.back().second = i;
        }
        if (sceneHeading(l.lines[i], level, nullptr)) l.scenes.emplace_back(i, 0);
    }
    if (!l.scenes.empty() && l.scenes.back().second == 0) l.scenes.back().second = l.sectionEnd;
    return l;
}

// "Encounter: x", "- Encounter: x", "**Encounter:** x" -> "x" for `key` ("encounter"), else nullopt.
std::optional<std::string> keyLine(const std::string& line, const std::string& key) {
    std::string t = trim(line);
    if (t.rfind("- ", 0) == 0) t = trim(t.substr(2));
    t.erase(std::remove(t.begin(), t.end(), '*'), t.end());
    if (toLower(t).rfind(key + ":", 0) != 0) return std::nullopt;
    return trim(t.substr(key.size() + 1));
}

} // namespace

std::vector<Scene> parseScenes(const std::string& noteText) {
    const SceneLayout l = sceneLayout(noteText);
    const int level = l.top > 0 ? l.top + 1 : 2;
    std::vector<Scene> out;
    for (const auto& [start, end] : l.scenes) {
        Scene scene;
        sceneHeading(l.lines[start], level, &scene.title);
        std::string notes;
        for (std::size_t i = start + 1; i < end; ++i) {
            const std::string& line = l.lines[i];
            if (auto v = keyLine(line, "status"))
                scene.done = toLower(*v) == "done";
            else if (auto e = keyLine(line, "encounter"))
                scene.encounter = wikilinkTarget(*e);
            else if (auto m = keyLine(line, "music"))
                scene.music = *m;
            else if (auto a = keyLine(line, "ambience"))
                scene.ambience = *a;
            else if (auto o = keyLine(line, "loot"))
                scene.loot = *o;
            else
                notes.append(line).append("\n");
        }
        scene.notes = trim(notes);
        out.push_back(std::move(scene));
    }
    return out;
}

std::string sceneText(const Scene& scene, int level) {
    std::string out(static_cast<std::size_t>(level), '#');
    out.append(" Scene: ").append(scene.title.empty() ? "Untitled" : scene.title).append("\n");
    if (scene.done) out += "Status: done\n";
    if (!scene.encounter.empty()) out.append("Encounter: ").append(scene.encounter).append("\n");
    if (!scene.music.empty()) out.append("Music: ").append(scene.music).append("\n");
    if (!scene.ambience.empty()) out.append("Ambience: ").append(scene.ambience).append("\n");
    if (!scene.loot.empty()) out.append("Loot: ").append(scene.loot).append("\n");
    if (!scene.notes.empty()) out.append(scene.notes).append("\n");
    return out;
}

std::string withScenes(const std::string& noteText, const std::vector<Scene>& scenes) {
    SceneLayout l = sceneLayout(noteText);
    if (l.top == 0) { // no sections yet: tonight becomes "# Session 1"
        l.lines.insert(l.lines.begin() + static_cast<std::ptrdiff_t>(l.bodyStart), "# Session 1");
        l = sceneLayout([&] {
            std::string t;
            for (const auto& line : l.lines) t.append(line).append("\n");
            return t;
        }());
    }
    const int level = l.top + 1;
    std::string block;
    for (const auto& scene : scenes) block.append("\n").append(sceneText(scene, level));
    // Lines before the first scene, the scenes, then whatever wasn't a scene after it.
    const std::size_t insertAt = l.scenes.empty() ? l.sectionEnd : l.scenes.front().first;
    std::string out;
    auto inScene = [&](std::size_t i) {
        return std::any_of(l.scenes.begin(), l.scenes.end(),
                           [i](const auto& r) { return i >= r.first && i < r.second; });
    };
    std::size_t before = insertAt; // drop blank lines right before the scenes (the block brings its own)
    while (before > l.sectionStart + 1 && trim(l.lines[before - 1]).empty()) --before;
    for (std::size_t i = 0; i < before; ++i) out.append(l.lines[i]).append("\n");
    out += block;
    bool rest = false;
    for (std::size_t i = insertAt; i < l.lines.size(); ++i) {
        if (inScene(i)) continue;
        if (!rest) {
            if (trim(l.lines[i]).empty()) continue;
            out += "\n";
            rest = true;
        }
        out.append(l.lines[i]).append("\n");
    }
    return out;
}

} // namespace dnd
