#pragma once

// "Previously on..." recaps: a draft assembled from a session note (the DM's live notes and what the app
// logged under "## DnD Toolbox": battles, treasure, journeys, calendar events, downtime, in-game time),
// edited by the DM, kept in the note's "## Recap" section and shared with the players as a handout.

#include <string>

namespace dnd {

// The draft, in markdown. `campaign` and `session` (its number, 0 = unknown) go into the heading.
std::string recapDraft(const std::string& noteText, const std::string& campaign, int session);

// The note's "## Recap" section text ("" when there is none).
std::string noteRecap(const std::string& noteText);
// The note with its "## Recap" section set to `recap` (replaced when it exists; otherwise added before
// "## DnD Toolbox", or at the end).
std::string noteWithRecap(const std::string& noteText, const std::string& recap);

// One session at a glance, for the campaign timeline: its in-game dates (the game-date-start / end
// properties, as stored), a one-line summary (the recap's first paragraph, else the live notes' first
// line; no links or DM comments) and how many battles, loot finds and journeys its log holds.
struct SessionDigest {
    std::string gameStart, gameEnd;
    std::string summary;
    int battles = 0, loot = 0, journeys = 0;
};
SessionDigest digestSession(const std::string& noteText);

} // namespace dnd
