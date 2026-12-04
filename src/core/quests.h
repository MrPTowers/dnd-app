#pragma once

// Quest log: one note per campaign (<campaign>/Quests.md) with a "##" section per quest and a
// "## Factions" section with the party's standing with each faction (group notes):
//
//   ## The bridge to Resdayn
//   Status: active
//   Players: yes        (on the players' quest board; DM-only %% comments %% stay hidden)
//   Offered by [[Alfonse Vesper]] in [[Arcas]]. 500 gp each.
//
//   ## Factions
//   - [[Adventurer's Guild]]: +1 (Friendly)

#include <string>
#include <vector>

namespace dnd {

inline constexpr const char* kQuestStatuses[] = {"open", "active", "done", "failed"};

struct Quest {
    std::string title;
    std::string status = "open"; // one of kQuestStatuses
    std::string notes;           // the rest of the section, as written
    bool players = false;        // on the players' quest board
};

struct FactionStanding {
    std::string name; // link target of the group note
    int standing = 0; // -3 (hostile) .. +3 (allied)
};

struct QuestLog {
    std::string intro; // everything before the first "##" (properties, title, text)
    std::vector<Quest> quests;
    std::vector<FactionStanding> factions;
};

QuestLog parseQuestLog(const std::string& markdown);
std::string questLogText(const QuestLog& log, const std::string& campaignName);

// The players' quest board: the quests shown to them, open and active first, as
// [{"title","status","text"}] with player-safe text (no %% comments %%, links as plain text).
std::string questBoardJson(const QuestLog& log);
// A player's note under a quest: "- **Icarus** (2026-12-04): text" at the end of its notes. False if
// there's no such quest shown to players.
bool addPlayerQuestNote(QuestLog& log, const std::string& title, const std::string& who, const std::string& date,
                        const std::string& text);

// "Hostile", "Unfriendly", "Wary", "Neutral", "Friendly", "Trusted", "Allied".
const char* standingLabel(int standing);

} // namespace dnd
