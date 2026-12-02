#include "core/quests.h"

#include "core/text.h"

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
                log.quests.push_back({title, "open", ""});
            }
            continue;
        }
        switch (where) {
        case Intro: log.intro.append(line).append("\n"); break;
        case InQuest:
            if (const std::string s = statusLine(line); !s.empty() && log.quests.back().status == "open" &&
                                                        notes.find_first_not_of(" \n\t") == std::string::npos)
                log.quests.back().status = s;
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

} // namespace dnd
