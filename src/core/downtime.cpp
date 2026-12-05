#include "core/downtime.h"

#include "core/text.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace dnd {

const std::vector<DowntimeActivity>& downtimeActivities() {
    static const std::vector<DowntimeActivity> list = {
        {"Practicing a profession", 5, 0,
         "Work at a trade: the character lives a modest lifestyle without paying for it (comfortable when "
         "they're proficient in a skill that fits the work)."},
        {"Recuperating", 3, 0,
         "At the end, a DC 15 Constitution save. On a success, end one effect that keeps the character from "
         "regaining hit points, or gain advantage on saves against one disease or poison for 24 hours."},
        {"Researching", 5, 50,
         "An Intelligence (Investigation) check, +1 for every 100 gp spent beyond the first 50 (up to +6). "
         "5 or less: nothing; 6-10: one piece of lore; 11-20: two; 21 or more: three."},
        {"Training", 50, 250,
         "Learn a language or a tool: 10 workweeks, less a number of workweeks equal to the Intelligence "
         "modifier (the days shrink by 5 for each), at 25 gp a workweek."},
        {"Carousing", 5, 10,
         "10 gp among the lower class, 50 gp the middle class, 250 gp the nobility. A Charisma (Persuasion) "
         "check: the higher it is, the more friendly contacts are made (a low roll makes a hostile one)."},
        {"Crime", 5, 25,
         "Pick a target DC (10, 15, 20 or 25) and make three checks: Dexterity (Stealth), a tool or skill "
         "for the job, and one more. The more successes, the bigger the haul; none means jail."},
        {"Pit fighting", 5, 0,
         "Three checks (Strength (Athletics), Dexterity (Acrobatics) and one of the fighter's choice) "
         "against the opponents'. Winnings grow with each success, up to 200 gp."},
        {"Religious service", 5, 0,
         "An Intelligence (Religion) or Charisma (Persuasion) check: a high roll earns favors from the "
         "temple's leaders."},
        {"Buying a magic item", 5, 100,
         "A workweek and 100 gp to find a seller; a Charisma (Persuasion) check sets how many items are on "
         "offer."},
        {"Selling a magic item", 5, 25,
         "A workweek and 25 gp to find a buyer; a Charisma (Persuasion) check sets the price offered."},
        {"Scribing a spell scroll", 1, 25,
         "The spell must be prepared or known each day, and the scribe needs proficiency in Arcana (2014) or "
         "with a Calligrapher's Supplies (2024). Time and cost depend on the spell's level."},
        {"Custom", 5, 0, "Set your own days and cost."}};
    return list;
}

ScribeCost spellScrollCost(int level, int edition) {
    static const ScribeCost k2014[] = {{1, 15},    {1, 25},     {3, 250},    {5, 500},     {10, 2500},
                                       {20, 5000}, {40, 15000}, {80, 25000}, {160, 50000}, {240, 250000}};
    static const ScribeCost k2024[] = {{1, 15},    {1, 25},     {3, 100},    {5, 150},    {10, 1000},
                                       {25, 1500}, {40, 10000}, {50, 12500}, {60, 15000}, {120, 50000}};
    const int i = std::clamp(level, 0, 9);
    return edition >= 2024 ? k2024[i] : k2014[i];
}

namespace {
std::vector<std::string> cells(const std::string& line) {
    std::vector<std::string> out;
    std::string t = trim(line);
    if (t.size() < 2 || t.front() != '|') return out;
    t = t.substr(1);
    if (!t.empty() && t.back() == '|') t.pop_back();
    std::size_t start = 0;
    while (true) {
        const auto bar = t.find('|', start);
        out.push_back(trim(t.substr(start, bar == std::string::npos ? std::string::npos : bar - start)));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return out;
}
std::string cell(std::string s) {
    std::replace(s.begin(), s.end(), '|', '/');
    std::replace(s.begin(), s.end(), '\n', ' ');
    return s;
}
} // namespace

std::vector<DowntimeProject> parseDowntime(const std::string& markdown) {
    std::vector<DowntimeProject> out;
    std::istringstream in(markdown);
    std::string line;
    while (std::getline(in, line)) {
        const auto c = cells(line);
        if (c.size() < 6 || c[0] == "Character" || c[0].find("---") != std::string::npos) continue;
        DowntimeProject p;
        p.character = c[0];
        p.activity = c[1];
        p.detail = c[2];
        // "12/50 days"
        p.daysDone = std::max(0, std::atoi(c[3].c_str()));
        if (const auto slash = c[3].find('/'); slash != std::string::npos)
            p.daysNeeded = std::max(1, std::atoi(c[3].c_str() + slash + 1));
        p.cost = std::max(0, std::atoi(c[4].c_str()));
        p.paid = toLower(c[5]) == "yes";
        if (c.size() > 6) p.item = c[6];
        if (!p.character.empty() && !p.activity.empty()) out.push_back(p);
    }
    return out;
}

std::string downtimeText(const std::vector<DowntimeProject>& projects, const std::string& campaignName) {
    std::string out = "---\ntags:\n  - dnd-toolbox/downtime\n---\n# Downtime - " + campaignName +
                      "\n\nProjects the characters work on between adventures. The app advances them as days "
                      "pass on the calendar while the party is in downtime.\n\n"
                      "| Character | Activity | Detail | Progress | Cost | Paid | Item |\n"
                      "| --- | --- | --- | --- | --- | --- | --- |\n";
    for (const auto& p : projects)
        out += "| " + cell(p.character) + " | " + cell(p.activity) + " | " + cell(p.detail) + " | " +
               std::to_string(p.daysDone) + "/" + std::to_string(p.daysNeeded) + " days | " + std::to_string(p.cost) +
               " gp | " + (p.paid ? "yes" : "no") + " | " + cell(p.item) + " |\n";
    return out;
}

std::vector<std::size_t> workDowntime(std::vector<DowntimeProject>& projects, int days) {
    std::vector<std::size_t> finished;
    if (days <= 0) return finished;
    for (std::size_t i = 0; i < projects.size(); ++i) {
        auto& p = projects[i];
        if (p.done()) continue;
        p.daysDone = std::min(p.daysNeeded, p.daysDone + days);
        if (p.done()) finished.push_back(i);
    }
    return finished;
}

} // namespace dnd
