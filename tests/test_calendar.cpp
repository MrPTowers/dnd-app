#include "test_framework.h"

#include "core/calendar.h"

namespace {
// Sagar's calendar note (as in the user's vault).
const char* kCelecian =
    "---\ntags:\n  - utility\n---\n\n# Celecian Calendar\n\n## Seasons\n\n1. Spring\n2. Summer\n"
    "3. Monsoon\n4. Fall\n5. Winter\n\n## Months:\n13 months, 28 days each separated into 4 weeks\n\n"
    "1. Mutal (Loa month) W\n2. Shilmere (Lithmir month) Spr\n3. Arcanus (Vorel month) Spr\n"
    "4. Kholm (Collis month) Spr\n5. Celis (Celica month) *** Sum\n6. Volantis (Aeor month) Sum\n"
    "7. Ardis (Eador month) Sum\n8. Lascivos (Amara month) M\n9. Platinus (Bahamut month) F\n"
    "10. Heredis (Leif month) *** F\n11. Tenebrus (Tiamat month) F\n12. Boreas (Aurora month) W\n"
    "13. Morsal (Lancehimmel month) W\n\n## Days\n\n7 day weeks\n\n1. \n2. \n3. \n4. \n";
} // namespace

TEST(calendar_parse_celecian) {
    const auto c = dnd::parseCalendarNote(kCelecian);
    CHECK(c.name == "Celecian Calendar");
    CHECK(c.seasons.size() == 5 && c.seasons[2] == "Monsoon");
    CHECK(c.months.size() == 13 && c.daysPerYear() == 13 * 28);
    CHECK(c.months[0].name == "Mutal" && c.months[0].note == "Loa month" && c.months[0].season == "Winter");
    CHECK(c.months[4].name == "Celis" && c.months[4].season == "Summer");
    CHECK(c.months[7].season == "Monsoon" && c.months[9].season == "Fall");
    CHECK(c.weekdays.size() == 7 && c.weekdayName(2) == "Day 3");
}

TEST(calendar_time_math) {
    const auto c = dnd::parseCalendarNote(kCelecian);
    dnd::GameTime t;
    t.month = 12; // Morsal
    t.day = 28;
    t.minute = 23 * 60;
    const auto next = dnd::advance(t, 120, c); // past midnight at the end of the year
    CHECK(next.year == 2 && next.month == 0 && next.day == 1 && next.minute == 60);
    CHECK(dnd::fromMinutes(dnd::toMinutes(t, c), c) == t);
    CHECK(dnd::seasonOf(next, c) == "Winter");
    CHECK(dnd::timeOfDay(8 * 60) == "morning" && dnd::timeOfDay(22 * 60) == "night");
    const std::string s = dnd::gameTimeToString(next);
    CHECK(s == "2-01-01 01:00");
    CHECK(dnd::gameTimeFromString(s, c) == next);
    CHECK(dnd::gameTimeFromString("nonsense", c) == dnd::GameTime{});
    CHECK(dnd::formatGameTime(next, c).find("1 Mutal, Year 2, 01:00 (night)") != std::string::npos);
}

TEST(calendar_weekday_names_written) {
    const std::string updated = dnd::calendarNoteWithWeekdays(
        kCelecian, {"Loaday", "Lithday", "Voreday", "Colday", "Celday", "Aeorday", "Eaday"});
    const auto c = dnd::parseCalendarNote(updated);
    CHECK(c.weekdays.size() == 7 && c.weekdays[0] == "Loaday" && c.weekdays[6] == "Eaday");
    CHECK(updated.find("7 day weeks") != std::string::npos && updated.find("13. Morsal") != std::string::npos);
    CHECK(updated.find("1. \n") == std::string::npos); // blank items replaced
    // A note without a Days section gets one.
    const std::string added = dnd::calendarNoteWithWeekdays("# C\n\n## Months\n\n1. A\n", {"One", "Two"});
    CHECK(added.find("## Days\n\n1. One\n2. Two") != std::string::npos);
}

