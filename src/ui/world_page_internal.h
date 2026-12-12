#pragma once

// The World page's shared pieces (namespace MyApp::wp): its state and the functions its files call across.
// world_page.cpp draws the page, the regions and the Travel tab; world_generators.cpp has the generator tabs
// (encounters, weather, oddities, names), world_calendar.cpp the Calendar & clock tab and world_downtime.cpp the
// Downtime tab.

#include "core/calendar.h"
#include "core/calendar_agenda.h"
#include "core/downtime.h"
#include "core/quests.h"
#include "core/shop.h"
#include "core/tables.h"
#include "core/worldgen.h"
#include "ui/tools.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace MyApp::wp {

struct LockedGroup {
    dnd::EncounterGroup group;
    bool locked = false;
};

struct NamedResult {
    std::string label, value;
    bool locked = false;
};

struct WorldPageState {
    bool loaded = false;
    dnd::WorldLists lists;
    std::map<std::string, std::string> regionBiomes; // region -> biome (saved)
    // Encounters
    int region = 0; // 0 = none, else index + 1 into regions
    int biome = 0;  // 0 = any, else index + 1 into kBiomes
    int difficulty = 1;
    int manualSize = 4, manualLevel = 3;
    std::vector<LockedGroup> groups;
    std::optional<dnd::DifficultyResult> rating;
    std::optional<dnd::TableRollResult> tableResult; // from your own encounter table
    // Weather
    int climate = 0;
    int season = 0;
    std::vector<dnd::Weather> days; // newest last
    // Names & hooks
    std::vector<NamedResult> names;
    dnd::PlotHook hook;
    std::array<bool, 3> hookLocks{};
    bool hasHook = false;
    std::string rumor;
    // Wild magic & trinkets
    std::vector<std::string> oddities;
    // Calendar & clock (date stored per campaign in Campaign.md)
    dnd::Calendar calendar;
    std::string calendarPath; // vault note
    int calendarFor = -1;     // vault generation
    dnd::GameTime now;
    int dateFor = -1; // campaign generation
    bool autoSeason = true;
    bool editCalendar = false;
    std::vector<std::string> weekdayEdit;
    dnd::Calendar calendarEdit; // the calendar editor's copy (#401)
    int calendarEditTab = 0;
    int gridYear = 0,
        gridMonth =
            -1; // the month grid's month (#402); gridMonth -1 = follow today    // a tab to open on (2 = Holidays)
    std::string holidayDate, holidayName, holidayRegion, newRegion;
    bool timerRunning = false;
    double timerStartedAt = 0, timerElapsed = 0;
    bool sessionStarted = false;
    dnd::GameTime sessionStart;
    struct Reminder {
        std::string label;
        long long ends; // minutes since year 1
    };
    std::vector<Reminder> reminders;
    // The Calendar tab (#449): sessions on their in-game days, the day picked, the sub-tab, a request to show it.
    std::vector<dnd::PlayedSession> played;
    std::string playedKey;
    bool showCalendarTab = false;
    int calendarSub = -1; // a sub-tab to open (0 Month, 1 Year, 2 Agenda, 3 Timeline)
    bool picked = false;  // a day picked in the month (else today)
    dnd::GameTime pick;
    int yearView = 0; // the Year sub-tab's year (0: this year)
    bool agendaKinds[4] = {true, true, true, true};
    std::string reminderLabel;
    int reminderMinutes = 60;
    int setYear = 1, setMonth = 0, setDay = 1, setHour = 8;
    // Timeline: events in the calendar note's "## Events" section (the world's), the campaign's
    // schedule ("DnD Toolbox/Schedule.md": faction moves, plot events) and quest deadlines (Quests.md).
    std::vector<dnd::WorldEvent> events;
    std::vector<dnd::WorldEvent> schedule, deadlines;
    std::string scheduleKey; // campaign folder + vault generation they were read for
    bool eventForCampaign = true;
    // Downtime ("DnD Toolbox/Downtime.md"); the party's downtime switch is saved in Campaign.md.
    std::vector<dnd::DowntimeProject> downtime;
    std::string downtimeKey;
    bool inDowntime = false;
    dnd::DowntimeProject draft;
    int draftActivity = 0, draftCharacter = 0, draftScrollLevel = 1;
    bool draftReady = false; // the draft holds its activity's days and cost
    std::string craftQuery;  // Crafting: the item search
    std::string craftItem;   // the picked item's name
    int crafters = 1;
    bool askEvent = false;
    dnd::WorldEvent eventDraft;
    bool eventYearly = true;
    // Travel
    float miles = 24;
    int pace = 1;
    int vehicle = 0;
    bool difficult = false;
    float hoursPerDay = 8;
};

WorldPageState& state();
const std::vector<std::string>& seasons();
void saveRegions(const WorldPageState& s);
std::vector<std::string> regions();
std::vector<int> partyLevels(const WorldPageState& s);
std::string currentBiome(WorldPageState& s, const std::vector<std::string>& regionList);
void SaveButton(const char* id, const std::string& title, const std::vector<std::string>& lines);
void DrawDowntime(ToolContext& ctx, WorldPageState& s);
void loadCalendar(WorldPageState& s);
void loadDate(WorldPageState& s);
void saveDate(const WorldPageState& s);
void loadDowntime(WorldPageState& s);
void saveDowntime(const WorldPageState& s);
std::string finishProject(const dnd::DowntimeProject& p);
void advanceClock(ToolContext& ctx, WorldPageState& s, long long minutes);
void DrawTimer(WorldPageState& s);
void DrawClock(ToolContext& ctx, WorldPageState& s);
void loadPlayed(WorldPageState& s);
void stampSessionDate(const WorldPageState& s, std::string path);
void loadSchedule(WorldPageState& s);
void syncSeason(WorldPageState& s);
void DrawDateControls(WorldPageState& s);
void DrawAdvanceButtons(ToolContext& ctx, WorldPageState& s);
void DrawReminders(WorldPageState& s);
void DrawEventEditor(WorldPageState& s);
void DrawCalendarEditor(WorldPageState& s);
void DrawCalendarTab(ToolContext& ctx, WorldPageState& s); // world_calendar_tab.cpp (#449)
void GenerateEncounter(ToolContext& ctx, WorldPageState& s, const std::vector<std::string>& regionList);
void DrawEncounters(ToolContext& ctx, WorldPageState& s);
void DrawWeather(ToolContext& ctx, WorldPageState& s);
void RollOddity(ToolContext& ctx, WorldPageState& s, const char* name);
void DrawOddities(ToolContext& ctx, WorldPageState& s);
void DrawNames(ToolContext& ctx, WorldPageState& s);

} // namespace MyApp::wp
