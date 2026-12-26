#include "core/calendar.h"

#include "core/note.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace dnd {

static int weekdayIndex(const GameTime& t, const Calendar& c); // 0-based
static double paceMph(TravelPace pace);                        // 2, 3 or 4 (the same in 2014 and 2024)

namespace {

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
    }
    return out;
}

// "3. Mutal (Loa month) W" -> {"Mutal (Loa month) W"}; non-list lines -> nullopt-like "".
bool numberedItem(const std::string& line, std::string& item) {
    const std::string t = trim(line);
    std::size_t i = 0;
    while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) ++i;
    if (i == 0 || i >= t.size() || t[i] != '.') return false;
    item = trim(t.substr(i + 1));
    return true;
}

std::string headingOf(const std::string& line) {
    const std::string t = trim(line);
    if (t.empty() || t[0] != '#') return "";
    const auto start = t.find_first_not_of('#');
    if (start == std::string::npos) return "";
    std::string h = toLower(trim(t.substr(start)));
    while (!h.empty() && h.back() == ':') h.pop_back();
    return h;
}

// Season by abbreviation: "Spr" -> "Spring", "M" -> "Monsoon", "W" -> "Winter".
std::string seasonFor(const std::string& code, const std::vector<std::string>& seasons) {
    if (code.empty()) return "";
    const std::string c = toLower(code);
    for (const auto& s : seasons)
        if (toLower(s).rfind(c, 0) == 0) return s;
    return "";
}

int numberBefore(const std::string& text, const std::string& word) {
    const std::string t = toLower(text);
    const auto pos = t.find(word);
    if (pos == std::string::npos) return 0;
    std::size_t end = pos;
    while (end > 0 && t[end - 1] == ' ') --end;
    std::size_t start = end;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(t[start - 1]))) --start;
    return start < end ? std::stoi(t.substr(start, end - start)) : 0;
}

} // namespace

int Calendar::daysPerYear() const {
    int total = 0;
    for (const auto& m : months) total += m.days;
    return std::max(1, total);
}

std::string Calendar::weekdayName(int index) const {
    if (index >= 0 && index < static_cast<int>(weekdays.size()) &&
        !trim(weekdays[static_cast<std::size_t>(index)]).empty())
        return weekdays[static_cast<std::size_t>(index)];
    return "Day " + std::to_string(index + 1);
}

