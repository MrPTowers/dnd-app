#include "core/timeline.h"

#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <limits>
#include <regex>
#include <sstream>

namespace dnd {

bool WorldTimeline::empty() const {
    for (const auto& e : eras)
        if (!e.dates.empty()) return false;
    return true;
}

namespace {

std::string escapeRegex(const std::string& s) {
    static const std::string special = R"(\^$.|?*+()[]{})";
    std::string out;
    for (char c : s) {
        if (special.find(c) != std::string::npos) out += '\\';
        out += c;
    }
    return out;
}

int monthIndex(const Calendar& c, const std::string& name) {
    for (std::size_t i = 0; i < c.months.size(); ++i)
        if (toLower(c.months[i].name) == toLower(name)) return static_cast<int>(i);
    return -1;
}

std::string ordinal(int n) {
    const int t = n % 100, u = n % 10;
    const char* suffix = (t >= 11 && t <= 13) ? "th" : u == 1 ? "st" : u == 2 ? "nd" : u == 3 ? "rd" : "th";
    return std::to_string(n) + suffix;
}

// Leading indentation in levels: a tab is one; spaces count in the note's own unit (2 or 4).
int indentLevel(const std::string& line, int spaceUnit) {
    int tabs = 0, spaces = 0;
    for (char c : line) {
        if (c == '\t')
            ++tabs;
        else if (c == ' ')
            ++spaces;
        else
            break;
    }
    return tabs + spaces / std::max(1, spaceUnit);
}

bool isBullet(const std::string& t) { return t.size() >= 2 && (t[0] == '-' || t[0] == '*') && t[1] == ' '; }

std::string stripMarks(std::string s) {
    for (std::size_t at; (at = s.find("\xC2\xA0")) != std::string::npos;) s.replace(at, 2, " ");
    s = trim(s);
    while (!s.empty() && s.back() == ':') s.pop_back();
    s = trim(s);
    if (s.size() >= 4 && s.compare(0, 2, "**") == 0 && s.compare(s.size() - 2, 2, "**") == 0)
        s = trim(s.substr(2, s.size() - 4));
    while (!s.empty() && s.back() == ':') s.pop_back();
    return trim(s);
}

// A party group's bullet: "Party 1", "**Party 1**", or any bold-only bullet ("**The Wanderers**").
bool partyHeader(const std::string& text, std::string& name) {
    const std::string t = trim(text);
    const bool bold = t.size() >= 4 && t.compare(0, 2, "**") == 0 &&
                      (t.compare(t.size() - 2, 2, "**") == 0 || t.compare(t.size() - 3, 3, "**:") == 0) &&
                      t.find("**", 2) >= t.size() - 3;
    name = stripMarks(t);
    if (bold && !name.empty()) return true;
    static const std::regex party(R"(^party\s+\S+$)", std::regex::icase);
    return std::regex_match(name, party);
}

// "Party 1 heads to the bridge": the party a plain entry names first ("" = none).
// A party's group line: bold, which reads back as a party whatever the name; a bullet-style note's "Party 1" stays
// plain, as the note writes it.
std::string partyLine(const std::string& name, bool bulletStyle) {
    std::string plain;
    if (bulletStyle && partyHeader(name, plain)) return name;
    return "**" + name + "**";
}
std::string partyPrefix(const std::string& text) {
    static const std::regex party(R"(^(party\s+[0-9A-Za-z]+)\b.*)", std::regex::icase);
    std::smatch m;
    return std::regex_match(text, m, party) ? m[1].str() : "";
}

std::string sentenceCase(const std::string& s) {
    if (std::any_of(s.begin(), s.end(), [](unsigned char c) { return std::islower(c); })) return s;
    std::string out = toLower(s);
    for (auto& c : out)
        if (std::isalpha(static_cast<unsigned char>(c))) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            break;
        }
    return out;
}

} // namespace

