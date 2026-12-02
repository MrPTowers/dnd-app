#pragma once

#include <deque>
#include <string>

namespace MyApp {

// One result produced by any tool (a DC roll, a set of ability scores, loot, ...).
struct HistoryEntry {
    std::string time;    // "21:42"
    std::string icon;    // tool icon
    std::string tool;    // tool label
    std::string text;    // one-line summary
    std::string pageId;  // page that produced it
    bool hidden = false; // GM-only roll (kept off the player view)
};

// Adds an entry to the global roll history (most recent first, capped).
void PushHistory(const std::string& pageId, const std::string& icon, const std::string& tool, const std::string& text,
                 bool hidden = false);
const std::deque<HistoryEntry>& History();
void ClearHistory();
// Rolls a Dice Roller formula ("4d6kh3", "1d20+5"), shows the breakdown in a toast and adds it
// to the history under `pageId`. Returns false (and does nothing) if the formula doesn't parse.
bool RollToHistory(const std::string& formula, const std::string& pageId);

// Replaces the history (most recent first), e.g. when restoring the saved session.
void RestoreHistory(std::deque<HistoryEntry> entries);

} // namespace MyApp
