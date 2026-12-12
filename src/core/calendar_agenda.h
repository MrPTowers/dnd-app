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
// A session note's text with its in-game span stretched to `now` (#454): game-date-start is set when missing (to
// `start`, else `now`), game-date-end becomes `now`, and a `now` before the start moves the start back. Unchanged
// when nothing moves.
std::string sessionNoteWithGameDate(const std::string& text, const GameTime& now, const Calendar& c,
                                    const GameTime* start = nullptr);
// The span stretched to include a whole day (set by hand from the calendar, #454).
std::string sessionNoteWithGameDay(const std::string& text, const GameTime& day, const Calendar& c);
// "Kholm 9", "Kholm 9 - 10", "Kholm 30 - Celis 2", with the year when given.
std::string formatDaySpan(const GameTime& first, const GameTime& last, const Calendar& c, bool withYear);
// True when the session's in-game span covers that day.
bool sessionOnDay(const PlayedSession& s, int year, int month, int day, const Calendar& c);

enum class AgendaKind { World, Campaign, Deadline, Session };
struct AgendaItem {
    AgendaKind kind = AgendaKind::World;
    GameTime day; // the day it falls on (minute unused)
    std::string text;
    std::string path;    // a session's note
    bool yearly = false; // an event that comes back every year
    GameTime last;       // a session's last day (== day for everything else)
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