TimelineDate parseTimelineDate(const std::string& raw, const Calendar& calendar, int carryYear,
                               const std::string& carryEra) {
    TimelineDate d;
    d.label = trim(raw);
    std::string text = stripMarks(raw);
    for (auto& c : text)
        if (c == '\t') c = ' ';
    // Collapse runs of spaces.
    std::string t;
    for (char c : text)
        if (!(c == ' ' && !t.empty() && t.back() == ' ')) t += c;
    t = trim(t);
    if (t.empty()) return d;
    std::smatch m;
    static const std::regex longAgo(R"(^(long\s+time\s+ago|long\s+ago|ages\s+ago|in\s+ancient\s+times)$)",
                                    std::regex::icase);
    static const std::regex yearsAgo(R"(^(\d+)\s+years?\s+ago$)", std::regex::icase);
    static const std::regex yearOnly(R"(^year\s+(\d+)\s*([A-Za-z.]{0,6})$)", std::regex::icase);
    if (std::regex_match(t, longAgo)) {
        d.kind = TimelineDate::Kind::LongAgo;
        return d;
    }
    if (std::regex_match(t, m, yearsAgo)) {
        d.kind = TimelineDate::Kind::YearsAgo;
        d.yearsAgo = std::stoi(m[1].str());
        return d;
    }
    if (std::regex_match(t, m, yearOnly)) {
        d.kind = TimelineDate::Kind::Year;
        d.year = std::stoi(m[1].str());
        d.era = m[2].str();
        return d;
    }
    if (calendar.months.empty()) return d;
    std::string months;
    for (const auto& mo : calendar.months) months += (months.empty() ? "" : "|") + escapeRegex(mo.name);
    // "7th of Arcanus year 357 PC", "Mutal YEAR 357 PC", "14 Arcanus 357 PC", "15th of Arcanus"
    const std::regex dayFirst("^(?:(\\d+)(?:st|nd|rd|th)?(?:\\s+of)?\\s+)?(" + months +
                                  ")(?:,?\\s+(?:year\\s+)?(\\d+)\\s*([A-Za-z.]{0,6}))?$",
                              std::regex::icase);
    // "Arcanus 14", "Arcanus 14, 357"
    const std::regex monthFirst("^(" + months +
                                    ")\\s+(\\d+)(?:st|nd|rd|th)?(?:,?\\s+(?:year\\s+)?(\\d+)\\s*([A-Za-z.]{0,6}))?$",
                                std::regex::icase);
    int day = 0, year = 0, month = -1;
    std::string era;
    if (std::regex_match(t, m, dayFirst)) {
        if (m[1].matched) day = std::stoi(m[1].str());
        month = monthIndex(calendar, m[2].str());
        if (m[3].matched) year = std::stoi(m[3].str()), era = m[4].str();
    } else if (std::regex_match(t, m, monthFirst)) {
        month = monthIndex(calendar, m[1].str());
        day = std::stoi(m[2].str());
        if (m[3].matched) year = std::stoi(m[3].str()), era = m[4].str();
    } else {
        return d;
    }
    if (month < 0) return d;
    if (day > calendar.months[static_cast<std::size_t>(month)].days) return d;
    d.kind = day > 0 ? TimelineDate::Kind::Day : TimelineDate::Kind::Month;
    d.month = month;
    d.day = day;
    d.year = year ? year : carryYear;
    d.era = year ? era : carryEra;
    return d;
}

std::string formatTimelineDate(const TimelineDate& d, const Calendar& calendar) {
    const auto yearText = [&d]() {
        return d.year ? " " + std::to_string(d.year) + (d.era.empty() ? "" : " " + d.era) : std::string();
    };
    const std::string month = d.month >= 0 && d.month < static_cast<int>(calendar.months.size())
                                  ? calendar.months[static_cast<std::size_t>(d.month)].name
                                  : "";
    switch (d.kind) {
    case TimelineDate::Kind::LongAgo: return "Long time ago";
    case TimelineDate::Kind::YearsAgo:
        return std::to_string(d.yearsAgo) + (d.yearsAgo == 1 ? " year ago" : " years ago");
    case TimelineDate::Kind::Year: return "Year " + std::to_string(d.year) + (d.era.empty() ? "" : " " + d.era);
    case TimelineDate::Kind::Month: return month + yearText();
    case TimelineDate::Kind::Day: return std::to_string(d.day) + " " + month + yearText();
    case TimelineDate::Kind::Undated: break;
    }
    return stripMarks(d.label);
}