TEST(calendar_travel) {
    dnd::TravelPlan plan;
    plan.miles = 48;
    auto r = dnd::planTravel(plan);
    CHECK(r.mph == 3 && r.hours == 16 && r.days == 2 && r.forcedMarchDcs.empty());
    plan.pace = dnd::TravelPace::Fast;
    plan.difficultTerrain = true; // 2 mph
    r = dnd::planTravel(plan);
    CHECK(r.mph == 2 && r.days == 3 && r.paceEffect.find("-5") != std::string::npos);
    plan.difficultTerrain = false;
    plan.hoursPerDay = 10; // forced march: 2 extra hours
    plan.miles = 40;
    r = dnd::planTravel(plan);
    CHECK(r.days == 1 && r.forcedMarchDcs == std::vector<int>({11, 12}));
    plan.mph = 2; // sailing ship
    plan.hoursPerDay = 24;
    plan.miles = 96;
    r = dnd::planTravel(plan);
    CHECK(r.hours == 48 && r.days == 2 && r.paceEffect.empty());
}

TEST(calendar_world_events) {
    const auto c = dnd::parseCalendarNote(kCelecian);
    CHECK(c.valid());
    std::string note = std::string(kCelecian);
    const std::string first = c.months[0].name;
    note = dnd::calendarNoteWithEvent(note, {0, 0, 14, "Festival of Light"}, c);
    note = dnd::calendarNoteWithEvent(note, {3, 1, 2, "The ritual completes"}, c);
    const auto events = dnd::parseCalendarEvents(note, c);
    CHECK(events.size() == 2);
    CHECK(events[0].year == 0);
    CHECK(events[0].day == 14);
    CHECK(events[1].year == 3);
    CHECK(dnd::formatEventDate(events[0], c) == first + " 14");
    CHECK(note.find("## Events\n\n- " + first + " 14: Festival of Light\n- ") != std::string::npos);

    // Moving from day 13 to day 15 of the first month passes the yearly festival.
    const dnd::GameTime d13{1, 0, 13, 600}, d15{1, 0, 15, 600}, d14{1, 0, 14, 300};
    CHECK(dnd::eventsPassed(events, d13, d15, c).size() == 1);
    CHECK(dnd::eventsPassed(events, d14, d15, c).empty()); // already on the 14th
    CHECK(dnd::eventsPassed(events, d13, d15, c)[0].text == "Festival of Light");
    // The year-3 ritual is upcoming only in year 3.
    CHECK(dnd::upcomingEvents(events, d13, 5, c).size() == 1);
    const auto later = dnd::upcomingEvents(events, dnd::GameTime{3, 0, 28, 0}, 10, c);
    CHECK(later.size() == 1);
    CHECK(later[0].second.text == "The ritual completes");
}

TEST(forced_march_text) {
    CHECK(dnd::forcedMarchText({}).empty());
    CHECK(dnd::forcedMarchText({11}) ==
          "Forced march: 1 Constitution save each day, one for each hour past 8 (hour 9: DC 11). Each failure means a "
          "level of exhaustion.");
    CHECK(dnd::forcedMarchText({11, 12}).find("2 Constitution saves each day, one for each hour past 8 (hour 9: DC 11, "
                                              "hour 10: DC 12)") != std::string::npos);
}

TEST(calendar_quest_deadline) {
    const auto c = dnd::parseCalendarNote(kCelecian);
    const auto d = dnd::questDeadline("Stop the ritual", "Find the cult.\n- **Deadline:** Celis 20, 3.\nMore.", c);
    CHECK(d && d->month == 4 && d->day == 20 && d->year == 3 && d->text == "Stop the ritual (deadline)");
    CHECK(!dnd::questDeadline("A", "No date here.", c));
    CHECK(!dnd::questDeadline("A", "Deadline: someday", c));
    const auto yearly = dnd::questDeadline("Tax", "deadline: Mutal 1", c);
    CHECK(yearly && yearly->year == 0 && yearly->month == 0);
}

