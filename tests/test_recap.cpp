#include "test_framework.h"

#include "core/recap.h"

namespace {
const char* kNote =
    "---\ndate: 2026-12-01\nsession: 4\n---\n\n## Live Notes\n\nThe party reached [[Arcas]] and met the "
    "guild.\n\n## DnD Toolbox\n\n### Combat summary\n- Rounds: 3\n- Defeated: Goblin 1, Goblin 2\n"
    "- Icarus: 10/24 HP\n- Loot: 2026-12-01 - Goblin hoard\n\n### Dice\n- 1d20: 5\n\n### Loot\n"
    "- 30 gp\n- Potion of Healing\n\n### Journey: Arcas road\n- Day 1: rain\n\n### Calendar events\n"
    "- Mutal 5: The Order marches\n\n### Session clock\n- Played: 3:00:00\n"
    "- In-game: Day 1, 1 Mutal -> Day 3, 3 Mutal\n";
}

TEST(recap_draft_from_a_session_note) {
    const std::string d = dnd::recapDraft(kNote, "Test Run", 4);
    CHECK(d.find("Previously, on Test Run... (session 4)") != std::string::npos);
    CHECK(d.find("The party reached [[Arcas]]") != std::string::npos);
    CHECK(d.find("- Defeated Goblin 1, Goblin 2") != std::string::npos);
    CHECK(d.find("- 30 gp") != std::string::npos && d.find("- Potion of Healing") != std::string::npos);
    CHECK(d.find("- Journey: Arcas road") != std::string::npos);
    CHECK(d.find("- Mutal 5: The Order marches") != std::string::npos);
    CHECK(d.find("In the world: Day 1, 1 Mutal -> Day 3, 3 Mutal") != std::string::npos);
    CHECK(d.find("1d20") == std::string::npos && d.find("10/24 HP") == std::string::npos);
}

TEST(recap_section_in_the_note) {
    std::string note = dnd::noteWithRecap(kNote, "They won.");
    CHECK(dnd::noteRecap(note) == "They won.");
    CHECK(note.find("## Recap") < note.find("## DnD Toolbox"));
    note = dnd::noteWithRecap(note, "They won, then lost.");
    CHECK(dnd::noteRecap(note) == "They won, then lost.");
    CHECK(note.find("They won.\n") == std::string::npos && note.find("### Loot") != std::string::npos);
    CHECK(dnd::noteRecap("# Plain") == "" && dnd::noteRecap(dnd::noteWithRecap("# Plain", "x")) == "x");
}

TEST(recap_session_digest) {
    std::string note = std::string(kNote);
    note.replace(note.find("session: 4"), 10,
                 "session: 4\ngame-date-start: 1-01-01 08:00\ngame-date-end: 1-01-03 18:00");
    auto d = dnd::digestSession(note);
    CHECK(d.gameStart == "1-01-01 08:00" && d.gameEnd == "1-01-03 18:00");
    CHECK(d.battles == 1 && d.loot == 2 && d.journeys == 1);
    CHECK(d.summary == "The party reached Arcas and met the guild.");
    d = dnd::digestSession(dnd::noteWithRecap(note, "### Previously\n\nThey met **Alfonse** %%a liar%%.\n\nMore."));
    CHECK(d.summary == "They met Alfonse ." || d.summary == "They met Alfonse.");
}