WorldTimeline parseTimeline(const std::string& markdown, const Calendar& calendar) {
    WorldTimeline tl;
    std::vector<std::string> lines;
    {
        std::istringstream in(markdown);
        for (std::string l; std::getline(in, l);) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            for (std::size_t at; (at = l.find("\xC2\xA0")) != std::string::npos;)
                l.replace(at, 2, " "); // no-break spaces
            lines.push_back(l);
        }
    }
    std::size_t start = 0;
    if (!lines.empty() && trim(lines[0]) == "---")
        for (std::size_t i = 1; i < lines.size(); ++i)
            if (trim(lines[i]) == "---") {
                for (std::size_t k = 0; k <= i; ++k) tl.frontmatter += lines[k] + "\n";
                start = i + 1;
                break;
            }
    // The note's space unit for indentation: its smallest space indent (2 by default).
    int unit = 0;
    for (std::size_t i = start; i < lines.size(); ++i) {
        const auto& l = lines[i];
        const std::size_t sp = l.find_first_not_of(' ');
        if (sp != std::string::npos && sp > 0 && l[0] == ' ' && isBullet(l.substr(sp)))
            unit = unit ? std::min(unit, static_cast<int>(sp)) : static_cast<int>(sp);
    }
    if (unit == 0) unit = 2;

    tl.eras.push_back({});
    int carryYear = 0;
    std::string carryEra;
    TimelineDate* date = nullptr;
    std::string party;   // the party group we're in
    int partyLevel = -1; // its bullet's level
    TimelineEntry* last = nullptr;
    int lastLevel = 0;
    const auto newDate = [&](TimelineDate d, int line, bool bullet) {
        if (d.kind == TimelineDate::Kind::Year || d.kind == TimelineDate::Kind::Month ||
            d.kind == TimelineDate::Kind::Day) {
            if (d.year) carryYear = d.year;
            if (!d.era.empty() || d.kind == TimelineDate::Kind::Year) carryEra = d.era;
        }
        d.line = line;
        d.endLine = line + 1;
        d.bullet = bullet;
        tl.eras.back().dates.push_back(std::move(d));
        date = &tl.eras.back().dates.back();
        party.clear();
        partyLevel = -1;
        last = nullptr;
    };
    const auto ensureDate = [&](int line) {
        if (!date) {
            TimelineDate d; // entries before any date
            newDate(d, line, false);
            date->line = -1;
        }
    };
    for (std::size_t i = start; i < lines.size(); ++i) {
        const std::string& raw = lines[i];
        const std::string t = trim(raw);
        if (t.empty()) continue;
        const int line = static_cast<int>(i);
        if (t[0] == '#') {
            const std::size_t hashes = t.find_first_not_of('#');
            const std::string title = stripMarks(t.substr(hashes == std::string::npos ? t.size() : hashes));
            if (hashes <= 2) { // an era
                if (!tl.eras.back().title.empty() || !tl.eras.back().dates.empty()) tl.eras.push_back({});
                tl.eras.back().title = title;
                tl.eras.back().line = line;
                date = nullptr;
                last = nullptr;
            } else {
                newDate(parseTimelineDate(title, calendar, carryYear, carryEra), line, false);
                if (date->kind == TimelineDate::Kind::Undated) date->label = title;
            }
            continue;
        }
        const int level = indentLevel(raw, unit);
        const bool bullet = isBullet(t);
        const std::string text = bullet ? trim(t.substr(2)) : t;
        if (level == 0) {
            const TimelineDate d = parseTimelineDate(text, calendar, carryYear, carryEra);
            if (d.kind != TimelineDate::Kind::Undated) {
                newDate(d, line, bullet);
                continue;
            }
        }
        ensureDate(line);
        date->endLine = line + 1;
        const int base = date->bullet ? 1 : 0;
        const int rel = level - base;
        if (!bullet && rel <= 0 && last) { // a plain line: carries on the entry before
            last->text += " " + text;
            last->endLine = line + 1;
            continue;
        }
        std::string name;
        if (rel <= 0) {
            if (bullet && partyHeader(text, name)) {
                party = name;
                partyLevel = level;
                last = nullptr;
                continue;
            }
            party.clear();
            partyLevel = -1;
            date->entries.push_back({text, partyPrefix(text), {}, line, line + 1});
            last = &date->entries.back();
            lastLevel = level;
        } else if (last && (party.empty() || level != partyLevel + 1)) { // deeper: a detail of the entry above
            last->details.push_back(std::string(static_cast<std::size_t>(std::max(0, level - lastLevel - 1) * 2), ' ') +
                                    text);
            last->endLine = line + 1;
        } else { // an entry in the party's group (or the first under a date)
            date->entries.push_back({text, party, {}, line, line + 1});
            last = &date->entries.back();
            lastLevel = level;
        }
    }
    // Drop an empty first era (no title, no dates).
    if (tl.eras.size() > 1 && tl.eras.front().title.empty() && tl.eras.front().dates.empty())
        tl.eras.erase(tl.eras.begin());
    return tl;
}

