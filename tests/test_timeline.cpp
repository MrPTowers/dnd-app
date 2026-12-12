#include "core/timeline.h"
#include "test_framework.h"

namespace {
dnd::Calendar calendar() {
    dnd::Calendar c;
    for (const char* m : {"Mutal", "Shilmere", "Arcanus", "Kholm"}) c.months.push_back({m, "", 28, "", "", ""});
    return c;
}
// The shape of the real Timeline note, with made-up text.
const char* kLoose = "---\ntags:\n  - lore\n---\n## PRE CAMPAIGNS TIMELINE:\nLONG TIME AGO\n- The queen rose.\n"
                     "- Heroes stopped her.\n- 380 YEARS AGO\n\t- A storm came.\n\t- A city froze.\n- Year 48 PC\n"
                     "\t- The accord is signed\n\t\t- Four nations emerge\n- Mutal YEAR 357 PC\n\t- Independence\n"
                     "## CAMPAIGN 1 & 2 START: \n- 14th of Arcanus YEAR 357 PC\n\t- Party 1\n\t\t- Leif arrives\n"
                     "\t\t\t- Meets the lord\n\t- Party 2 \n\t\t- Shipwrecked\n- 15th of Arcanus\n\t- Party 1\n"
                     "\t\t- Shopping\n- 18th of Arcanus\n\t- Party 1 heads to the bridge\n\t\t- Bandits\n"
                     "- 2nd of Kholm\n\t- A funeral\n";
} // namespace

TEST(timeline_dates) {
    const auto c = calendar();
    using K = dnd::TimelineDate::Kind;
    CHECK(dnd::parseTimelineDate("LONG TIME AGO", c).kind == K::LongAgo);
    auto d = dnd::parseTimelineDate("380 YEARS AGO", c);
    CHECK(d.kind == K::YearsAgo && d.yearsAgo == 380);
    d = dnd::parseTimelineDate("Year 48 PC", c);
    CHECK(d.kind == K::Year && d.year == 48 && d.era == "PC");
    d = dnd::parseTimelineDate("7th of Arcanus YEAR 357 PC", c);
    CHECK(d.kind == K::Day && d.day == 7 && d.month == 2 && d.year == 357 && d.era == "PC");
    d = dnd::parseTimelineDate("15th of Arcanus ", c, 357, "PC");
    CHECK(d.kind == K::Day && d.day == 15 && d.year == 357 && d.era == "PC");
    d = dnd::parseTimelineDate("Mutal YEAR 357 PC", c);
    CHECK(d.kind == K::Month && d.month == 0 && d.year == 357);
    d = dnd::parseTimelineDate("Arcanus 14, 357", c);
    CHECK(d.kind == K::Day && d.day == 14 && d.year == 357);
    d = dnd::parseTimelineDate("14 Arcanus 357 PC", c);
    CHECK(d.kind == K::Day && d.day == 14 && d.era == "PC");
    CHECK(dnd::parseTimelineDate("Ethel dies", c).kind == K::Undated);
    CHECK(dnd::parseTimelineDate("Party 1 heads to Arcanus", c).kind == K::Undated);
    CHECK(dnd::parseTimelineDate("40th of Arcanus", c).kind == K::Undated); // past the month's end
    CHECK(dnd::formatTimelineDate(dnd::parseTimelineDate("7th of Arcanus YEAR 357 PC", c), c) == "7 Arcanus 357 PC");
    CHECK(dnd::formatTimelineDate(dnd::parseTimelineDate("380 YEARS AGO", c), c) == "380 years ago");
}