Calendar parseCalendarNote(const std::string& markdown) {
    Calendar c;
    const Note note = Note::parse(markdown);
    std::string section;
    int daysPerMonth = 0, weekLength = 0;
    std::vector<std::string> monthItems, holidayLines;
    for (const auto& line : lines(note.body)) {
        const std::string t = trim(line);
        if (t.rfind("# ", 0) == 0 && section.empty() && c.name == "Calendar") c.name = trim(t.substr(2));
        if (const std::string h = headingOf(line); !h.empty()) {
            section = h;
            continue;
        }
        if (daysPerMonth == 0) daysPerMonth = numberBefore(t, "days each");
        if (weekLength == 0) weekLength = numberBefore(t, "day week");
        std::string item;
        const bool listed = numberedItem(line, item);
        if (section.rfind("season", 0) == 0 && listed && !item.empty()) c.seasons.push_back(item);
        if (section.rfind("month", 0) == 0 && listed && !item.empty()) monthItems.push_back(item);
        if ((section.rfind("day", 0) == 0 || section.rfind("week", 0) == 0) && listed) c.weekdays.push_back(item);
        if (section.rfind("holiday", 0) == 0) holidayLines.push_back(line);
    }
    for (const auto& item : monthItems) {
        CalendarMonth m;
        m.days = daysPerMonth > 0 ? daysPerMonth : 30;
        std::string rest = item;
        // Name: up to "(" or the first double space / marker.
        const auto paren = rest.find('(');
        if (paren != std::string::npos) {
            m.name = trim(rest.substr(0, paren));
            const auto close = rest.find(')', paren);
            m.note = close == std::string::npos ? "" : trim(rest.substr(paren + 1, close - paren - 1));
            rest = close == std::string::npos ? "" : rest.substr(close + 1);
        } else {
            const auto space = rest.find(' ');
            m.name = trim(rest.substr(0, space));
            rest = space == std::string::npos ? "" : rest.substr(space);
        }
        // Remaining tokens: "*** Sum" -> the season code is the last word that names a season; "- 30 days" sets
        // this month's length; anything else is kept as written.
        std::vector<std::string> words;
        {
            std::istringstream in(rest);
            for (std::string w; in >> w;) words.push_back(w);
        }
        for (std::size_t w = 0; w + 1 < words.size(); ++w)
            if (!words[w].empty() && std::all_of(words[w].begin(), words[w].end(), ::isdigit) &&
                toLower(words[w + 1]).rfind("day", 0) == 0) {
                m.days = std::clamp(std::stoi(words[w]), 1, 999);
                words.erase(words.begin() + static_cast<long>(w), words.begin() + static_cast<long>(w) + 2);
                if (w > 0 && words[w - 1] == "-") words.erase(words.begin() + static_cast<long>(w) - 1);
                break;
            }
        if (!words.empty() && words.back().find_first_not_of('*') != std::string::npos) {
            m.season = seasonFor(words.back(), c.seasons);
            if (!m.season.empty()) {
                m.seasonCode = words.back();
                words.pop_back();
            }
        }
        // Plain words after the first belong to the name ("Month 1", "High Sun").
        if (paren == std::string::npos)
            while (!words.empty() && std::isalnum(static_cast<unsigned char>(words.front()[0]))) {
                m.name += " " + words.front();
                words.erase(words.begin());
            }
        for (const auto& w : words) m.marks += (m.marks.empty() ? "" : " ") + w;
        if (!m.name.empty()) c.months.push_back(std::move(m));
    }
    if (weekLength > 0) c.weekdays.resize(static_cast<std::size_t>(weekLength));
    // Holidays: an undated top-level bullet is a region; a dated bullet ("Celis 14: Festival") is a holiday in the
    // region above it.
    std::string region;
    for (const auto& line : holidayLines) {
        const std::string t = trim(line);
        if (t.size() < 2 || (t[0] != '-' && t[0] != '*')) continue;
        const std::string item = trim(t.substr(1));
        const bool top = !line.empty() && line[0] != ' ' && line[0] != '\t';
        if (item.empty()) continue;
        std::size_t split = item.find(':');
        if (split == std::string::npos) split = item.find(" - ");
        Holiday h;
        if (split != std::string::npos && parseHolidayDate(item.substr(0, split), c, h)) {
            h.name = trim(item.substr(split + (item[split] == ':' ? 1 : 3)));
            h.region = top ? "" : region;
            c.holidays.push_back(h);
        } else if (top) {
            region = item;
            c.holidayRegions.push_back(region);
        }
    }
    return c;
}

bool parseHolidayDate(const std::string& text, const Calendar& c, Holiday& out) {
    const std::string t = toLower(trim(text));
    int month = -1;
    std::size_t at = std::string::npos, length = 0;
    for (std::size_t m = 0; m < c.months.size(); ++m) {
        const std::string name = toLower(c.months[m].name);
        const auto pos = t.find(name);
        if (!name.empty() && pos != std::string::npos && name.size() > length) {
            month = static_cast<int>(m);
            at = pos;
            length = name.size();
        }
    }
    if (month < 0) return false;
    // The numbers around the name: "Celis 14", "Kholm 20-22", "14th of Celis".
    const std::string rest = t.substr(0, at) + " " + t.substr(at + length);
    std::vector<int> numbers;
    for (std::size_t i = 0; i < rest.size();) {
        if (std::isdigit(static_cast<unsigned char>(rest[i]))) {
            std::size_t j = i;
            while (j < rest.size() && std::isdigit(static_cast<unsigned char>(rest[j]))) ++j;
            numbers.push_back(std::stoi(rest.substr(i, std::min<std::size_t>(j - i, 6))));
            i = j;
        } else {
            ++i;
        }
    }
    const int days = c.months[static_cast<std::size_t>(month)].days;
    if (numbers.empty() || numbers.size() > 2 || numbers[0] < 1 || numbers[0] > days) return false;
    out.month = month;
    out.day = numbers[0];
    out.endDay = numbers.size() == 2 && numbers[1] > numbers[0] && numbers[1] <= days ? numbers[1] : 0;
    return true;
}

