#pragma once

// In-game calendar and time: a world calendar read from a vault note (months, days per month,
// week length and weekday names, seasons), the current date/time of a campaign, and travel
// pace / distance / forced march.

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct WorldEvent;

struct CalendarMonth {
    std::string name; // "Mutal"
    std::string note; // "Loa month"
    int days = 30;
    std::string season;     // "Winter" ("" if unknown)
    std::string marks;      // other words on its line, kept as written ("***")
    std::string seasonCode; // the season as written ("Spr"), kept when the season doesn't change
};

// A holiday from the calendar note's "## Holidays" section, under its region (#401):
//   - Continental
//   \t- Celis 14: Festival of Light
//   \t- Kholm 20-22: The Long Market
struct Holiday {
    std::string region; // "" when not under one
    std::string name;
    int month = 0;  // index into Calendar::months
    int day = 1;    // first day
    int endDay = 0; // last day of a range (0 = one day)
};

struct Calendar {
    std::string name = "Calendar";
    std::vector<CalendarMonth> months;
    std::vector<std::string> weekdays; // empty names allowed ("Day 3" is shown)
    std::vector<std::string> seasons;
    std::vector<std::string> holidayRegions; // in the note's order, empty regions too
    std::vector<Holiday> holidays;

    bool valid() const { return !months.empty(); }
    int daysPerYear() const;
    std::string weekdayName(int index) const; // "Day N" when unnamed
};

// Parses a calendar note like Sagar's "Celecian Calendar": "## Seasons" and "## Months" numbered
// lists ("5. Celis (Celica month) *** Sum" -> season by abbreviation), "N days each" for the
// month length, and "## Days" with "7 day weeks" and an (optionally blank) numbered list.
Calendar parseCalendarNote(const std::string& markdown);

// The note with the weekday names written into its "## Days" list (the rest is unchanged;
// the list is created when missing).
std::string calendarNoteWithWeekdays(const std::string& markdown, const std::vector<std::string>& weekdays);
// The note with its "## Months" list rewritten from `c.months` ("5. Celis (Celica month) *** Sum"), and its
// "N days each" line updated when every month is as long; months of their own length end in "- 30 days" (#401).
std::string calendarNoteWithMonths(const std::string& markdown, const Calendar& c);
// The note with its "## Holidays" section rewritten from `c.holidayRegions` and `c.holidays`, grouped by region
// (the section is added at the end when missing). Other sections are untouched.
std::string calendarNoteWithHolidays(const std::string& markdown, const Calendar& c);
// "Celis 14" / "Kholm 20-22".
std::string formatHolidayDate(const Holiday& h, const Calendar& c);
// Parses "Celis 14", "Kholm 20-22", "14th of Celis" (false when it isn't a date in this calendar).
bool parseHolidayDate(const std::string& text, const Calendar& c, Holiday& out);
// The holidays as yearly events, one per day ("Festival of Light (Continental)"), for the upcoming list and grid.
std::vector<WorldEvent> holidayEvents(const Calendar& c);

// A moment in the calendar.
struct GameTime {
    int year = 1;
    int month = 0;       // index into Calendar::months
    int day = 1;         // 1-based
    int minute = 8 * 60; // minute of the day (0..1439)

    bool operator==(const GameTime& o) const {
        return year == o.year && month == o.month && day == o.day && minute == o.minute;
    }
};

// Minutes since the start of year 1 (for comparisons and differences).
long long toMinutes(const GameTime& t, const Calendar& c);
GameTime fromMinutes(long long minutes, const Calendar& c);
GameTime advance(const GameTime& t, long long minutes, const Calendar& c);

std::string timeOfDay(int minute); // "morning", "night", ...
std::string seasonOf(const GameTime& t, const Calendar& c);
// "Day 3, 14 Mutal, Year 1, 08:00 (morning)"
std::string formatGameTime(const GameTime& t, const Calendar& c);
// The date alone, for players (#403): "Moonday, 14 Arcanus, Year 357" (the weekday only when it has a name).
std::string formatGameDay(const GameTime& t, const Calendar& c);

// "1-01-14 08:00" (year-month-day, 1-based month) for storing in Campaign.md.
std::string gameTimeToString(const GameTime& t);
GameTime gameTimeFromString(const std::string& text, const Calendar& c); // defaults on bad input

// ---- Timeline ----------------------------------------------------------------------------------

// A world event kept in the calendar note's "## Events" section, one per list item:
//   - Celis 14: Festival of Light            (every year)
//   - Celis 20, 3: The ritual completes      (once, in year 3)
struct WorldEvent {
    int year = 0; // 0 = every year
    int month = 0;
    int day = 1;
    std::string text;
};
std::vector<WorldEvent> parseCalendarEvents(const std::string& markdown, const Calendar& c);
std::string formatEventDate(const WorldEvent& e, const Calendar& c); // "Celis 14" / "Celis 20, 3"
// The note with the event added to "## Events" (the section is created when missing).
std::string calendarNoteWithEvent(const std::string& markdown, const WorldEvent& e, const Calendar& c);
// Events whose date falls after `from` and up to `to` (yearly events in every year crossed).
std::vector<WorldEvent> eventsPassed(const std::vector<WorldEvent>& events, const GameTime& from, const GameTime& to,
                                     const Calendar& c);
// Events in the next `days` days from `now` (today included), soonest first, with days until each.
std::vector<std::pair<int, WorldEvent>> upcomingEvents(const std::vector<WorldEvent>& events, const GameTime& now,
                                                       int days, const Calendar& c);

// The day's place in the week (0-based; days counted from year 1, day 1), for the month grid (#402).
int weekdayOf(const GameTime& t, const Calendar& c);
// The events on one day (yearly events every year).
std::vector<WorldEvent> eventsOn(const std::vector<WorldEvent>& events, int year, int month, int day);

// A quest's deadline: a "Deadline: Celis 20, 3" line in its notes (yearly "Celis 20" works too), as an
// event titled "<title> (deadline)". nullopt when there is none or the date doesn't parse.
std::optional<WorldEvent> questDeadline(const std::string& title, const std::string& notes, const Calendar& c);

// ---- Travel ------------------------------------------------------------------------------------

enum class TravelPace { Slow = 0, Normal = 1, Fast = 2 };

struct TravelPlan {
    double miles = 24;
    TravelPace pace = TravelPace::Normal;
    double mph = 0;                // > 0 overrides the pace (vehicles: rowboat 1.5, sailing ship 2, galley 4, ...)
    bool difficultTerrain = false; // halves the speed
    double hoursPerDay = 8;        // beyond 8 hours a day is a forced march
};

struct TravelResult {
    double mph = 3;
    double hours = 8; // total travelling time
    int days = 1;     // travelling days (part days count)
    double hoursLastDay = 8;
    std::vector<int> forcedMarchDcs; // CON save DCs per extra hour each day (10 + hours past 8)
    std::string paceEffect;          // "-5 passive Perception" / "able to use stealth"
};

TravelResult planTravel(const TravelPlan& plan);

// The forced march rule for those DCs, in words: "Forced march: 2 Constitution saves each day, one
// for each hour past 8 (hour 9: DC 11, hour 10: DC 12). Each failure means a level of exhaustion."
// "" when there are none.
std::string forcedMarchText(const std::vector<int>& dcs);

} // namespace dnd