std::string timelineTidyText(const WorldTimeline& timeline, const Calendar& calendar) {
    std::string out = timeline.frontmatter;
    bool firstBlock = true;
    const auto blank = [&]() {
        if (!firstBlock) out += "\n";
        firstBlock = false;
    };
    for (const auto& era : timeline.eras) {
        if (!era.title.empty()) {
            blank();
            out += "## " + sentenceCase(era.title) + "\n";
        }
        for (const auto& d : era.dates) {
            blank();
            if (d.kind != TimelineDate::Kind::Undated || !d.label.empty())
                out += "### " + formatTimelineDate(d, calendar) + "\n";
            std::string group = "";
            for (const auto& e : d.entries) {
                std::string indent;
                std::string text = e.text;
                if (!e.party.empty()) {
                    if (e.party != group) out += "- **" + e.party + "**\n";
                    indent = "\t";
                    if (text.size() > e.party.size() && toLower(text.substr(0, e.party.size())) == toLower(e.party) &&
                        text[e.party.size()] == ' ')
                        text = trim(text.substr(e.party.size()));
                }
                group = e.party;
                out.append(indent).append("- ").append(text).append("\n");
                for (const auto& det : e.details) {
                    const std::size_t extra =
                        det.find_first_not_of(' ') == std::string::npos ? 0 : det.find_first_not_of(' ') / 2;
                    out += indent + "\t" + std::string(extra, '\t') + "- " + trim(det) + "\n";
                }
            }
        }
    }
    return out;
}