std::string formatHolidayDate(const Holiday& h, const Calendar& c) {
    const std::string month = h.month >= 0 && h.month < static_cast<int>(c.months.size())
                                  ? c.months[static_cast<std::size_t>(h.month)].name
                                  : "?";
    return month + " " + std::to_string(h.day) + (h.endDay > h.day ? "-" + std::to_string(h.endDay) : "");
}

std::vector<WorldEvent> holidayEvents(const Calendar& c) {
    std::vector<WorldEvent> out;
    for (const auto& h : c.holidays) {
        const std::string text = h.name + (h.region.empty() ? "" : " (" + h.region + ")");
        for (int d = h.day; d <= std::max(h.day, h.endDay); ++d) out.push_back({0, h.month, d, text});
    }
    return out;
}

namespace {

// The note with the body of the section whose heading starts with `key` replaced by `body` (added at the end
// when there's no such section).
std::string replaceSection(const std::string& markdown, const std::string& key, const std::string& heading,
                           const std::vector<std::string>& body) {
    const auto all = lines(markdown);
    std::vector<std::string> out;
    bool found = false;
    for (std::size_t i = 0; i < all.size(); ++i) {
        out.push_back(all[i]);
        if (found || headingOf(all[i]).rfind(key, 0) != 0) continue;
        found = true;
        std::size_t end = i + 1;
        while (end < all.size() && headingOf(all[end]).empty()) ++end;
        out.emplace_back("");
        out.insert(out.end(), body.begin(), body.end());
        if (end < all.size()) out.emplace_back("");
        i = end - 1;
    }
    if (!found) {
        while (!out.empty() && trim(out.back()).empty()) out.pop_back();
        out.emplace_back("");
        out.push_back(heading);
        out.emplace_back("");
        out.insert(out.end(), body.begin(), body.end());
    }
    std::string text;
    for (const auto& l : out) text += l + "\n";
    return text;
}

} // namespace

std::string calendarNoteWithMonths(const std::string& markdown, const Calendar& c) {
    bool same = true;
    for (const auto& m : c.months) same = same && m.days == c.months.front().days;
    const auto all = lines(markdown);
    std::vector<std::string> out;
    bool inMonths = false, written = false, sawMonths = false;
    auto writeList = [&] {
        for (std::size_t i = 0; i < c.months.size(); ++i) {
            const auto& m = c.months[i];
            // The season as it was written when it's the same season, else its name.
            const std::string code =
                m.season.empty()
                    ? ""
                    : (!m.seasonCode.empty() && seasonFor(m.seasonCode, c.seasons) == m.season ? m.seasonCode
                                                                                               : m.season);
            std::string line = std::to_string(i + 1) + ". " + trim(m.name);
            if (!trim(m.note).empty()) line += " (" + trim(m.note) + ")";
            if (!trim(m.marks).empty()) line += " " + trim(m.marks);
            if (!code.empty()) line += " " + code;
            if (!same) line += " - " + std::to_string(m.days) + " days";
            out.push_back(line);
        }
        written = true;
    };
    for (const auto& line : all) {
        const std::string h = headingOf(line);
        if (!h.empty()) {
            if (inMonths && !written) writeList();
            inMonths = h.rfind("month", 0) == 0;
            sawMonths = sawMonths || inMonths;
            out.push_back(line);
            continue;
        }
        std::string item;
        if (inMonths && numberedItem(line, item)) {
            if (!written) writeList();
            continue;
        }
        // "13 months, 28 days each ...": the numbers follow the list.
        if (inMonths && numberBefore(line, "days each") > 0 && !c.months.empty()) {
            std::string l = line;
            const std::string lower = toLower(l);
            const auto daysAt = lower.find("days each");
            std::size_t end = daysAt;
            while (end > 0 && l[end - 1] == ' ') --end;
            std::size_t start = end;
            while (start > 0 && std::isdigit(static_cast<unsigned char>(l[start - 1]))) --start;
            if (same) l = l.substr(0, start) + std::to_string(c.months.front().days) + l.substr(end);
            const auto monthsAt = toLower(l).find(" months");
            if (monthsAt != std::string::npos) {
                std::size_t ms = monthsAt;
                while (ms > 0 && std::isdigit(static_cast<unsigned char>(l[ms - 1]))) --ms;
                if (ms < monthsAt) l = l.substr(0, ms) + std::to_string(c.months.size()) + l.substr(monthsAt);
            }
            out.push_back(l);
            continue;
        }
        out.push_back(line);
    }
    if (inMonths && !written) writeList();
    std::string text;
    for (const auto& l : out) text += l + "\n";
    if (!sawMonths) {
        std::vector<std::string> body{std::to_string(c.months.size()) + " months, " +
                                          std::to_string(c.months.empty() ? 30 : c.months.front().days) + " days each",
                                      ""};
        out.clear();
        writeList();
        body.insert(body.end(), out.begin(), out.end());
        return replaceSection(markdown, "month", "## Months", body);
    }
    if (!markdown.empty() && markdown.back() != '\n' && !text.empty()) text.pop_back();
    return text;
}

