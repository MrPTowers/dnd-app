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
