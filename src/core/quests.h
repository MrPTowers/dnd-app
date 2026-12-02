#pragma once

// Quest log: one note per campaign (<campaign>/Quests.md) with a "##" section per quest and a
// "## Factions" section with the party's standing with each faction (group notes):
//
//   ## The bridge to Resdayn
//   Status: active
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

// "Hostile", "Unfriendly", "Wary", "Neutral", "Friendly", "Trusted", "Allied".
const char* standingLabel(int standing);

} // namespace dnd