std::string addTimelineEntry(const std::string& markdown, const Calendar& calendar, const GameTime& when,
                             const std::string& party, const std::string& text, const std::string& era) {
    std::vector<std::string> lines;
    {
        std::istringstream in(markdown);
        for (std::string l; std::getline(in, l);) lines.push_back(l);
    }
    const bool finalNewline = markdown.empty() || markdown.back() == '\n';
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const auto key = [](int year, int month, int day) {
        return (static_cast<long long>(year) * 100 + month) * 100 + day;
    };
    const long long target = key(when.year, when.month, when.day);
    const TimelineDate* found = nullptr;
    const TimelineDate* before = nullptr; // the last dated day/month/year before it
    const TimelineDate* lastDate = nullptr;
    for (const auto& e : tl.eras)
        for (const auto& d : e.dates) {
            if (d.line >= 0) lastDate = &d;
            if (d.kind == TimelineDate::Kind::Day && d.month == when.month && d.day == when.day &&
                (d.year == when.year || d.year == 0))
                found = &d;
            const bool dated = d.kind == TimelineDate::Kind::Day || d.kind == TimelineDate::Kind::Month ||
                               d.kind == TimelineDate::Kind::Year;
            if (dated && d.year) {
                const long long k = key(d.year, d.kind == TimelineDate::Kind::Year ? -1 : d.month,
                                        d.kind == TimelineDate::Kind::Day ? d.day : 0);
                if (k < target) before = &d;
            }
        }
    const std::string entry = trim(text);
    if (entry.empty()) return markdown;
    std::vector<std::string> add;
    int at = static_cast<int>(lines.size());
    bool bulletStyle = false;
    if (found) {
        bulletStyle = found->bullet;
        const std::string in = bulletStyle ? "\t" : "";
        at = found->endLine;
        if (!party.empty()) {
            // The party's group under that date, if any: add at the end of it.
            int groupLine = -1, groupLevel = 0;
            for (int i = found->line + 1; i < found->endLine; ++i) {
                const std::string t = trim(lines[static_cast<std::size_t>(i)]);
                std::string name;
                if (isBullet(t) && partyHeader(t.substr(2), name) && toLower(name) == toLower(party)) {
                    groupLine = i;
                    groupLevel = indentLevel(lines[static_cast<std::size_t>(i)], 2);
                    break;
                }
            }
            if (groupLine >= 0) {
                at = groupLine + 1;
                while (at < found->endLine) {
                    const std::string& l = lines[static_cast<std::size_t>(at)];
                    if (!trim(l).empty() && indentLevel(l, 2) <= groupLevel) break;
                    ++at;
                }
                while (at > groupLine + 1 && trim(lines[static_cast<std::size_t>(at - 1)]).empty()) --at;
                add.push_back(in + "\t- " + entry);
            } else {
                add.push_back(in + "- " + partyLine(party, bulletStyle));
                add.push_back(in + "\t- " + entry);
            }
        } else {
            add.push_back(in + "- " + entry);
        }
    } else {
        // A new date, in the note's style, after the last date before it (or at the end).
        const TimelineDate* ref = before ? before : lastDate;
        bulletStyle = ref ? ref->bullet : false;
        at = ref ? ref->endLine : static_cast<int>(lines.size());
        if (before) { // after `before` and anything else up to the next date
            for (const auto& e : tl.eras)
                for (const auto& d : e.dates)
                    if (d.line > before->line && d.line >= 0) {
                        const bool dated = d.kind == TimelineDate::Kind::Day || d.kind == TimelineDate::Kind::Month;
                        const long long k = key(d.year, d.month, d.kind == TimelineDate::Kind::Day ? d.day : 0);
                        if (dated && d.year && k > target) goto placed;
                        at = d.endLine;
                    }
        placed:;
        }
        const std::string month = when.month >= 0 && when.month < static_cast<int>(calendar.months.size())
                                      ? calendar.months[static_cast<std::size_t>(when.month)].name
                                      : "?";
        const std::string eraText = era.empty() ? (ref ? ref->era : "") : era;
        const std::string in = bulletStyle ? "\t" : "";
        if (bulletStyle) {
            const bool sameYear = ref && ref->year == when.year;
            add.push_back(
                "- " + ordinal(when.day) + " of " + month +
                (sameYear ? "" : " YEAR " + std::to_string(when.year) + (eraText.empty() ? "" : " " + eraText)));
        } else {
            if (at > 0 && !trim(lines[static_cast<std::size_t>(at - 1)]).empty()) add.emplace_back("");
            add.push_back("### " + std::to_string(when.day) + " " + month + " " + std::to_string(when.year) +
                          (eraText.empty() ? "" : " " + eraText));
        }
        if (!party.empty()) {
            add.push_back(in + "- " + partyLine(party, bulletStyle));
            add.push_back(in + "\t- " + entry);
        } else {
            add.push_back(in + "- " + entry);
        }
    }
    lines.insert(lines.begin() + std::min<int>(at, static_cast<int>(lines.size())), add.begin(), add.end());
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) out += lines[i] + (i + 1 < lines.size() || finalNewline ? "\n" : "");
    return out;
}

// ---- Filtering and finding (#436) --------------------------------------------------------------

WorldTimeline filterTimeline(const WorldTimeline& timeline, const TimelineFilter& filter, const Calendar& calendar) {
    if (!filter.active()) return timeline;
    WorldTimeline out;
    out.frontmatter = timeline.frontmatter;
    const std::string query = trim(filter.query);
    for (std::size_t e = 0; e < timeline.eras.size(); ++e) {
        TimelineEra era;
        era.title = timeline.eras[e].title;
        if (filter.era < 0 || static_cast<std::size_t>(filter.era) == e) {
            for (const auto& d : timeline.eras[e].dates) {
                const bool dateMatches = !query.empty() && (containsIgnoreCase(d.label, query) ||
                                                            containsIgnoreCase(formatTimelineDate(d, calendar), query));
                TimelineDate kept = d;
                kept.entries.clear();
                for (const auto& entry : d.entries) {
                    if (filter.worldOnly && !entry.party.empty()) continue;
                    if (!filter.party.empty() && !entry.party.empty() && entry.party != filter.party) continue;
                    bool matches = query.empty() || dateMatches || containsIgnoreCase(entry.text, query) ||
                                   containsIgnoreCase(entry.party, query);
                    for (const auto& det : entry.details) matches = matches || containsIgnoreCase(det, query);
                    if (matches) kept.entries.push_back(entry);
                }
                if (!kept.entries.empty()) era.dates.push_back(std::move(kept));
            }
        }
        out.eras.push_back(std::move(era)); // kept even when empty: the era picker's indexes stay the same
    }
    return out;
}

