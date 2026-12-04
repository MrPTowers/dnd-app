#include "core/quests.h"

#include "core/handout.h"
#include "core/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace dnd {

namespace {

bool isStatus(const std::string& s) {
    return std::any_of(std::begin(kQuestStatuses), std::end(kQuestStatuses), [&](const char* x) { return s == x; });
}

// "Status: active", "- Status: active", "**Status:** active" -> "active" (or "").
std::string statusLine(const std::string& line) {
    std::string t = trim(line);
    if (t.rfind("- ", 0) == 0) t = trim(t.substr(2));
    t.erase(std::remove(t.begin(), t.end(), '*'), t.end());
    if (toLower(t).rfind("status:", 0) != 0) return "";
    const std::string value = toLower(trim(t.substr(7)));
    return isStatus(value) ? value : "";
}

FactionStanding parseFaction(const std::string& line) {
    FactionStanding f;
    std::string t = trim(line);
    if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0) t = trim(t.substr(2));
    const auto open = t.find("[["), close = t.find("]]");
    if (open == std::string::npos || close == std::string::npos || close < open) return f;
    f.name = t.substr(open + 2, close - open - 2);
    f.name = f.name.substr(0, f.name.find('|'));
    const std::string rest = trim(t.substr(close + 2));
    if (!rest.empty() && rest[0] == ':') f.standing = std::clamp(std::atoi(trim(rest.substr(1)).c_str()), -3, 3);
    return f;
}

// "Players: yes" -> 1, "Players: no" -> 0, anything else -> -1.
int playersLine(const std::string& line) {
    std::string t = trim(line);
    if (t.rfind("- ", 0) == 0) t = trim(t.substr(2));
    t.erase(std::remove(t.begin(), t.end(), '*'), t.end());
    if (toLower(t).rfind("players:", 0) != 0) return -1;
    const std::string value = toLower(trim(t.substr(8)));
    return value == "yes" ? 1 : value == "no" ? 0 : -1;
}

} // namespace

const char* standingLabel(int standing) {
    static const char* const labels[] = {"Hostile", "Unfriendly", "Wary", "Neutral", "Friendly", "Trusted", "Allied"};
    return labels[std::clamp(standing, -3, 3) + 3];
}

QuestLog parseQuestLog(const std::string& markdown) {
    QuestLog log;
    std::istringstream in(markdown);
    std::string line, notes;
    enum { Intro, InQuest, InFactions } where = Intro;
    bool frontMatter = false, fence = false;
    int lineNo = 0;
    auto finishQuest = [&] {
        if (where == InQuest) log.quests.back().notes = trim(notes);
        notes.clear();
    };
    while (std::getline(in, line)) {
        ++lineNo;
        const std::string t = trim(line);
        if (lineNo == 1 && t == "---")
            frontMatter = true;
        else if (frontMatter && t == "---")
            frontMatter = false;
        if (!frontMatter && t.rfind("```", 0) == 0) fence = !fence;
        const bool heading2 = !frontMatter && !fence && line.rfind("## ", 0) == 0;
        if (heading2) {
            finishQuest();
            const std::string title = trim(line.substr(3));
            if (toLower(title) == "factions") {
                where = InFactions;
            } else {
                where = InQuest;
                log.quests.push_back({title, "open", "", false});
            }
            continue;
        }
        switch (where) {
        case Intro: log.intro.append(line).append("\n"); break;
        case InQuest:
            if (const std::string s = statusLine(line); !s.empty() && log.quests.back().status == "open" &&
                                                        notes.find_first_not_of(" \n\t") == std::string::npos)
                log.quests.back().status = s;
            else if (const int shown = playersLine(line);
                     shown >= 0 && notes.find_first_not_of(" \n\t") == std::string::npos)
                log.quests.back().players = shown == 1;
            else
                notes.append(line).append("\n");
            break;
        case InFactions:
            if (auto f = parseFaction(line); !f.name.empty()) log.factions.push_back(f);
            break;
        }
    }
    finishQuest();
    log.intro = trim(log.intro);
    return log;
}

std::string questLogText(const QuestLog& log, const std::string& campaignName) {
    std::string out =
        log.intro.empty() ? "---\ntags:\n  - dnd-toolbox/quests\n---\n# Quests - " + campaignName : log.intro;
    out += "\n";
    for (const auto& q : log.quests) {
        out.append("\n## ").append(q.title).append("\nStatus: ").append(q.status).append("\n");
        if (q.players) out.append("Players: yes\n");
        if (!q.notes.empty()) out.append(q.notes).append("\n");
    }
    if (!log.factions.empty()) {
        out += "\n## Factions\n";
        for (const auto& f : log.factions) {
            const std::string sign = f.standing > 0 ? "+" : "";
            out.append("- [[")
                .append(f.name)
                .append("]]: ")
                .append(sign + std::to_string(f.standing))
                .append(" (")
                .append(standingLabel(f.standing))
                .append(")\n");
        }
    }
    return out;
}

std::string questBoardJson(const QuestLog& log) {
    nlohmann::json out = nlohmann::json::array();
    for (int pass = 0; pass < 2; ++pass) // open and active first, then done and failed
        for (const auto& q : log.quests) {
            const bool finished = q.status == "done" || q.status == "failed";
            if (!q.players || finished != (pass == 1)) continue;
            out.push_back({{"title", q.title}, {"status", q.status}, {"text", playerSafeText(q.notes)}});
        }
    return out.dump();
}

bool addPlayerQuestNote(QuestLog& log, const std::string& title, const std::string& who, const std::string& date,
                        const std::string& text) {
    std::string line = trim(text);
    std::replace(line.begin(), line.end(), '\n', ' ');
    if (line.empty()) return false;
    for (auto& q : log.quests)
        if (q.players && q.title == title) {
            if (!q.notes.empty()) q.notes += "\n";
            q.notes.append("- **").append(who).append("** (").append(date).append("): ").append(line);
            return true;
        }
    return false;
}

} // namespace dnd