TEST(timeline_parse_the_loose_note) {
    const auto c = calendar();
    const auto tl = dnd::parseTimeline(kLoose, c);
    CHECK(tl.frontmatter == "---\ntags:\n  - lore\n---\n");
    CHECK(tl.eras.size() == 2);
    CHECK(tl.eras[0].title == "PRE CAMPAIGNS TIMELINE" && tl.eras[1].title == "CAMPAIGN 1 & 2 START");
    const auto& pre = tl.eras[0].dates;
    CHECK(pre.size() == 4);
    CHECK(pre[0].kind == dnd::TimelineDate::Kind::LongAgo && pre[0].entries.size() == 2);
    CHECK(pre[1].yearsAgo == 380 && pre[1].entries.size() == 2 && pre[1].entries[1].text == "A city froze.");
    CHECK(pre[2].entries.size() == 1 && pre[2].entries[0].details.size() == 1 &&
          pre[2].entries[0].details[0] == "Four nations emerge");
    const auto& camp = tl.eras[1].dates;
    CHECK(camp.size() == 4);
    CHECK(camp[0].entries.size() == 2 && camp[0].entries[0].party == "Party 1" &&
          camp[0].entries[0].text == "Leif arrives" && camp[0].entries[0].details[0] == "Meets the lord");
    CHECK(camp[0].entries[1].party == "Party 2" && camp[0].entries[1].text == "Shipwrecked");
    CHECK(camp[1].year == 357 && camp[1].era == "PC" && camp[1].day == 15); // the year carries on
    CHECK(camp[2].entries[0].party == "Party 1" && camp[2].entries[0].text == "Party 1 heads to the bridge");
    CHECK(camp[3].month == 3 && camp[3].day == 2);
}

TEST(timeline_tidy) {
    const auto c = calendar();
    const std::string tidy = dnd::timelineTidyText(dnd::parseTimeline(kLoose, c), c);
    CHECK(tidy == "---\ntags:\n  - lore\n---\n## Pre campaigns timeline\n\n### Long time ago\n- The queen rose.\n"
                  "- Heroes stopped her.\n\n### 380 years ago\n- A storm came.\n- A city froze.\n\n### Year 48 PC\n"
                  "- The accord is signed\n\t- Four nations emerge\n\n### Mutal 357 PC\n- Independence\n\n"
                  "## Campaign 1 & 2 start\n\n### 14 Arcanus 357 PC\n- **Party 1**\n\t- Leif arrives\n"
                  "\t\t- Meets the lord\n- **Party 2**\n\t- Shipwrecked\n\n### 15 Arcanus 357 PC\n- **Party 1**\n"
                  "\t- Shopping\n\n### 18 Arcanus 357 PC\n- **Party 1**\n\t- heads to the bridge\n\t\t- Bandits\n\n"
                  "### 2 Kholm 357 PC\n- A funeral\n");
    // The tidy note reads back the same.
    const auto again = dnd::parseTimeline(tidy, c);
    CHECK(again.eras.size() == 2 && again.eras[1].dates.size() == 4);
    CHECK(again.eras[1].dates[0].entries.size() == 2 && again.eras[1].dates[0].entries[1].party == "Party 2");
    CHECK(again.eras[0].dates[2].entries[0].details[0] == "Four nations emerge");
    CHECK(dnd::timelineTidyText(again, c) == tidy);
}

TEST(timeline_add_entries) {
    const auto c = calendar();
    dnd::GameTime t{357, 2, 15, 600};
    // An existing date and party group: at the end of the group.
    std::string out = dnd::addTimelineEntry(kLoose, c, t, "Party 1", "Buys a map");
    CHECK(out.find("- 15th of Arcanus\n\t- Party 1\n\t\t- Shopping\n\t\t- Buys a map\n- 18th") != std::string::npos);
    // A new party under an existing date.
    out = dnd::addTimelineEntry(kLoose, c, t, "Party 2", "Sails away");
    CHECK(out.find("\t\t- Shopping\n\t- Party 2\n\t\t- Sails away\n- 18th") != std::string::npos);
    // A new date between two: in order, in the note's style.
    t.day = 16;
    out = dnd::addTimelineEntry(kLoose, c, t, "Party 1", "Rests");
    CHECK(out.find("\t\t- Shopping\n- 16th of Arcanus\n\t- Party 1\n\t\t- Rests\n- 18th") != std::string::npos);
    // After every date: at the end.
    t = {357, 3, 9, 0};
    out = dnd::addTimelineEntry(kLoose, c, t, "", "A bridge is built");
    CHECK(out.find("\t- A funeral\n- 9th of Kholm\n\t- A bridge is built\n") != std::string::npos);
    // The tidy shape gets a heading.
    const std::string tidy = dnd::timelineTidyText(dnd::parseTimeline(kLoose, c), c);
    t = {357, 2, 16, 0};
    out = dnd::addTimelineEntry(tidy, c, t, "Party 1", "Rests");
    CHECK(out.find("\t- Shopping\n\n### 16 Arcanus 357 PC\n- **Party 1**\n\t- Rests\n\n### 18 Arcanus") !=
          std::string::npos);
}