std::string calendarNoteWithHolidays(const std::string& markdown, const Calendar& c) {
    std::vector<std::string> body;
    std::vector<std::string> regions = c.holidayRegions;
    for (const auto& h : c.holidays)
        if (!h.region.empty() && std::find(regions.begin(), regions.end(), h.region) == regions.end())
            regions.push_back(h.region);
    const auto line = [&](const Holiday& h) { return formatHolidayDate(h, c) + ": " + trim(h.name); };
    for (const auto& h : c.holidays)
        if (h.region.empty()) body.push_back("- " + line(h));
    for (const auto& r : regions) {
        body.push_back("- " + r);
        for (const auto& h : c.holidays)
            if (h.region == r) body.push_back("\t- " + line(h));
    }
    std::string text = replaceSection(markdown, "holiday", "## Holidays", body);
    if (!markdown.empty() && markdown.back() != '\n' && !text.empty()) text.pop_back();
    return text;
}

std::string calendarNoteWithWeekdays(const std::string& markdown, const std::vector<std::string>& weekdays) {
    const auto all = lines(markdown);
    std::vector<std::string> out;
    bool inDays = false, written = false, sawDays = false;
    auto writeList = [&] {
        for (std::size_t i = 0; i < weekdays.size(); ++i)
            out.push_back(std::to_string(i + 1) + ". " + trim(weekdays[i]));
        written = true;
    };
    for (std::size_t i = 0; i < all.size(); ++i) {
        const std::string& line = all[i];
        const std::string h = headingOf(line);
        if (!h.empty()) {
            if (inDays && !written) writeList();
            inDays = h.rfind("day", 0) == 0;
            sawDays = sawDays || inDays;
            out.push_back(line);
            continue;
        }
        std::string item;
        if (inDays && numberedItem(line, item)) {
            if (!written) writeList(); // replace the old list in place
            continue;
        }
        out.push_back(line);
    }
    if (inDays && !written) writeList();
    if (!sawDays) {
        out.emplace_back("");
        out.emplace_back("## Days");
        out.emplace_back("");
        writeList();
    }
    std::string text;
    for (const auto& l : out) text += l + "\n";
    if (!markdown.empty() && markdown.back() != '\n' && !text.empty()) text.pop_back();
    return text;
}

long long toMinutes(const GameTime& t, const Calendar& c) {
    long long days = static_cast<long long>(t.year - 1) * c.daysPerYear();
    for (int m = 0; m < t.month && m < static_cast<int>(c.months.size()); ++m)
        days += c.months[static_cast<std::size_t>(m)].days;
    days += t.day - 1;
    return days * 1440 + t.minute;
}

GameTime fromMinutes(long long minutes, const Calendar& c) {
    GameTime t;
    if (minutes < 0) minutes = 0;
    t.minute = static_cast<int>(minutes % 1440);
    long long days = minutes / 1440;
    const int perYear = c.daysPerYear();
    t.year = static_cast<int>(days / perYear) + 1;
    days %= perYear;
    t.month = 0;
    while (t.month + 1 < static_cast<int>(c.months.size()) &&
           days >= c.months[static_cast<std::size_t>(t.month)].days) {
        days -= c.months[static_cast<std::size_t>(t.month)].days;
        ++t.month;
    }
    t.day = static_cast<int>(days) + 1;
    return t;
}

