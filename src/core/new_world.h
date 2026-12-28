#pragma once

// A new world in the vault (#441): its folders, a calendar with numbers for names, an empty timeline, and optionally
// another world's homebrew. Its first campaign is made by createCampaign (new_campaign.h).

#include <optional>
#include <string>
#include <vector>

namespace dnd {

struct NewWorldCalendar {
    int months = 12, daysPerMonth = 30, weekdays = 7;
};
// The most a new calendar can have of each; the least is 1.
inline constexpr int kMostNewMonths = 40, kMostNewMonthDays = 400, kMostNewWeekdays = 30;

struct NewWorld {
    std::string name;          // its folder's name, at the vault's top
    bool withCalendar = false; // makes "<name> Calendar"
    NewWorldCalendar calendar; // its numbers
    bool copyHomebrew = false; // brings the homebrew of `homebrewFrom`
    std::string homebrewFrom;  // a world's folder ("" = the vault's top)
    // From a vault template (#527): its folders instead of the app's own, a calendar note and a homebrew file as text.
    std::optional<std::vector<std::string>> folders;
    std::string calendarNote, homebrew;
};

// A name usable for a world's folder; `why` says what's wrong.
bool validWorldName(const std::string& name, std::string* why = nullptr);
// The calendar note: "Month 1", "Month 2"... and unnamed weekdays, to name in the calendar editor.
std::string newCalendarNote(const std::string& world, const NewWorldCalendar& calendar);
// Makes it; false with `error` on failure. Never overwrites: a folder of that name is an error.
bool createWorld(const std::string& vaultRoot, const NewWorld& spec, std::string* error = nullptr);

} // namespace dnd