TEST(timeline_filter_and_find) {
    const auto c = calendar();
    const auto tl = dnd::parseTimeline(kLoose, c);
    CHECK((dnd::timelineParties(tl) == std::vector<std::string>{"Party 1", "Party 2"}));
    const auto count = [](const dnd::WorldTimeline& t) {
        int n = 0;
        for (const auto& e : t.eras)
            for (const auto& d : e.dates) n += static_cast<int>(d.entries.size());
        return n;
    };
    CHECK(count(dnd::filterTimeline(tl, {}, c)) == count(tl)); // no filter: everything
    dnd::TimelineFilter f;
    f.party = "Party 2"; // its entries and the world's, not Party 1's
    auto shown = dnd::filterTimeline(tl, f, c);
    CHECK(shown.eras.size() == 2 && shown.eras[1].dates.size() == 2); // 14 Arcanus (Party 2) and the funeral
    CHECK(shown.eras[1].dates[0].entries.size() == 1 && shown.eras[1].dates[0].entries[0].text == "Shipwrecked");
    f = {};
    f.worldOnly = true;
    shown = dnd::filterTimeline(tl, f, c);
    CHECK(shown.eras[1].dates.size() == 1 && shown.eras[1].dates[0].entries[0].text == "A funeral");
    f = {};
    f.era = 0;
    shown = dnd::filterTimeline(tl, f, c);
    CHECK(shown.eras[0].dates.size() == 4 && shown.eras[1].dates.empty());
    f = {};
    f.query = "NATIONS"; // in a detail, case ignored
    shown = dnd::filterTimeline(tl, f, c);
    CHECK(count(shown) == 1 && shown.eras[0].dates[0].year == 48);
    f.query = "380 years"; // the date itself: all its entries
    CHECK(count(dnd::filterTimeline(tl, f, c)) == 2);
    // Finding the closest date: 16 Arcanus 357 sits between the 15th and the 18th (the 15th is closer).
    const auto target = dnd::parseTimelineDate("16 Arcanus 357", c);
    CHECK(dnd::nearestTimelineDate(tl, target, 357) == 5);
    CHECK(dnd::nearestTimelineDate(tl, dnd::parseTimelineDate("Year 40", c), 357) == 2);       // Year 48
    CHECK(dnd::nearestTimelineDate(tl, dnd::parseTimelineDate("400 years ago", c), 357) == 1); // 380 years ago
    CHECK(dnd::nearestTimelineDate(tl, dnd::parseTimelineDate("Nonsense", c), 357) == -1);
}