std::vector<std::string> timelineParties(const WorldTimeline& timeline) {
    std::vector<std::string> out;
    for (const auto& era : timeline.eras)
        for (const auto& d : era.dates)
            for (const auto& entry : d.entries)
                if (!entry.party.empty() && std::find(out.begin(), out.end(), entry.party) == out.end())
                    out.push_back(entry.party);
    return out;
}

std::optional<long long> timelineDateKey(const TimelineDate& d, int currentYear) {
    using K = TimelineDate::Kind;
    const auto at = [](long long year, int month, int day) { return year * 10000 + (month + 1) * 100 + day; };
    const int year = d.year ? d.year : currentYear;
    switch (d.kind) {
    case K::LongAgo: return std::numeric_limits<long long>::min() / 2;
    case K::YearsAgo: return at(static_cast<long long>(currentYear) - d.yearsAgo, -1, 0);
    case K::Year: return at(year, -1, 0);
    case K::Month: return at(year, d.month, 0);
    case K::Day: return at(year, d.month, d.day);
    case K::Undated: break;
    }
    return std::nullopt;
}

int nearestTimelineDate(const WorldTimeline& timeline, const TimelineDate& target, int currentYear) {
    const auto want = timelineDateKey(target, currentYear);
    if (!want) return -1;
    int best = -1, index = 0;
    long long bestGap = 0;
    for (const auto& era : timeline.eras)
        for (const auto& d : era.dates) {
            if (const auto key = timelineDateKey(d, currentYear)) {
                const long long gap = *key > *want ? *key - *want : *want - *key;
                if (best < 0 || gap < bestGap) best = index, bestGap = gap;
            }
            ++index;
        }
    return best;
}

// ---- Editing (#438) -----------------------------------------------------------------------------

namespace {
struct NoteLines {
    std::vector<std::string> lines;
    bool finalNewline = true;
    explicit NoteLines(const std::string& md) : finalNewline(md.empty() || md.back() == '\n') {
        std::istringstream in(md);
        for (std::string l; std::getline(in, l);) lines.push_back(l);
    }
    std::string text() const {
        std::string out;
        for (std::size_t i = 0; i < lines.size(); ++i)
            out += lines[i] + (i + 1 < lines.size() || finalNewline ? "\n" : "");
        return out;
    }
    int size() const { return static_cast<int>(lines.size()); }
    const std::string& at(int i) const { return lines[static_cast<std::size_t>(i)]; }
    void erase(int a, int b) { lines.erase(lines.begin() + a, lines.begin() + b); }
    void insert(int at, const std::vector<std::string>& add) {
        lines.insert(lines.begin() + std::clamp(at, 0, size()), add.begin(), add.end());
    }
};

const TimelineDate* dateAt(const WorldTimeline& tl, int line, int* era = nullptr) {
    for (std::size_t e = 0; e < tl.eras.size(); ++e)
        for (const auto& d : tl.eras[e].dates)
            if (d.line == line && line >= 0) {
                if (era) *era = static_cast<int>(e);
                return &d;
            }
    return nullptr;
}
const TimelineEntry* entryAt(const WorldTimeline& tl, int line, const TimelineDate** date = nullptr) {
    for (const auto& e : tl.eras)
        for (const auto& d : e.dates)
            for (const auto& entry : d.entries)
                if (entry.line == line && line >= 0) {
                    if (date) *date = &d;
                    return &entry;
                }
    return nullptr;
}
std::string leading(const std::string& l) { return l.substr(0, l.find_first_not_of(" \t")); }
// One indentation step in the note's style: a tab when it indents with tabs, else two spaces.
std::string step(const NoteLines& n) {
    for (const auto& l : n.lines)
        if (!l.empty() && l[0] == '\t') return "\t";
    return "  ";
}
// A detail's bullet: its leading "  " pairs (deeper levels) become steps.
std::string detailLine(const std::string& base, const std::string& unit, const std::string& detail) {
    std::size_t sp = 0;
    while (sp + 1 < detail.size() && detail[sp] == ' ' && detail[sp + 1] == ' ') sp += 2;
    std::string in = base + unit;
    for (std::size_t k = 0; k < sp / 2; ++k) in += unit;
    return in + "- " + trim(detail);
}
bool anyBulletDates(const WorldTimeline& tl) {
    for (const auto& e : tl.eras)
        for (const auto& d : e.dates)
            if (d.bullet) return true;
    return false;
}
int flatIndex(const WorldTimeline& tl, int line) {
    int i = 0;
    for (const auto& e : tl.eras)
        for (const auto& d : e.dates) {
            if (d.line == line) return i;
            ++i;
        }
    return -1;
}
int lineOfIndex(const WorldTimeline& tl, int index) {
    int i = 0;
    for (const auto& e : tl.eras)
        for (const auto& d : e.dates) {
            if (i == index) return d.line;
            ++i;
        }
    return -1;
}
} // namespace