GameTime advance(const GameTime& t, long long minutes, const Calendar& c) {
    if (!c.valid()) return t;
    return fromMinutes(toMinutes(t, c) + minutes, c);
}

std::string timeOfDay(int minute) {
    const int h = minute / 60;
    if (h < 5) return "night";
    if (h < 7) return "dawn";
    if (h < 12) return "morning";
    if (h < 14) return "midday";
    if (h < 18) return "afternoon";
    if (h < 20) return "dusk";
    return "night";
}

std::string seasonOf(const GameTime& t, const Calendar& c) {
    if (t.month < 0 || t.month >= static_cast<int>(c.months.size())) return "";
    return c.months[static_cast<std::size_t>(t.month)].season;
}

int weekdayOf(const GameTime& t, const Calendar& c) { return weekdayIndex(t, c); }

std::vector<WorldEvent> eventsOn(const std::vector<WorldEvent>& events, int year, int month, int day) {
    std::vector<WorldEvent> out;
    for (const auto& e : events)
        if ((e.year == 0 || e.year == year) && e.month == month && e.day == day) out.push_back(e);
    return out;
}

int weekdayIndex(const GameTime& t, const Calendar& c) {
    const int week = std::max<int>(1, static_cast<int>(c.weekdays.size()));
    return static_cast<int>((toMinutes(t, c) / 1440) % week);
}

std::string formatGameTime(const GameTime& t, const Calendar& c) {
    if (!c.valid()) return "";
    char clock[16];
    std::snprintf(clock, sizeof(clock), "%02d:%02d", t.minute / 60, t.minute % 60);
    std::string s;
    if (!c.weekdays.empty()) s = c.weekdayName(weekdayIndex(t, c)) + ", ";
    s += std::to_string(t.day) + " " +
         c.months[static_cast<std::size_t>(std::clamp(t.month, 0, static_cast<int>(c.months.size()) - 1))].name +
         ", Year " + std::to_string(t.year) + ", " + clock + " (" + timeOfDay(t.minute) + ")";
    return s;
}

std::string formatGameDay(const GameTime& t, const Calendar& c) {
    if (!c.valid()) return "";
    std::string s;
    const int weekday = weekdayIndex(t, c);
    if (weekday < static_cast<int>(c.weekdays.size()) && !trim(c.weekdays[static_cast<std::size_t>(weekday)]).empty())
        s = trim(c.weekdays[static_cast<std::size_t>(weekday)]) + ", ";
    return s + std::to_string(t.day) + " " +
           c.months[static_cast<std::size_t>(std::clamp(t.month, 0, static_cast<int>(c.months.size()) - 1))].name +
           ", Year " + std::to_string(t.year);
}

std::string gameTimeToString(const GameTime& t) {
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%d-%02d-%02d %02d:%02d", t.year, t.month + 1, t.day, t.minute / 60,
                  t.minute % 60);
    return buffer;
}

GameTime gameTimeFromString(const std::string& text, const Calendar& c) {
    GameTime t;
    int y = 0, m = 0, d = 0, hh = 8, mm = 0;
    const int n = std::sscanf(text.c_str(), "%d-%d-%d %d:%d", &y, &m, &d, &hh, &mm);
    if (n < 3) return t;
    t.year = std::max(1, y);
    t.month = std::clamp(m - 1, 0, std::max(0, static_cast<int>(c.months.size()) - 1));
    const int monthDays = c.valid() ? c.months[static_cast<std::size_t>(t.month)].days : 30;
    t.day = std::clamp(d, 1, monthDays);
    t.minute = std::clamp(hh, 0, 23) * 60 + std::clamp(mm, 0, 59);
    return t;
}

double paceMph(TravelPace pace) { return pace == TravelPace::Slow ? 2.0 : pace == TravelPace::Fast ? 4.0 : 3.0; }

