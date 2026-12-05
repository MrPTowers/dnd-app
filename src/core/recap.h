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

} // namespace dnd
