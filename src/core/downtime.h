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

// Crafting an item by the rules of an edition. Mundane items: 2014 (Player's Handbook) progress of 5 gp a
// day, 2024 (Player's Handbook) one day per 10 gp of price; both cost half the price in materials. Magic
// items by rarity: 2014 (Xanathar's) 1, 2, 10, 25 or 50 workweeks for 50, 200, 2,000, 20,000 or 100,000 gp;
// 2024 (Dungeon Master's Guide) 5, 10, 50, 125 or 250 days for the same gold. Consumables (potions,
// scrolls, ammunition) take half the time and cost. Several crafters split the days.
struct CraftingPlan {
    bool possible = true; // false: no price or rarity to go by (set it by hand)
    int days = 1;
    int cost = 0;     // gp
    std::string tool; // what the crafter needs ("Smith's Tools", "Arcana proficiency and Herbalism Kit")
    std::string note; // how it was worked out
};
// rarity "" or "none" for mundane items; priceCp is the item's price in copper; type is the 5etools
// type text ("Melee weapon", "Light armor", "Potion", "Wondrous item").
CraftingPlan craftingPlan(const std::string& name, const std::string& type, const std::string& rarity, int priceCp,
                          int edition, int crafters = 1);
struct RefEntry;
CraftingPlan craftingPlanFor(const RefEntry& item, int edition, int crafters = 1); // from a 5etools item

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
