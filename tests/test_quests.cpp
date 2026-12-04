#include "core/quests.h"
#include "test_framework.h"

TEST(quest_log_parse_and_write) {
    const std::string note = "---\ntags:\n  - dnd-toolbox/quests\n---\n# Quests\n\nKept by the DM.\n\n"
                             "## The bridge to Resdayn\nStatus: active\nOffered by [[Alfonse Vesper]].\n\n"
                             "## Find Leif's mentor\n**Status:** Done\n\n"
                             "## Loose end\nNo status line here.\n## Not a heading inside\n```\n## code\n```\n"
                             "## Factions\n- [[Adventurer's Guild]]: +2 (Trusted)\n- [[Order of the Abyss|Abyss]]: -5\n"
                             "- not a faction\n";
    const auto log = dnd::parseQuestLog(note);
    CHECK(log.intro.find("Kept by the DM.") != std::string::npos);
    CHECK(log.quests.size() == 4);
    CHECK(log.quests[0].status == "active");
    CHECK(log.quests[0].notes == "Offered by [[Alfonse Vesper]].");
    CHECK(log.quests[1].status == "done");
    CHECK(log.quests[2].status == "open");
    CHECK(log.quests[3].notes.find("## code") != std::string::npos);
    CHECK(log.factions.size() == 2);
    CHECK(log.factions[0].standing == 2);
    CHECK(log.factions[1].name == "Order of the Abyss");
    CHECK(log.factions[1].standing == -3);

    const std::string text = dnd::questLogText(log, "Test");
    CHECK(text.find("- [[Order of the Abyss]]: -3 (Hostile)") != std::string::npos);
    const auto again = dnd::parseQuestLog(text);
    CHECK(again.quests.size() == 4);
    CHECK(again.quests[1].status == "done");
    CHECK(again.quests[0].notes == log.quests[0].notes);
    CHECK(again.factions.size() == 2);
    CHECK(dnd::questLogText(again, "Test") == text);

    const std::string fresh = dnd::questLogText({}, "Test Run");
    CHECK(fresh.find("# Quests - Test Run") != std::string::npos);
    CHECK(std::string(dnd::standingLabel(0)) == "Neutral");
}

TEST(quest_board_for_players) {
    const std::string note = "# Quests\n\n## The bridge\nStatus: active\nPlayers: yes\nOffered by [[Alfonse]]. "
                             "%%He lies.%%\n\n## Secret plot\nStatus: open\nThe cult.\n\n## Old job\nStatus: done\n"
                             "Players: yes\nPaid.\n";
    dnd::QuestLog log = dnd::parseQuestLog(note);
    CHECK(log.quests.size() == 3);
    CHECK(log.quests[0].players && !log.quests[1].players && log.quests[2].players);
    CHECK(log.quests[0].notes.find("Players") == std::string::npos);
    const std::string board = dnd::questBoardJson(log);
    CHECK(board.find("Secret plot") == std::string::npos);
    CHECK(board.find("He lies") == std::string::npos);
    CHECK(board.find("Offered by Alfonse.") != std::string::npos);
    CHECK(board.find("The bridge") < board.find("Old job")); // open ones first
    CHECK(dnd::questLogText(log, "X").find("Players: yes") != std::string::npos);

    CHECK(!dnd::addPlayerQuestNote(log, "Secret plot", "Icarus", "2026-12-04", "hm"));
    CHECK(!dnd::addPlayerQuestNote(log, "The bridge", "Icarus", "2026-12-04", "  "));
    CHECK(dnd::addPlayerQuestNote(log, "The bridge", "Icarus", "2026-12-04", "Ask the\nferryman"));
    CHECK(log.quests[0].notes.find("- **Icarus** (2026-12-04): Ask the ferryman") != std::string::npos);
    const dnd::QuestLog again = dnd::parseQuestLog(dnd::questLogText(log, "X"));
    CHECK(again.quests[0].players && again.quests[0].notes == log.quests[0].notes);
}
