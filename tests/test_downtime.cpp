#include "test_framework.h"

#include "core/downtime.h"

TEST(downtime_round_trip_and_work) {
    std::vector<dnd::DowntimeProject> list(2);
    list[0] = {"Icarus", "Training", "Elvish | Sylvan", 10, 50, 250, true, ""};
    list[1] = {"Mira", "Scribing a spell scroll", "Fireball", 4, 5, 500, false, "Spell Scroll (Fireball)"};
    const std::string text = dnd::downtimeText(list, "Test Run");
    const auto back = dnd::parseDowntime(text);
    CHECK(back.size() == 2);
    CHECK(back[0].character == "Icarus" && back[0].detail == "Elvish / Sylvan" && back[0].daysDone == 10 &&
          back[0].daysNeeded == 50 && back[0].cost == 250 && back[0].paid);
    CHECK(back[1].item == "Spell Scroll (Fireball)" && !back[1].paid);
    auto work = back;
    const auto finished = dnd::workDowntime(work, 3);
    CHECK(finished.size() == 1 && finished[0] == 1 && work[1].daysDone == 5 && work[0].daysDone == 13);
    CHECK(dnd::workDowntime(work, 1).empty()); // a finished project isn't reported again
}

TEST(downtime_scroll_costs) {
    CHECK(dnd::spellScrollCost(3, 2014).days == 5 && dnd::spellScrollCost(3, 2014).cost == 500);
    CHECK(dnd::spellScrollCost(3, 2024).cost == 150 && dnd::spellScrollCost(9, 2024).days == 120);
    CHECK(dnd::spellScrollCost(0, 2014).cost == 15);
    CHECK(dnd::downtimeActivities().back().name == std::string("Custom"));
}

TEST(crafting_plans) {
    // Longsword, 15 gp: 2014 3 days for 8 gp of materials; 2024 2 days.
    auto p = dnd::craftingPlan("Longsword", "Melee weapon", "none", 1500, 2014);
    CHECK(p.possible && p.days == 3 && p.cost == 8 && p.tool == "Smith's Tools");
    CHECK(dnd::craftingPlan("Longsword", "Melee weapon", "none", 1500, 2024).days == 2);
    CHECK(dnd::craftingPlan("Longbow", "Ranged weapon", "", 5000, 2024).tool == "Woodcarver's Tools");
    CHECK(dnd::craftingPlan("Leather Armor", "Light armor", "none", 1000, 2024).tool == "Leatherworker's Tools");
    // Plate (1,500 gp), two crafters in 2024: 150 days split.
    CHECK(dnd::craftingPlan("Plate Armor", "Heavy armor", "none", 150000, 2024, 2).days == 75);
    // Magic: rare 2014 = 10 workweeks, 2,000 gp; a rare potion is half.
    p = dnd::craftingPlan("Cloak of Displacement", "Wondrous item", "rare", 0, 2014);
    CHECK(p.days == 50 && p.cost == 2000);
    p = dnd::craftingPlan("Potion of Superior Healing", "Potion", "rare", 0, 2024);
    CHECK(p.days == 25 && p.cost == 1000 && p.tool.find("Herbalism Kit") != std::string::npos);
    CHECK(!dnd::craftingPlan("Axe of the Dwarvish Lords", "Melee weapon", "artifact", 0, 2014).possible);
    CHECK(!dnd::craftingPlan("Mystery", "Item", "none", 0, 2014).possible);
}
