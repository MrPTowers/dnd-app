#include "core/calendar_agenda.h"

#include "core/note.h"
#include "core/vault.h"

#include <algorithm>

namespace dnd {

namespace {
long long dayIndex(const GameTime& t, const Calendar& c) { return toMinutes({t.year, t.month, t.day, 0}, c) / 1440; }
} // namespace

std::vector<PlayedSession> playedSessions(const VaultIndex& vault, const std::vector<SessionNote>& sessions,
                                          const Calendar& c) {
    std::vector<PlayedSession> out;
    if (!c.valid()) return out;
    for (const auto& s : sessions) {
        const auto text = vault.text(s.path);
        if (!text) continue;
        const Note note = Note::parse(*text);
        const auto end = note.get("game-date-end");
        const auto start = note.get("game-date-start");
        if (!end && !start) continue;
        PlayedSession p;
        p.path = s.path;
        p.title = s.title;
        p.number = s.number;
        p.end = gameTimeFromString(end ? *end : *start, c);
        p.start = start ? gameTimeFromString(*start, c) : p.end;
        if (toMinutes(p.start, c) > toMinutes(p.end, c)) std::swap(p.start, p.end);
        out.push_back(std::move(p));
    }
    std::stable_sort(out.begin(), out.end(), [&](const PlayedSession& a, const PlayedSession& b) {
        return toMinutes(a.start, c) < toMinutes(b.start, c);
    });
    return out;
}

bool sessionOnDay(const PlayedSession& s, int year, int month, int day, const Calendar& c) {
    const long long d = dayIndex({year, month, day, 0}, c);
    return d >= dayIndex(s.start, c) && d <= dayIndex(s.end, c);
}

GameTime nextDay(GameTime t, const Calendar& c) {
    if (!c.valid()) return t;
    if (++t.day > c.months[static_cast<std::size_t>(t.month)].days) {
        t.day = 1;
        if (++t.month >= static_cast<int>(c.months.size())) t.month = 0, ++t.year;
    }
    return t;
}

GameTime previousDay(GameTime t, const Calendar& c) {
    if (!c.valid()) return t;
    if (--t.day < 1) {
        if (--t.month < 0) {
            if (t.year <= 1) return {1, 0, 1, t.minute};
            t.month = static_cast<int>(c.months.size()) - 1, --t.year;
        }
        t.day = c.months[static_cast<std::size_t>(t.month)].days;
    }
    return t;
}

std::vector<AgendaItem> agendaBetween(const std::vector<WorldEvent>& world, const std::vector<WorldEvent>& campaign,
                                      const std::vector<WorldEvent>& deadlines,
                                      const std::vector<PlayedSession>& sessions, GameTime from, GameTime to,
                                      const Calendar& c) {
    std::vector<AgendaItem> out;
    if (!c.valid() || dayIndex(from, c) > dayIndex(to, c)) return out;
    const long long last = dayIndex(to, c);
    // Sessions by their first day.
    std::size_t next = 0;
    std::vector<const PlayedSession*> byDay;
    for (const auto& s : sessions) byDay.push_back(&s);
    for (GameTime d{from.year, from.month, from.day, 0}; dayIndex(d, c) <= last; d = nextDay(d, c)) {
        const struct {
            const std::vector<WorldEvent>* list;
            AgendaKind kind;
        } lists[] = {
            {&world, AgendaKind::World}, {&campaign, AgendaKind::Campaign}, {&deadlines, AgendaKind::Deadline}};
        for (const auto& l : lists)
            for (const auto& e : eventsOn(*l.list, d.year, d.month, d.day))
                out.push_back({l.kind, d, e.text, "", e.year == 0});
        for (; next < byDay.size() && dayIndex(byDay[next]->start, c) <= dayIndex(d, c); ++next)
            if (dayIndex(byDay[next]->start, c) == dayIndex(d, c))
                out.push_back({AgendaKind::Session, d,
                               "Session " + (byDay[next]->number > 0 ? std::to_string(byDay[next]->number) + " " : "") +
                                   "(" + byDay[next]->title + ")",
                               byDay[next]->path, false});
    }
    return out;
}

} // namespace dnd