std::string addEntryToDate(const std::string& markdown, const Calendar& calendar, int dateLine,
                           const std::string& party, const std::string& text, const std::vector<std::string>& details) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const TimelineDate* d = dateAt(tl, dateLine);
    const std::string entry = trim(text);
    if (!d || entry.empty()) return markdown;
    NoteLines n(markdown);
    const std::string unit = step(n);
    const std::string in = d->bullet ? unit : "";
    std::vector<std::string> add;
    int at = d->endLine;
    std::string base = in;
    if (!trim(party).empty()) {
        int groupLine = -1;
        for (int i = d->line + 1; i < d->endLine; ++i) {
            const std::string t = trim(n.at(i));
            std::string name;
            if (isBullet(t) && partyHeader(t.substr(2), name) && toLower(name) == toLower(trim(party))) {
                groupLine = i;
                break;
            }
        }
        if (groupLine >= 0) {
            const int groupLevel = indentLevel(n.at(groupLine), 2);
            base = leading(n.at(groupLine)) + unit;
            at = groupLine + 1;
            while (at < d->endLine && (trim(n.at(at)).empty() || indentLevel(n.at(at), 2) > groupLevel)) ++at;
            while (at > groupLine + 1 && trim(n.at(at - 1)).empty()) --at;
        } else {
            add.push_back(in + "- " + partyLine(trim(party), d->bullet));
            base = in + unit;
        }
    }
    add.push_back(base + "- " + entry);
    for (const auto& det : details)
        if (!trim(det).empty()) add.push_back(detailLine(base, unit, det));
    n.insert(at, add);
    return n.text();
}

std::string editTimelineEntry(const std::string& markdown, const Calendar& calendar, int entryLine,
                              const std::string& text, const std::vector<std::string>& details) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const TimelineEntry* e = entryAt(tl, entryLine);
    if (!e || trim(text).empty()) return markdown;
    NoteLines n(markdown);
    const std::string base = leading(n.at(e->line)), unit = step(n);
    std::vector<std::string> add{base + "- " + trim(text)};
    for (const auto& det : details)
        if (!trim(det).empty()) add.push_back(detailLine(base, unit, det));
    n.erase(e->line, e->endLine);
    n.insert(e->line, add);
    return n.text();
}

std::string deleteTimelineEntry(const std::string& markdown, const Calendar& calendar, int entryLine) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const TimelineDate* d = nullptr;
    const TimelineEntry* e = entryAt(tl, entryLine, &d);
    if (!e) return markdown;
    NoteLines n(markdown);
    int from = e->line, to = e->endLine;
    // Its party's group line goes too when the entry was the only one in it.
    if (!e->party.empty()) {
        for (int i = e->line - 1; i > d->line; --i) {
            const std::string t = trim(n.at(i));
            if (t.empty()) continue;
            std::string name;
            if (indentLevel(n.at(i), 2) < indentLevel(n.at(e->line), 2)) {
                if (isBullet(t) && partyHeader(t.substr(2), name)) {
                    bool others = false;
                    for (const auto& other : d->entries)
                        others =
                            others || (&other != e && other.line > i && other.party == e->party &&
                                       (other.line < e->line || other.line >= e->endLine) && other.line < d->endLine);
                    if (!others && i == e->line - 1) from = i;
                }
                break;
            }
        }
    }
    n.erase(from, to);
    return n.text();
}

