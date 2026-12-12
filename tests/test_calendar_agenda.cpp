#include "test_framework.h"

#include "core/calendar_agenda.h"
#include "core/storage.h"
#include "core/vault.h"

#include <filesystem>

namespace {
const char* kCalendar = "# Calendar\n\n## Months\n\n1. Mutal\n2. Shilmere\n3. Arcanus\n\n## Days\n\n1. \n2. \n3. \n";
} // namespace

TEST(calendar_agenda_days_and_items) {
    const auto c = dnd::parseCalendarNote(kCalendar);
    CHECK(c.valid() && c.months.size() == 3);
    // Day stepping across a month and a year.
    const dnd::GameTime last{4, 2, c.months[2].days, 600};
    const dnd::GameTime first = dnd::nextDay(last, c);
    CHECK(first.year == 5 && first.month == 0 && first.day == 1 && first.minute == 600);
    CHECK(dnd::previousDay(first, c) == last);
    CHECK(dnd::previousDay({1, 0, 1, 0}, c) == (dnd::GameTime{1, 0, 1, 0}));

    const std::vector<dnd::WorldEvent> world = {{0, 1, 3, "Festival"}};            // every year
    const std::vector<dnd::WorldEvent> campaign = {{5, 0, 2, "The siege begins"}}; // once
    const std::vector<dnd::WorldEvent> deadlines = {{6, 0, 2, "Pay the toll"}};    // next year: out of range
    dnd::PlayedSession s;
    s.path = "Sessions/2026-07-26.md";
    s.title = "2026-07-26";
    s.number = 20;
    s.start = {5, 0, 2, 600};
    s.end = {5, 0, 4, 100};
    const auto items = dnd::agendaBetween(world, campaign, deadlines, {s}, {5, 0, 1, 0}, {5, 1, 5, 0}, c);
    CHECK(items.size() == 3);
    if (items.size() == 3) {
        CHECK(items[0].kind == dnd::AgendaKind::Campaign && items[0].day.day == 2);
        CHECK(items[1].kind == dnd::AgendaKind::Session && items[1].text == "Session 20 (2026-07-26)" &&
              items[1].path == s.path);
        CHECK(items[2].kind == dnd::AgendaKind::World && items[2].day.month == 1 && items[2].day.day == 3);
    }
    CHECK(dnd::sessionOnDay(s, 5, 0, 3, c) && dnd::sessionOnDay(s, 5, 0, 4, c) && !dnd::sessionOnDay(s, 5, 0, 5, c));
}

TEST(calendar_agenda_played_sessions) {
    namespace fs = std::filesystem;
    const std::string root = "test_calendar_agenda_vault";
    fs::remove_all(root);
    fs::create_directories(root + "/.obsidian");
    dnd::writeFileAtomic(root + "/S/2026-07-26.md", "---\nsession: 20\ngame-date-start: 5-01-02 10:00\n"
                                                    "game-date-end: 5-01-04 01:40\n---\n");
    dnd::writeFileAtomic(root + "/S/2026-07-12.md", "---\nsession: 19\ngame-date-end: 5-01-01 08:00\n---\n");
    dnd::writeFileAtomic(root + "/S/2026-06-01.md", "---\nsession: 18\n---\n"); // never timed
    dnd::VaultIndex vault;
    CHECK(vault.open(root));
    const auto c = dnd::parseCalendarNote(kCalendar);
    std::vector<dnd::SessionNote> notes = {{"S/2026-06-01.md", "2026-06-01", "", "", 18},
                                           {"S/2026-07-26.md", "2026-07-26", "", "", 20},
                                           {"S/2026-07-12.md", "2026-07-12", "", "", 19}};
    const auto played = dnd::playedSessions(vault, notes, c);
    CHECK(played.size() == 2);
    if (played.size() == 2) {
        CHECK(played[0].number == 19 && played[0].start == played[0].end); // only the end was written
        CHECK(played[1].number == 20 && played[1].start.day == 2 && played[1].end.day == 4);
    }
    fs::remove_all(root);
}

TEST(calendar_agenda_session_dates) {
    const auto c = dnd::parseCalendarNote(kCalendar);
    const std::string note = "---\ndate: 2026-07-26\nsession: 20\n---\n## Live Notes\n";
    // First stamp: the start given (the timer's), the end now.
    const dnd::GameTime start{5, 0, 2, 600}, later{5, 0, 3, 120};
    std::string t = dnd::sessionNoteWithGameDate(note, later, c, &start);
    CHECK(t.find("game-date-start: 5-01-02 10:00") != std::string::npos);
    CHECK(t.find("game-date-end: 5-01-03 02:00") != std::string::npos);
    CHECK(t.find("## Live Notes") != std::string::npos);
    // The clock moves on: only the end follows; the same time again changes nothing.
    t = dnd::sessionNoteWithGameDate(t, {5, 0, 4, 0}, c);
    CHECK(t.find("game-date-start: 5-01-02 10:00") != std::string::npos &&
          t.find("game-date-end: 5-01-04 00:00") != std::string::npos);
    CHECK(dnd::sessionNoteWithGameDate(t, {5, 0, 4, 0}, c) == t);
    // Set back before the start: the start follows.
    t = dnd::sessionNoteWithGameDate(t, {5, 0, 1, 60}, c);
    CHECK(t.find("game-date-start: 5-01-01 01:00") != std::string::npos);
    // A day set by hand: a note without dates gets that day; one with dates stretches to it.
    const std::string byHand = dnd::sessionNoteWithGameDay(note, {5, 1, 7, 0}, c);
    CHECK(byHand.find("game-date-start: 5-02-07 08:00") != std::string::npos &&
          byHand.find("game-date-end: 5-02-07 20:00") != std::string::npos);
    const std::string stretched = dnd::sessionNoteWithGameDay(byHand, {5, 1, 9, 0}, c);
    CHECK(stretched.find("game-date-start: 5-02-07 08:00") != std::string::npos &&
          stretched.find("game-date-end: 5-02-09 20:00") != std::string::npos);
    CHECK(dnd::formatDaySpan({5, 0, 9, 0}, {5, 0, 10, 0}, c, false) == "Mutal 9 - 10");
    CHECK(dnd::formatDaySpan({5, 0, 30, 0}, {5, 1, 2, 0}, c, true) == "Mutal 30 - Shilmere 2, 5");
    CHECK(dnd::formatDaySpan({5, 0, 9, 0}, {5, 0, 9, 600}, c, true) == "Mutal 9, 5");
}
