#include "core/recap.h"

#include "core/text.h"

#include <sstream>
#include <vector>

namespace dnd {

namespace {

struct Section {
    std::string heading; // "## Live Notes", "### Loot"
    std::vector<std::string> lines;
};

// The note split at "## " and "### " headings (the text before the first one is skipped).
std::vector<Section> sections(const std::string& text) {
    std::vector<Section> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("## ", 0) == 0 || line.rfind("### ", 0) == 0)
            out.push_back({trim(line), {}});
        else if (!out.empty())
            out.back().lines.push_back(line);
    }
    return out;
}

std::string afterPrefix(const std::string& line, const char* prefix) {
    const std::string t = trim(line);
    return t.rfind(prefix, 0) == 0 ? trim(t.substr(std::string(prefix).size())) : "";
}

// The range [start, end) of a "## <name>" section (end = the next "## " heading or the end).
bool findSection(const std::string& text, const std::string& name, std::size_t& start, std::size_t& end) {
    std::size_t pos = 0;
    start = std::string::npos;
    while (pos <= text.size()) {
        const std::size_t eol = text.find('\n', pos);
        const std::string line = trim(text.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos));
        if (start == std::string::npos) {
            if (line == "## " + name) start = pos;
        } else if (line.rfind("## ", 0) == 0) {
            end = pos;
            return true;
        }
        if (eol == std::string::npos) break;
        pos = eol + 1;
    }
    if (start == std::string::npos) return false;
    end = text.size();
    return true;
}

} // namespace

std::string recapDraft(const std::string& noteText, const std::string& campaign, int session) {
    std::string notes;
    std::vector<std::string> battles, treasure, travels, events, downtime;
    std::string time;
    bool inToolbox = false;
    for (const auto& s : sections(noteText)) {
        if (s.heading.rfind("## ", 0) == 0) inToolbox = s.heading == "## DnD Toolbox";
        if (s.heading == "## Live Notes") {
            for (const auto& l : s.lines) notes += l + "\n";
            continue;
        }
        if (!inToolbox || s.heading.rfind("### ", 0) != 0) continue;
        const std::string title = s.heading.substr(4);
        for (const auto& l : s.lines) {
            const std::string t = trim(l);
            if (t.empty()) continue;
            if (title.rfind("Combat", 0) == 0) {
                if (const std::string d = afterPrefix(t, "- Defeated:"); !d.empty() && d != "none")
                    battles.push_back("Defeated " + d);
                else if (const std::string loot = afterPrefix(t, "- Loot:"); !loot.empty())
                    treasure.push_back(loot);
            } else if (title == "Loot") {
                if (t.rfind("- ", 0) == 0) treasure.push_back(trim(t.substr(2)));
            } else if (title.rfind("Journey", 0) == 0) {
                if (travels.empty() || travels.back().rfind(title, 0) != 0) travels.push_back(title);
            } else if (title == "Calendar events") {
                if (t.rfind("- ", 0) == 0) events.push_back(trim(t.substr(2)));
            } else if (title == "Downtime") {
                if (t.rfind("- ", 0) == 0) downtime.push_back(trim(t.substr(2)));
            } else if (title == "Session clock") {
                if (const std::string g = afterPrefix(t, "- In-game:"); !g.empty()) time = g;
            }
        }
    }
    std::string out = "### Previously, on " + (campaign.empty() ? std::string("our adventure") : campaign) + "...";
    if (session > 0) out += " (session " + std::to_string(session) + ")";
    out += "\n\n";
    const std::string story = trim(notes);
    out += story.empty() ? "What happened, in a few sentences.\n" : story + "\n";
    const auto list = [&out](const char* label, const std::vector<std::string>& items) {
        if (items.empty()) return;
        out += "\n**" + std::string(label) + "**\n";
        for (const auto& i : items) out += "- " + i + "\n";
    };
    list("Battles", battles);
    list("Treasure", treasure);
    list("Travels", travels);
    list("Events", events);
    list("Downtime", downtime);
    if (!time.empty()) out += "\n*In the world: " + time + "*\n";
    return out;
}

std::string noteRecap(const std::string& noteText) {
    std::size_t start = 0, end = 0;
    if (!findSection(noteText, "Recap", start, end)) return "";
    const std::size_t body = noteText.find('\n', start);
    if (body == std::string::npos || body >= end) return "";
    return trim(noteText.substr(body + 1, end - body - 1));
}

std::string noteWithRecap(const std::string& noteText, const std::string& recap) {
    const std::string section = "## Recap\n\n" + trim(recap) + "\n\n";
    std::size_t start = 0, end = 0;
    if (findSection(noteText, "Recap", start, end)) return noteText.substr(0, start) + section + noteText.substr(end);
    if (findSection(noteText, "DnD Toolbox", start, end))
        return noteText.substr(0, start) + section + noteText.substr(start);
    std::string out = noteText;
    if (!out.empty() && out.back() != '\n') out += "\n";
    return out + "\n" + section;
}

} // namespace dnd