TravelResult planTravel(const TravelPlan& plan) {
    TravelResult r;
    r.mph = plan.mph > 0 ? plan.mph : paceMph(plan.pace);
    if (plan.difficultTerrain) r.mph /= 2.0;
    r.hours = r.mph > 0 ? std::max(0.0, plan.miles) / r.mph : 0.0;
    const double perDay = std::max(1.0, plan.hoursPerDay);
    r.days = std::max(1, static_cast<int>(std::ceil(r.hours / perDay - 1e-9)));
    r.hoursLastDay = r.hours - perDay * (r.days - 1);
    // Forced march: each hour past 8 in a day calls for a CON save, DC 10 + 1 per hour past 8.
    const int extra = static_cast<int>(std::ceil(std::min(perDay, r.hours) - 8.0 - 1e-9));
    for (int h = 1; h <= extra; ++h) r.forcedMarchDcs.push_back(10 + h);
    if (plan.mph <= 0) {
        if (plan.pace == TravelPace::Fast)
            r.paceEffect = "Fast pace: -5 to passive Wisdom (Perception)";
        else if (plan.pace == TravelPace::Slow)
            r.paceEffect = "Slow pace: the group can travel stealthily";
        else
            r.paceEffect = "Normal pace";
    }
    return r;
}

namespace {

// "Celis 14" or "Celis 14, 3" (month by name or number) -> event date; false if it doesn't parse.
bool parseEventDate(const std::string& text, const Calendar& c, WorldEvent& e) {
    std::string t = trim(text);
    int year = 0;
    if (const auto comma = t.find(','); comma != std::string::npos) {
        year = std::atoi(t.c_str() + comma + 1);
        if (year <= 0) return false;
        t = trim(t.substr(0, comma));
    }
    const auto space = t.find_last_of(' ');
    if (space == std::string::npos) return false;
    const std::string monthText = toLower(trim(t.substr(0, space)));
    const int day = std::atoi(t.c_str() + space + 1);
    int month = -1;
    for (std::size_t i = 0; i < c.months.size(); ++i)
        if (toLower(c.months[i].name) == monthText) month = static_cast<int>(i);
    if (month < 0 && !monthText.empty() && std::all_of(monthText.begin(), monthText.end(), ::isdigit))
        month = std::atoi(monthText.c_str()) - 1;
    if (month < 0 || month >= static_cast<int>(c.months.size())) return false;
    if (day < 1 || day > c.months[static_cast<std::size_t>(month)].days) return false;
    e.year = year;
    e.month = month;
    e.day = day;
    return true;
}

std::size_t eventsSection(const std::string& body) {
    std::istringstream in(body);
    std::string line;
    std::size_t pos = 0;
    while (std::getline(in, line)) {
        const std::string t = toLower(trim(line));
        if (t.rfind("## events", 0) == 0) return pos;
        pos += line.size() + 1;
    }
    return std::string::npos;
}

} // namespace

std::vector<WorldEvent> parseCalendarEvents(const std::string& markdown, const Calendar& c) {
    std::vector<WorldEvent> events;
    if (!c.valid()) return events;
    const auto start = eventsSection(markdown);
    if (start == std::string::npos) return events;
    std::istringstream in(markdown.substr(start));
    std::string line;
    std::getline(in, line); // the heading
    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.rfind('#', 0) == 0) break; // next section
        if (t.rfind("- ", 0) != 0 && t.rfind("* ", 0) != 0) continue;
        const std::string item = trim(t.substr(2));
        const auto colon = item.find(':');
        if (colon == std::string::npos) continue;
        WorldEvent e;
        e.text = trim(item.substr(colon + 1));
        if (!e.text.empty() && parseEventDate(item.substr(0, colon), c, e)) events.push_back(e);
    }
    return events;
}

std::optional<WorldEvent> questDeadline(const std::string& title, const std::string& notes, const Calendar& c) {
    if (!c.valid()) return std::nullopt;
    std::istringstream in(notes);
    std::string line;
    while (std::getline(in, line)) {
        std::string t = trim(line);
        while (!t.empty() && (t[0] == '-' || t[0] == '*' || t[0] == ' ')) t.erase(0, 1);
        std::string lower = toLower(t);
        if (lower.rfind("deadline", 0) != 0) continue;
        const auto colon = t.find(':');
        if (colon == std::string::npos) continue;
        std::string date = trim(t.substr(colon + 1));
        while (!date.empty() && (date.back() == '.' || date.back() == '*')) date.pop_back();
        while (!date.empty() && (date[0] == '*' || date[0] == ' ')) date.erase(0, 1);
        WorldEvent e;
        if (!parseEventDate(date, c, e)) continue;
        e.text = trim(title) + " (deadline)";
        return e;
    }
    return std::nullopt;
}

