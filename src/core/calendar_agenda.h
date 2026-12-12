#pragma once

// The Calendar tab's lists (#449): sessions played, placed on their in-game days (the "game-date-start" and
// "game-date-end" properties the session timer writes), and everything on the calendar between two days.

#include "core/calendar.h"
#include "core/sessions.h"

#include <string>
#include <vector>

namespace dnd {

class VaultIndex;

struct PlayedSession {
    std::string path;
    std::string title; // the note's title (its real date)
    int number = 0;
    GameTime start, end; // in-game; start == end when only the end was written
};

// The sessions whose notes have in-game dates, oldest first.
std::vector<PlayedSession> playedSessions(const VaultIndex& vault, const std::vector<SessionNote>& sessions,
                                          const Calendar& c);
// True when the session's in-game span covers that day.
bool sessionOnDay(const PlayedSession& s, int year, int month, int day, const Calendar& c);

enum class AgendaKind { World, Campaign, Deadline, Session };
struct AgendaItem {
    AgendaKind kind = AgendaKind::World;
    GameTime day; // the day it falls on (minute unused)
    std::string text;
    std::string path;    // a session's note
    bool yearly = false; // an event that comes back every year
};

// Everything from day `from` to day `to` (both included), in date order: the world's events and holidays, the
// campaign's schedule, quest deadlines (yearly ones in every year crossed) and sessions (on their first day).
std::vector<AgendaItem> agendaBetween(const std::vector<WorldEvent>& world, const std::vector<WorldEvent>& campaign,
                                      const std::vector<WorldEvent>& deadlines,
                                      const std::vector<PlayedSession>& sessions, GameTime from, GameTime to,
                                      const Calendar& c);

// The next day / the day before (the minute is kept).
GameTime nextDay(GameTime t, const Calendar& c);
GameTime previousDay(GameTime t, const Calendar& c);

} // namespace dnd
