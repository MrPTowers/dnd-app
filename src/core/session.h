#pragma once

// App state that isn't campaign data (roll history, the encounter in progress), saved
// to the per-user data directory so it survives restarts and crashes.

#include "core/encounter.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct HistoryRecord {
    std::string time, icon, tool, text, pageId;
    bool hidden = false; // GM-only roll (kept off the player view)
    bool operator==(const HistoryRecord& o) const {
        return time == o.time && icon == o.icon && tool == o.tool && text == o.text && pageId == o.pageId &&
               hidden == o.hidden;
    }
};

struct SessionState {
    std::vector<HistoryRecord> history; // most recent first
    Encounter encounter;
};

inline constexpr int kSessionFormatVersion = 1;

std::string sessionToJson(const SessionState& state);
std::optional<SessionState> sessionFromJson(const std::string& json);

// JSON for a single combatant list; shared with campaign encounter notes.
std::string combatantsToJson(const std::vector<Combatant>& combatants);

} // namespace dnd
