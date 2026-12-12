#pragma once

// The world timeline (#398): the world's Timeline note (Sagar/Timeline.md), read as written. Two shapes work:
//
//   Loose (as kept by hand)                      Tidy (what "Tidy the Timeline note" writes)
//   ## PRE CAMPAIGNS TIMELINE:                   ## Pre campaigns timeline
//   LONG TIME AGO                                ### Long time ago
//   - Celica, the Lich Queen rose...             - Celica, the Lich Queen rose...
//   - 380 YEARS AGO                              ### 380 years ago
//   	- Maelstrom arrives...                    - Maelstrom arrives...
//   ## CAMPAIGN 1 & 2 START:                     ## Campaign 1 & 2 start
//   - 14th of Arcanus YEAR 357 PC                ### 14 Arcanus 357 PC
//   	- Party 1                                 - **Party 1**
//   		- Leif arrives from the past...           - Leif arrives from the past...
//   - 15th of Arcanus           (the year carries on from the date before)
//
// A date is a "###" heading, a line of its own, or a top-level bullet that is only a date: "Long time ago",
// "380 years ago", "Year 48 PC", "Mutal year 357 PC", "7th of Arcanus year 357 PC", "15th of Arcanus",
// "Arcanus 14, 357", "14 Arcanus 357 PC". Entries are the bullets under it; a "Party 1" bullet groups a party's.

#include "core/calendar.h"

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct TimelineEntry {
    std::string text;
    std::string party;                // "Party 1" for a party's entry ("" = everyone's)
    std::vector<std::string> details; // deeper bullets, as text (one level each: "  " per level beyond)
};

struct TimelineDate {
    enum class Kind { Undated, LongAgo, YearsAgo, Year, Month, Day };
    Kind kind = Kind::Undated;
    std::string label; // as written ("7th of Arcanus YEAR 357 PC")
    int yearsAgo = 0;  // YearsAgo
    int year = 0;      // Year, Month, Day (0 = unknown)
    std::string era;   // "PC"
    int month = -1;    // Month, Day: index into the calendar's months
    int day = 0;       // Day
    std::vector<TimelineEntry> entries;
    int line = -1;       // where it starts in the note (-1 = no line of its own)
    int endLine = -1;    // one past its last line
    bool bullet = false; // written as a top-level bullet (its entries are indented under it)
};

struct TimelineEra {
    std::string title; // "PRE CAMPAIGNS TIMELINE" (no trailing ':'; "" before the first heading)
    std::vector<TimelineDate> dates;
};

struct WorldTimeline {
    std::string frontmatter; // "---\n...\n---\n" when the note has one
    std::vector<TimelineEra> eras;
    bool empty() const;
};

WorldTimeline parseTimeline(const std::string& markdown, const Calendar& calendar);

// Reads one date ("7th of Arcanus year 357 PC"); Kind::Undated when it isn't one. `year`/`era` carry on from the
// date before when it leaves them out.
TimelineDate parseTimelineDate(const std::string& text, const Calendar& calendar, int year = 0,
                               const std::string& era = "");
// "14 Arcanus 357 PC", "380 years ago", "Year 48 PC", "Mutal 357 PC", "Long time ago".
std::string formatTimelineDate(const TimelineDate& d, const Calendar& calendar);

// ---- Filtering and finding (#436) ----

// What the timeline shows: one party's entries (with the world's, which have no party), only the world's, one era,
// and entries (or dates) containing a text. Dates left with no entries are dropped while any filter is on.
struct TimelineFilter {
    std::string party;      // "" = everyone
    bool worldOnly = false; // only the entries without a party
    int era = -1;           // index into the eras (-1 = all)
    std::string query;      // in an entry's text, details or party, or the date (case ignored)
    bool active() const { return !party.empty() || worldOnly || era >= 0 || !query.empty(); }
};
WorldTimeline filterTimeline(const WorldTimeline& timeline, const TimelineFilter& filter, const Calendar& calendar);
// The parties named in the timeline, in the order they first appear.
std::vector<std::string> timelineParties(const WorldTimeline& timeline);
// A date's place in time, to compare dates: "N years ago" counts back from `currentYear`; a date without a year is
// in `currentYear`. "Long ago" comes before everything; nullopt for a date that isn't one.
std::optional<long long> timelineDateKey(const TimelineDate& d, int currentYear);
// The date (index over every era's dates, in order) closest to `target`; -1 when none has a place in time.
int nearestTimelineDate(const WorldTimeline& timeline, const TimelineDate& target, int currentYear);

// The note in the tidy shape: "## Era", "### date", entries as bullets, a party's under "- **Party 1**". The
// frontmatter is kept; nothing is dropped.
std::string timelineTidyText(const WorldTimeline& timeline, const Calendar& calendar);

// Adds an entry under a day (in the note's own shape): under that date when the note has it (in `party`'s group
// when given, created as needed), else a new date after the last date before it, or at the end of the last era.
std::string addTimelineEntry(const std::string& markdown, const Calendar& calendar, const GameTime& when,
                             const std::string& party, const std::string& text, const std::string& era = "");

} // namespace dnd