std::string formatEventDate(const WorldEvent& e, const Calendar& c) {
    const std::string month = e.month >= 0 && e.month < static_cast<int>(c.months.size())
                                  ? c.months[static_cast<std::size_t>(e.month)].name
                                  : std::to_string(e.month + 1);
    return month + " " + std::to_string(e.day) + (e.year > 0 ? ", " + std::to_string(e.year) : "");
}

std::string calendarNoteWithEvent(const std::string& markdown, const WorldEvent& e, const Calendar& c) {
    const std::string item = "- " + formatEventDate(e, c) + ": " + trim(e.text) + "\n";
    const auto start = eventsSection(markdown);
    if (start == std::string::npos) {
        std::string out = markdown;
        if (!out.empty() && out.back() != '\n') out += "\n";
        return out + "\n## Events\n\n" + item;
    }
    // Insert after the last list item of the section (or right after the heading).
    std::size_t insert = markdown.find('\n', start);
    insert = insert == std::string::npos ? markdown.size() : insert + 1;
    std::size_t pos = insert;
    while (pos < markdown.size()) {
        const auto end = markdown.find('\n', pos);
        const std::string line = trim(markdown.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
        if (line.rfind('#', 0) == 0) break;
        const std::size_t next = end == std::string::npos ? markdown.size() : end + 1;
        if (line.rfind("- ", 0) == 0 || line.rfind("* ", 0) == 0) insert = next;
        pos = next;
    }
    std::string out = markdown;
    if (insert > 0 && insert == out.size() && out.back() != '\n') out += "\n", ++insert;
    out.insert(insert, item);
    return out;
}

std::vector<WorldEvent> eventsPassed(const std::vector<WorldEvent>& events, const GameTime& from, const GameTime& to,
                                     const Calendar& c) {
    std::vector<WorldEvent> passed;
    if (!c.valid()) return passed;
    // An event happens on its day: it's passed when the clock moves into that day.
    const long long fromDay = toMinutes(from, c) / 1440, toDay = toMinutes(to, c) / 1440;
    if (toDay <= fromDay) return passed;
    for (const auto& e : events) {
        const int first = e.year > 0 ? e.year : from.year, last = e.year > 0 ? e.year : to.year;
        for (int year = first; year <= last; ++year) {
            const long long day = toMinutes(GameTime{year, e.month, e.day, 0}, c) / 1440;
            if (day > fromDay && day <= toDay) {
                passed.push_back(e);
                break;
            }
        }
    }
    return passed;
}

std::vector<std::pair<int, WorldEvent>> upcomingEvents(const std::vector<WorldEvent>& events, const GameTime& now,
                                                       int days, const Calendar& c) {
    std::vector<std::pair<int, WorldEvent>> out;
    if (!c.valid()) return out;
    const long long today = toMinutes(GameTime{now.year, now.month, now.day, 0}, c) / 1440;
    for (const auto& e : events) {
        for (int year = now.year; year <= now.year + 1; ++year) {
            if (e.year > 0 && e.year != year) continue;
            const long long day = toMinutes(GameTime{year, e.month, e.day, 0}, c) / 1440;
            if (day >= today && day - today <= days) {
                out.emplace_back(static_cast<int>(day - today), e);
                break;
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    return out;
}

std::string forcedMarchText(const std::vector<int>& dcs) {
    if (dcs.empty()) return "";
    std::string hours;
    for (std::size_t i = 0; i < dcs.size(); ++i)
        hours += (i ? ", hour " : "hour ") + std::to_string(9 + i) + ": DC " + std::to_string(dcs[i]);
    const bool one = dcs.size() == 1;
    return "Forced march: " + std::to_string(dcs.size()) + " Constitution save" + (one ? "" : "s") +
           " each day, one for each hour past 8 (" + hours + "). Each failure means a level of exhaustion.";
}

} // namespace dnd