TEST(timeline_edit) {
    const auto c = calendar();
    const auto tl = dnd::parseTimeline(kLoose, c);
    const auto& camp = tl.eras[1].dates;
    CHECK(tl.eras[1].line == 16 && camp[0].entries[0].line == 19 && camp[0].entries[0].endLine == 21);
    const auto has = [](const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; };
    // Add under a date: in the party's group, a new group, or the world's; with details.
    std::string out = dnd::addEntryToDate(kLoose, c, camp[1].line, "Party 1", "Buys a map", {"Cheap", "  Torn"});
    CHECK(has(out, "\t\t- Shopping\n\t\t- Buys a map\n\t\t\t- Cheap\n\t\t\t\t- Torn\n- 18th"));
    out = dnd::addEntryToDate(kLoose, c, camp[1].line, "Party 2", "Sails");
    CHECK(has(out, "\t\t- Shopping\n\t- Party 2\n\t\t- Sails\n- 18th"));
    out = dnd::addEntryToDate(kLoose, c, camp[1].line, "Wayseekers", "Sails"); // any name: bold, so it reads back
    CHECK(has(out, "\t\t- Shopping\n\t- **Wayseekers**\n\t\t- Sails\n- 18th"));
    CHECK(dnd::parseTimeline(out, c).eras[1].dates[1].entries[1].party == "Wayseekers");
    out = dnd::addEntryToDate(kLoose, c, camp[3].line, "", "A wake");
    CHECK(has(out, "\t- A funeral\n\t- A wake\n"));
    // Edit where it is, keeping its indentation; details rewritten.
    out = dnd::editTimelineEntry(kLoose, c, camp[0].entries[0].line, "Leif arrives late", {"Meets the lady"});
    CHECK(has(out, "\t- Party 1\n\t\t- Leif arrives late\n\t\t\t- Meets the lady\n\t- Party 2"));
    // Delete: the group line goes with its only entry.
    out = dnd::deleteTimelineEntry(kLoose, c, camp[0].entries[1].line);
    CHECK(has(out, "\t\t\t- Meets the lord\n- 15th of Arcanus") && !has(out, "Party 2"));
    out = dnd::deleteTimelineEntry(kLoose, c, tl.eras[0].dates[1].entries[0].line);
    CHECK(has(out, "- 380 YEARS AGO\n\t- A city froze.\n"));
    // Move to another date and party.
    out = dnd::moveTimelineEntry(kLoose, c, camp[0].entries[1].line, camp[3].line, "Party 2");
    CHECK(!has(out, "Shipwrecked\n- 15th") && has(out, "\t- A funeral\n\t- Party 2\n\t\t- Shipwrecked\n"));
    CHECK(dnd::parseTimeline(out, c).eras[1].dates[3].entries.size() == 2);
    // Dates: added in time order in the note's shape; renamed; deleted with what's under them.
    out = dnd::addTimelineDate(kLoose, c, 1, "16th of Arcanus", 357);
    CHECK(has(out, "\t\t- Shopping\n- 16th of Arcanus\n- 18th"));
    CHECK(dnd::addTimelineDate(kLoose, c, 1, "The day after", 357) == kLoose); // would read as an entry
    out = dnd::addTimelineDate(kLoose, c, 0, "400 years ago", 357);
    CHECK(has(out, "- Heroes stopped her.\n- 400 years ago\n- 380 YEARS AGO"));
    out = dnd::renameTimelineDate(kLoose, c, camp[1].line, "16th of Arcanus");
    CHECK(has(out, "\t\t\t- Meets the lord\n\t- Party 2 \n\t\t- Shipwrecked\n- 16th of Arcanus\n\t- Party 1"));
    out = dnd::deleteTimelineDate(kLoose, c, camp[2].line);
    CHECK(has(out, "\t\t- Shopping\n- 2nd of Kholm") && !has(out, "Bandits"));
    // Heading-style notes take any title as a "###" date.
    const std::string tidy = dnd::timelineTidyText(tl, c);
    out = dnd::addTimelineDate(tidy, c, 1, "16 Arcanus 357 PC", 357);
    CHECK(has(out, "\t- Shopping\n\n### 16 Arcanus 357 PC\n\n### 18 Arcanus"));
    out = dnd::addTimelineDate(tidy, c, 1, "The long night", 357);
    CHECK(has(out, "### The long night"));
    CHECK(dnd::addTimelineEra("A\n", "Age of Ash") == "A\n\n## Age of Ash\n");
}