std::string moveTimelineEntry(const std::string& markdown, const Calendar& calendar, int entryLine, int toDateLine,
                              const std::string& party, const std::optional<std::string>& newText,
                              const std::optional<std::vector<std::string>>& newDetails) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const TimelineEntry* e = entryAt(tl, entryLine);
    const int target = flatIndex(tl, toDateLine);
    if (!e || target < 0) return markdown;
    const std::string text = newText ? *newText : e->text;
    const std::vector<std::string> details = newDetails ? *newDetails : e->details;
    const std::string removed = deleteTimelineEntry(markdown, calendar, entryLine);
    const int line = lineOfIndex(parseTimeline(removed, calendar), target);
    const std::string out = addEntryToDate(removed, calendar, line, party, text, details);
    return out == removed ? markdown : out;
}

std::string addTimelineDate(const std::string& markdown, const Calendar& calendar, int eraIndex,
                            const std::string& label, int currentYear) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const std::string title = trim(label);
    if (title.empty() || eraIndex < 0 || eraIndex >= static_cast<int>(tl.eras.size())) return markdown;
    const TimelineEra& era = tl.eras[static_cast<std::size_t>(eraIndex)];
    const bool bullets = anyBulletDates(tl);
    int carryYear = 0;
    std::string carryEra;
    for (const auto& d : era.dates)
        if (d.year) carryYear = d.year, carryEra = d.era;
    const TimelineDate parsed = parseTimelineDate(title, calendar, carryYear, carryEra);
    if (bullets && parsed.kind == TimelineDate::Kind::Undated) return markdown; // it would read as an entry
    NoteLines n(markdown);
    // After the last date that comes before it (in time), else before the era's first date.
    int at = era.line >= 0 ? era.line + 1 : (era.dates.empty() ? n.size() : std::max(0, era.dates.front().line));
    const auto key = timelineDateKey(parsed, currentYear ? currentYear : carryYear);
    bool placed = false;
    for (const auto& d : era.dates) {
        if (d.line < 0) continue;
        const auto k = timelineDateKey(d, currentYear ? currentYear : carryYear);
        if (!key || !k || *k <= *key) {
            at = d.endLine;
            placed = true;
        } else if (!placed) {
            at = d.line;
            break;
        } else {
            break;
        }
    }
    if (!placed && !era.dates.empty() && era.dates.front().line >= 0 && key) {
        const auto k = timelineDateKey(era.dates.front(), currentYear ? currentYear : carryYear);
        if (k && *k > *key) at = era.dates.front().line;
    }
    std::vector<std::string> add;
    if (bullets) {
        add.push_back("- " + title);
    } else {
        if (at > 0 && !trim(n.at(at - 1)).empty()) add.emplace_back("");
        add.push_back("### " + title);
        if (at < n.size() && !trim(n.at(at)).empty()) add.emplace_back("");
    }
    n.insert(at, add);
    return n.text();
}

std::string renameTimelineDate(const std::string& markdown, const Calendar& calendar, int dateLine,
                               const std::string& label) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const TimelineDate* d = dateAt(tl, dateLine);
    const std::string title = trim(label);
    if (!d || title.empty()) return markdown;
    NoteLines n(markdown);
    const std::string& old = n.at(d->line);
    const std::string t = trim(old);
    std::string out;
    if (t[0] == '#') {
        out = leading(old) + t.substr(0, t.find_first_not_of('#')) + " " + title;
    } else {
        if (parseTimelineDate(title, calendar, d->year, d->era).kind == TimelineDate::Kind::Undated) return markdown;
        out = leading(old) + (isBullet(t) ? "- " : "") + title;
    }
    n.lines[static_cast<std::size_t>(d->line)] = out;
    return n.text();
}

std::string deleteTimelineDate(const std::string& markdown, const Calendar& calendar, int dateLine) {
    const WorldTimeline tl = parseTimeline(markdown, calendar);
    const TimelineDate* d = dateAt(tl, dateLine);
    if (!d) return markdown;
    NoteLines n(markdown);
    n.erase(d->line, d->endLine);
    return n.text();
}

std::string addTimelineEra(const std::string& markdown, const std::string& title) {
    if (trim(title).empty()) return markdown;
    std::string out = markdown;
    if (!out.empty() && out.back() != '\n') out += "\n";
    if (!out.empty() && out.size() > 1 && out[out.size() - 2] != '\n') out += "\n";
    return out + "## " + trim(title) + "\n";
}

} // namespace dnd