TEST(calendar_holidays_by_region) {
    const std::string note = std::string(kCelecian) +
                             "5. \n6. \n7. \n\n## Holidays\n\n- Continental\n\t- Celis 14: Festival of "
                             "Light\n\t- Kholm 20-22: The Long Market\n- Drester\n\t- \n- Adria\n"
                             "\t- 3rd of Mutal - First Frost\n\n## Zodiacs\n\nStars\n";
    const auto c = dnd::parseCalendarNote(note);
    CHECK(c.holidayRegions == std::vector<std::string>({"Continental", "Drester", "Adria"}));
    CHECK(c.holidays.size() == 3);
    CHECK(c.holidays[0].region == "Continental" && c.holidays[0].name == "Festival of Light" &&
          c.holidays[0].month == 4 && c.holidays[0].day == 14 && c.holidays[0].endDay == 0);
    CHECK(c.holidays[1].day == 20 && c.holidays[1].endDay == 22 &&
          dnd::formatHolidayDate(c.holidays[1], c) == "Kholm 20-22");
    CHECK(c.holidays[2].region == "Adria" && c.holidays[2].name == "First Frost" && c.holidays[2].day == 3);
    const auto events = dnd::holidayEvents(c);
    CHECK(events.size() == 5 && events[1].text == "The Long Market (Continental)" && events[3].day == 22);
    // Written back grouped by region; the rest of the note is untouched.
    auto edited = c;
    edited.holidays.push_back({"Drester", "Harvest", 8, 1, 0});
    const std::string out = dnd::calendarNoteWithHolidays(note, edited);
    CHECK(out.find("## Holidays\n\n- Continental\n\t- Celis 14: Festival of Light\n\t- Kholm 20-22: The Long Market\n"
                   "- Drester\n\t- Platinus 1: Harvest\n- Adria\n\t- Mutal 3: First Frost\n\n## Zodiacs\n\nStars\n") !=
          std::string::npos);
    CHECK(out.rfind(std::string(kCelecian), 0) == 0);
    CHECK(dnd::parseCalendarNote(out).holidays.size() == 4);
    // No section yet: added at the end.
    CHECK(dnd::calendarNoteWithHolidays("# Cal\n", edited).find("\n## Holidays\n\n- Continental\n") !=
          std::string::npos);
}

TEST(calendar_months_written_back) {
    const auto c = dnd::parseCalendarNote(kCelecian);
    CHECK(c.months[4].marks == "***" && c.months[4].seasonCode == "Sum" && c.months[4].season == "Summer");
    // Unchanged: the same note.
    CHECK(dnd::calendarNoteWithMonths(kCelecian, c) == kCelecian);
    auto edited = c;
    edited.months[1].name = "Shilmar";
    edited.months[1].season = "Monsoon"; // a new season: written by name
    edited.months[2].days = 30;          // one month longer: each gets its own length
    const std::string out = dnd::calendarNoteWithMonths(kCelecian, edited);
    CHECK(out.find("2. Shilmar (Lithmir month) Monsoon - 28 days\n3. Arcanus (Vorel month) Spr - 30 days\n") !=
          std::string::npos);
    CHECK(out.find("5. Celis (Celica month) *** Sum - 28 days\n") != std::string::npos);
    const auto back = dnd::parseCalendarNote(out);
    CHECK(back.months[2].days == 30 && back.months[3].days == 28 && back.months[1].season == "Monsoon" &&
          back.months[4].marks == "***");
    CHECK(dnd::calendarNoteWithMonths(out, back) == out);
    // All the same length again: the "N days each" line changes.
    for (auto& m : edited.months) m.days = 30;
    edited.months.pop_back();
    const std::string even = dnd::calendarNoteWithMonths(kCelecian, edited);
    CHECK(even.find("12 months, 30 days each separated into 4 weeks") != std::string::npos);
    CHECK(even.find(" - 30 days") == std::string::npos && dnd::parseCalendarNote(even).months.size() == 12);
}

TEST(calendar_month_grid_helpers) {
    const auto c = dnd::parseCalendarNote(kCelecian);
    CHECK(dnd::weekdayOf({1, 0, 1, 0}, c) == 0);
    CHECK(dnd::weekdayOf({1, 0, 8, 0}, c) == 0);
    CHECK(dnd::weekdayOf({1, 1, 3, 0}, c) == 2); // 28-day months: every month starts on the same weekday
    const std::vector<dnd::WorldEvent> events{{0, 4, 14, "Festival"}, {3, 4, 14, "Ritual"}, {0, 4, 15, "Other"}};
    CHECK(dnd::eventsOn(events, 2, 4, 14).size() == 1);
    CHECK(dnd::eventsOn(events, 3, 4, 14).size() == 2);
    CHECK(dnd::eventsOn(events, 3, 5, 14).empty());
}

TEST(calendar_game_day_for_players) {
    auto c = dnd::parseCalendarNote(kCelecian);
    CHECK(dnd::formatGameDay({357, 2, 14, 600}, c) == "14 Arcanus, Year 357"); // unnamed weekdays are left out
    c.weekdays = {"Sol", "Lun", "", "", "", "", ""};
    CHECK(dnd::formatGameDay({1, 0, 2, 0}, c) == "Lun, 2 Mutal, Year 1");
    CHECK(dnd::formatGameDay({1, 0, 3, 0}, c) == "3 Mutal, Year 1");
    CHECK(dnd::formatGameDay({1, 0, 3, 0}, dnd::Calendar{}).empty());
}
