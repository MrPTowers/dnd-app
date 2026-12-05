#pragma once

// Downtime run by the DM: projects per character (an activity, the days it needs, its cost), kept in the
// campaign's "DnD Toolbox/Downtime.md" as a table, worked as days pass on the calendar. Activities follow
// the 2014 Player's Handbook and Xanathar's Guide (a workweek is 5 days of downtime); spell scrolls use
// the rules of the character's edition.

#include <string>
#include <vector>

namespace dnd {

struct DowntimeActivity {
    const char* name;
    int days; // the usual length
    int cost; // gp, for the whole activity
    const char* rules;
};
// Practicing a profession, recuperating, researching, training, carousing, crime, pit fighting,
// religious service, buying and selling a magic item, scribing a spell scroll, then "Custom".
const std::vector<DowntimeActivity>& downtimeActivities();

// Scribing a spell scroll of a level (0 = cantrip): days and gp, by edition (2014 Xanathar's, 2024
// Player's Handbook).
struct ScribeCost {
    int days = 1;
    int cost = 0;
};
ScribeCost spellScrollCost(int level, int edition);

struct DowntimeProject {
    std::string character;
    std::string activity; // "Training"
    std::string detail;   // "Elvish", "Longsword"
    int daysDone = 0;
    int daysNeeded = 1;
    int cost = 0; // gp
    bool paid = false;
    std::string item; // goes into the character's inventory when it's done ("" = none)
    bool done() const { return daysDone >= daysNeeded; }
};

// The Downtime.md table, and back. Unknown lines are ignored; "|" in a cell becomes "/".
std::vector<DowntimeProject> parseDowntime(const std::string& markdown);
std::string downtimeText(const std::vector<DowntimeProject>& projects, const std::string& campaignName);

// Works every unfinished project for `days` days; returns the indices of the ones that just finished.
std::vector<std::size_t> workDowntime(std::vector<DowntimeProject>& projects, int days);

} // namespace dnd
