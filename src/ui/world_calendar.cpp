// World page: the Calendar & clock tab (the in-game date and clock, the calendar and its events, the session timer).

#include "ui/world_page_internal.h"

#include "core/calendar.h"
#include "core/clock.h"
#include "core/config.h"
#include "core/downtime.h"
#include "core/note.h"
#include "core/quests.h"
#include "core/reorganize.h"
#include "core/shop.h"
#include "core/storage.h"
#include "core/tables.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "core/worldgen.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/history.h"
#include "ui/monsters.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace MyApp::wp {

// ---- Calendar & clock ---------------------------------------------------------------------------

// Finds and parses the world calendar note (a note called "...Calendar" with a months list).
void loadCalendar(WorldPageState& s) {
    if (!vaultStore().ready() || s.calendarFor == vaultStore().index().generation()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    s.calendarFor = vault.generation();
    s.calendar = {};
    s.calendarPath.clear();
    s.events.clear();
    for (const auto& n : vault.notes()) {
        if (!dnd::containsIgnoreCase(n.title, "calendar") || dnd::isProtectedFolder(n.folder)) continue;
        if (const auto text = vault.text(n.path)) {
            auto c = dnd::parseCalendarNote(*text);
            if (c.valid()) {
                s.events = dnd::parseCalendarEvents(*text, c);
                for (auto& h : dnd::holidayEvents(c)) s.events.push_back(std::move(h)); // holidays count (#401)
                s.calendar = std::move(c);
                s.calendarPath = n.path;
                s.dateFor = -1; // re-read the campaign date against this calendar (and sync the season)
                break;
            }
        }
    }
}

void syncSeason(WorldPageState& s) {
    if (!s.autoSeason || !s.calendar.valid()) return;
    const std::string season = dnd::seasonOf(s.now, s.calendar);
    const auto& list = seasons();
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i] == season) s.season = static_cast<int>(i);
}

void loadDate(WorldPageState& s) {
    CampaignStore& camp = campaigns();
    const int gen = camp.active() ? camp.generation : -2;
    if (s.dateFor == gen) return;
    s.dateFor = gen;
    s.now = camp.active() ? dnd::gameTimeFromString(camp.campaign->property("game-date"), s.calendar) : dnd::GameTime{};
    syncSeason(s);
    // The saved weather ("climate|t,w,p,f").
    if (camp.active()) {
        const std::string saved = camp.campaign->property("weather");
        if (const auto bar = saved.find('|'); bar != std::string::npos)
            if (const auto w = dnd::weatherFromString(saved.substr(bar + 1));
                w && (s.days.empty() || dnd::weatherToString(s.days.back()) != saved.substr(bar + 1))) {
                s.climate = std::clamp(std::atoi(saved.c_str()), 0, static_cast<int>(dnd::kClimates.size()) - 1);
                s.days = {*w};
            }
    }
}

void saveDate(const WorldPageState& s) {
    if (!campaigns().active()) return;
    campaigns().campaign->setProperty("game-date", dnd::gameTimeToString(s.now));
    // Today's weather and climate come back with the date.
    if (!s.days.empty())
        campaigns().campaign->setProperty("weather",
                                          std::to_string(s.climate) + "|" + dnd::weatherToString(s.days.back()));
}

std::string schedulePath() { return campaigns().campaign->dataDir() + "/Schedule.md"; }

// The campaign's schedule and its quests' deadlines, re-read when the vault or campaign changes.
std::string downtimePath() { return campaigns().campaign->dataDir() + "/Downtime.md"; }

void loadDowntime(WorldPageState& s) {
    if (!campaigns().active()) {
        s.downtime.clear();
        s.downtimeKey.clear();
        return;
    }
    const std::string key = campaigns().campaign->folder() + "|" + std::to_string(campaigns().generation);
    if (key == s.downtimeKey) return;
    s.downtimeKey = key;
    const auto text = dnd::readFile(downtimePath());
    s.downtime = text ? dnd::parseDowntime(*text) : std::vector<dnd::DowntimeProject>{};
    s.inDowntime = campaigns().campaign->property("downtime") == "on";
}

void saveDowntime(const WorldPageState& s) {
    SaveOrToast(downtimePath(), dnd::downtimeText(s.downtime, campaigns().campaign->name()), "the downtime projects");
}

// A project just finished: a toast, its item into the character's inventory; returns the session-log line.
std::string finishProject(const dnd::DowntimeProject& p) {
    const std::string what = p.activity + (p.detail.empty() ? "" : " (" + p.detail + ")");
    Toast(ICON_FA_HAMMER "  " + p.character + " finished " + what, ToastKind::Success);
    if (!p.item.empty())
        WithCharacter(p.character, [&p](dnd::Character& c) {
            dnd::CharacterItem item{p.item, 1,  0, false, false, "",    0, false, std::nullopt, "", "", "", "", "",
                                    "",     "", 0, false, "",    false, 0, 0,     "",           ""};
            item.notes = "Made in downtime";
            c.items.push_back(item);
            return true;
        });
    return "- " + p.character + " finished " + what +
           (p.item.empty() ? "" : " (" + p.item + " added to their inventory)");
}

// Works the projects for `days` days; finished ones give a toast, a session-log line and their item.
void workDowntimeDays(WorldPageState& s, int days) {
    loadDowntime(s);
    const auto finished = dnd::workDowntime(s.downtime, days);
    if (s.downtime.empty()) return;
    std::vector<std::string> lines;
    lines.reserve(finished.size());
    for (const std::size_t i : finished) lines.push_back(finishProject(s.downtime[i]));
    saveDowntime(s);
    if (!lines.empty()) AppendToSession("Downtime", lines);
}

void loadSchedule(WorldPageState& s) {
    if (!campaigns().active() || !vaultStore().ready() || !s.calendar.valid()) {
        s.schedule.clear();
        s.deadlines.clear();
        s.scheduleKey.clear();
        return;
    }
    const dnd::VaultIndex& vault = vaultStore().index();
    const std::string key =
        campaigns().campaign->folder() + "|" + std::to_string(vault.generation()) + "|" + std::to_string(s.calendarFor);
    if (key == s.scheduleKey) return;
    s.scheduleKey = key;
    const auto text = dnd::readFile(schedulePath());
    s.schedule = text ? dnd::parseCalendarEvents(*text, s.calendar) : std::vector<dnd::WorldEvent>{};
    s.deadlines.clear();
    if (const auto quests = vault.text(campaigns().campaign->folder() + "/Quests.md"))
        for (const auto& q : dnd::parseQuestLog(*quests).quests)
            if (q.status != "done" && q.status != "failed")
                if (auto d = dnd::questDeadline(q.title, q.notes, s.calendar)) s.deadlines.push_back(*d);
}

// Moves the clock; rolls the weather for every new day and ends reminders that ran out.
void advanceClock(ToolContext& ctx, WorldPageState& s, long long minutes) {
    if (!s.calendar.valid() || minutes <= 0) return;
    const long long before = dnd::toMinutes(s.now, s.calendar);
    const dnd::GameTime from = s.now;
    s.now = dnd::advance(s.now, minutes, s.calendar);
    // Events that passed: the world's, the campaign's schedule and quest deadlines (as warnings); each
    // also goes to the session log.
    loadSchedule(s);
    std::vector<std::string> logged;
    const auto passed = [&](const std::vector<dnd::WorldEvent>& list, const char* icon, ToastKind kind) {
        for (const auto& e : dnd::eventsPassed(list, from, s.now, s.calendar)) {
            const std::string when = dnd::formatEventDate(e, s.calendar);
            Toast(std::string(icon) + "  " + e.text + " (" + when + ")", kind);
            logged.push_back("- " + when + ": " + e.text);
        }
    };
    passed(s.events, ICON_FA_FLAG, ToastKind::Info);
    passed(s.schedule, ICON_FA_CHESS_KNIGHT, ToastKind::Info);
    passed(s.deadlines, ICON_FA_HOURGLASS_END, ToastKind::Warning);
    if (!logged.empty() && campaigns().active()) AppendToSession("Calendar events", logged);
    const long long after = before + minutes;
    syncSeason(s);
    const long long newDays = after / 1440 - before / 1440;
    loadDowntime(s);
    if (newDays > 0 && s.inDowntime && campaigns().active()) workDowntimeDays(s, static_cast<int>(newDays));
    if (newDays > 0) { // every new day rolls the weather
        const std::string climate = dnd::kClimates[static_cast<std::size_t>(s.climate)];
        const std::string season =
            seasons()[static_cast<std::size_t>(std::clamp(s.season, 0, static_cast<int>(seasons().size()) - 1))];
        if (s.days.empty()) s.days.push_back(dnd::startWeather(climate, season, ctx.rng));
        for (long long d = 0; d < std::min<long long>(newDays, 14); ++d) {
            s.days.push_back(dnd::nextWeather(s.days.back(), climate, season, ctx.rng));
            if (s.days.size() > 14) s.days.erase(s.days.begin());
        }
    }
    for (auto it = s.reminders.begin(); it != s.reminders.end();) {
        if (it->ends <= after) {
            Toast(ICON_FA_HOURGLASS_END "  " + it->label + " has run out", ToastKind::Info);
            it = s.reminders.erase(it);
        } else {
            ++it;
        }
    }
    saveDate(s);
}

std::string clockText(double seconds) {
    const int total = static_cast<int>(seconds);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d:%02d", total / 3600, (total / 60) % 60, total % 60);
    return buffer;
}

// Writes play time and the in-game dates to today's session note (properties + a summary).
void WriteSessionNote(WorldPageState& s) {
    const double played = s.timerElapsed + (s.timerRunning ? ImGui::GetTime() - s.timerStartedAt : 0.0);
    const std::string start = s.sessionStarted ? dnd::formatGameTime(s.sessionStart, s.calendar) : "";
    const std::string end = dnd::formatGameTime(s.now, s.calendar);
    std::vector<std::string> lines = {"- Played: " + clockText(played)};
    if (!start.empty())
        lines.push_back("- In-game: " + start + " -> " + end);
    else
        lines.push_back("- In-game: " + end);
    // Properties on today's session note, when it exists.
    if (vaultStore().ready())
        for (const auto& sn : CampaignSessions())
            if (sn.date == dnd::todayDate()) {
                const dnd::VaultIndex& vault = vaultStore().index();
                if (const auto text = vault.text(sn.path)) {
                    dnd::Note note = dnd::Note::parse(*text);
                    if (s.sessionStarted) note.set("game-date-start", dnd::gameTimeToString(s.sessionStart));
                    note.set("game-date-end", dnd::gameTimeToString(s.now));
                    dnd::writeFileAtomic(vault.absolutePath(sn.path), note.serialize());
                }
            }
    AppendToSession("Session clock", lines);
}

// The calendar editor (#401): months (name, note, days, season), weekday names and holidays by region, saved
// into the calendar note's own sections (the rest of the note is untouched).
void DrawCalendarEditor(WorldPageState& s) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    if (s.editCalendar) {
        s.calendarEdit = s.calendar;
        s.weekdayEdit = s.calendar.weekdays;
        if (s.weekdayEdit.empty()) s.weekdayEdit.resize(7);
        s.holidayDate.clear();
        s.holidayName.clear();
        s.holidayRegion = s.calendar.holidayRegions.empty() ? "" : s.calendar.holidayRegions.front();
        ImGui::OpenPopup("Calendar");
        s.editCalendar = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(
        ImVec2(std::min(vp->WorkSize.x * 0.9f, em * 38), std::min(vp->WorkSize.y * 0.85f, em * 34)),
        ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Calendar", nullptr, ImGuiWindowFlags_NoSavedSettings)) return;
    dnd::Calendar& c = s.calendarEdit;
    ui::WrapText(p.textMuted, "Saved into " + s.calendarPath + ": its Months, Days and Holidays sections.");
    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("##cal_edit", ImVec2(0, -footer));
    if (ImGui::BeginTabBar("##cal_tabs")) {
        if (ImGui::BeginTabItem("Months")) {
            std::vector<const char*> seasons{"(none)"};
            for (const auto& name : c.seasons) seasons.push_back(name.c_str());
            int remove = -1, up = -1;
            if (ImGui::BeginTable("##months", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("Note", ImGuiTableColumnFlags_WidthStretch, 1.2f);
                ImGui::TableSetupColumn("Days", ImGuiTableColumnFlags_WidthFixed, em * 6.5f);
                float seasonWidth = ImGui::CalcTextSize("(none)").x;
                for (const auto& name : c.seasons)
                    seasonWidth = std::max(seasonWidth, ImGui::CalcTextSize(name.c_str()).x);
                ImGui::TableSetupColumn("Season", ImGuiTableColumnFlags_WidthFixed,
                                        seasonWidth + ImGui::GetFrameHeight() + ImGui::GetStyle().FramePadding.x * 2 +
                                            2);
                ImGui::TableSetupColumn("##tools", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight() * 2 + 4);
                ImGui::TableHeadersRow();
                for (std::size_t m = 0; m < c.months.size(); ++m) {
                    auto& month = c.months[m];
                    ImGui::PushID(static_cast<int>(m));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::InputText("##name", &month.name);
                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ImGui::InputTextWithHint("##note", "e.g. Loa month", &month.note);
                    ImGui::TableNextColumn();
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    ui::InputInt("##days", &month.days);
                    month.days = std::clamp(month.days, 1, 999);
                    ImGui::TableNextColumn();
                    int season = 0;
                    for (std::size_t k = 0; k < c.seasons.size(); ++k)
                        if (c.seasons[k] == month.season) season = static_cast<int>(k) + 1;
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::Combo("##season", &season, seasons.data(), static_cast<int>(seasons.size())))
                        month.season = season == 0 ? "" : c.seasons[static_cast<std::size_t>(season - 1)];
                    ImGui::TableNextColumn();
                    ImGui::BeginDisabled(m == 0);
                    if (ui::SmallIconButton(ICON_FA_ARROW_UP, "##up")) up = static_cast<int>(m);
                    ImGui::EndDisabled();
                    ui::Tooltip("Move up");
                    ImGui::SameLine(0, 4);
                    ImGui::BeginDisabled(c.months.size() <= 1);
                    if (ui::SmallIconButton(ICON_FA_TRASH, "##remove")) remove = static_cast<int>(m);
                    ImGui::EndDisabled();
                    ui::Tooltip("Remove this month");
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (up > 0) std::swap(c.months[static_cast<std::size_t>(up)], c.months[static_cast<std::size_t>(up - 1)]);
            if (remove >= 0) c.months.erase(c.months.begin() + remove);
            if (ui::Button(ICON_FA_PLUS "  Add a month")) {
                dnd::CalendarMonth m;
                m.name = "New month";
                m.days = c.months.empty() ? 30 : c.months.back().days;
                c.months.push_back(m);
            }
            ImGui::TextColored(p.textMuted, "%d days a year", c.daysPerYear());
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Weekdays")) {
            int count = static_cast<int>(s.weekdayEdit.size());
            ImGui::SetNextItemWidth(em * 8);
            if (ui::InputInt("Days a week", &count))
                s.weekdayEdit.resize(static_cast<std::size_t>(std::clamp(count, 1, 14)));
            for (std::size_t i = 0; i < s.weekdayEdit.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                ImGui::SetNextItemWidth(std::min(em * 14, ImGui::GetContentRegionAvail().x));
                ImGui::InputTextWithHint("##day", ("Day " + std::to_string(i + 1)).c_str(), &s.weekdayEdit[i]);
                ImGui::PopID();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Holidays", nullptr, s.calendarEditTab == 2 ? ImGuiTabItemFlags_SetSelected : 0)) {
            // Each region with its holidays.
            std::vector<std::string> regions = c.holidayRegions;
            for (const auto& h : c.holidays)
                if (std::find(regions.begin(), regions.end(), h.region) == regions.end()) regions.push_back(h.region);
            int removeHoliday = -1, removeRegion = -1;
            for (std::size_t r = 0; r < regions.size(); ++r) {
                ImGui::PushID(static_cast<int>(r));
                ImGui::Spacing();
                ui::FitTextColored(p.accent, regions[r].empty() ? "Everywhere" : regions[r]);
                const bool listed =
                    std::find(c.holidayRegions.begin(), c.holidayRegions.end(), regions[r]) != c.holidayRegions.end();
                bool any = false;
                for (std::size_t h = 0; h < c.holidays.size(); ++h) {
                    if (c.holidays[h].region != regions[r]) continue;
                    any = true;
                    ImGui::PushID(static_cast<int>(h));
                    ImGui::Indent(em);
                    const std::string line = dnd::formatHolidayDate(c.holidays[h], c) + ": " + c.holidays[h].name;
                    ui::BeginRightAligned("hol");
                    if (ui::SmallIconButton(ICON_FA_XMARK, "##rm")) removeHoliday = static_cast<int>(h);
                    ui::Tooltip("Remove this holiday");
                    ui::EndRightAligned();
                    ImGui::SameLine(ImGui::GetCursorStartPos().x + em);
                    ui::FitText(line, ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - em * 0.5f);
                    ImGui::Unindent(em);
                    ImGui::PopID();
                }
                if (!any) {
                    ImGui::Indent(em);
                    ImGui::TextColored(p.textMuted, "No holidays yet");
                    if (listed) {
                        ImGui::SameLine();
                        if (ui::SmallIconButton(ICON_FA_TRASH, "##rmregion")) removeRegion = static_cast<int>(r);
                        ui::Tooltip("Remove this region");
                    }
                    ImGui::Unindent(em);
                }
                ImGui::PopID();
            }
            if (removeHoliday >= 0) c.holidays.erase(c.holidays.begin() + removeHoliday);
            if (removeRegion >= 0)
                c.holidayRegions.erase(std::find(c.holidayRegions.begin(), c.holidayRegions.end(),
                                                 regions[static_cast<std::size_t>(removeRegion)]));
            ImGui::Spacing();
            ImGui::Separator();
            // Add a holiday.
            ui::SectionLabel("Add a holiday");
            ImGui::SetNextItemWidth(em * 9);
            ImGui::InputTextWithHint("##hdate", "Celis 14 / Kholm 20-22", &s.holidayDate);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(std::max(em * 6, ImGui::GetContentRegionAvail().x - em * 9 -
                                                         ImGui::GetFrameHeight() -
                                                         ImGui::GetStyle().ItemSpacing.x * 2));
            ImGui::InputTextWithHint("##hname", "Name, e.g. Festival of Light", &s.holidayName);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em * 9);
            if (ImGui::BeginCombo("##hregion", s.holidayRegion.empty() ? "Everywhere" : s.holidayRegion.c_str())) {
                if (ui::Selectable("Everywhere", s.holidayRegion.empty())) s.holidayRegion.clear();
                for (const auto& r : c.holidayRegions)
                    if (ui::Selectable(r.c_str(), r == s.holidayRegion)) s.holidayRegion = r;
                ImGui::EndCombo();
            }
            dnd::Holiday h;
            const bool dateOk = dnd::parseHolidayDate(s.holidayDate, c, h);
            ImGui::SameLine();
            ImGui::BeginDisabled(!dateOk || dnd::trim(s.holidayName).empty());
            if (ui::SmallIconButton(ICON_FA_PLUS, "##addh")) {
                h.name = dnd::trim(s.holidayName);
                h.region = s.holidayRegion;
                c.holidays.push_back(h);
                s.holidayName.clear();
                s.holidayDate.clear();
            }
            ImGui::EndDisabled();
            ui::Tooltip("Add the holiday");
            if (!dnd::trim(s.holidayDate).empty() && !dateOk)
                ui::WrapText(p.warning, "Write the date as a month and a day of this calendar, like \"Celis 14\" or "
                                        "\"Kholm 20-22\".");
            ImGui::SetNextItemWidth(em * 12);
            ImGui::InputTextWithHint("##region", "New region, e.g. Drester", &s.newRegion);
            ImGui::SameLine();
            const std::string region = dnd::trim(s.newRegion);
            ImGui::BeginDisabled(region.empty() || std::find(c.holidayRegions.begin(), c.holidayRegions.end(),
                                                             region) != c.holidayRegions.end());
            if (ui::Button("Add region")) {
                c.holidayRegions.push_back(region);
                s.holidayRegion = region;
                s.newRegion.clear();
            }
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    s.calendarEditTab = 0;
    ImGui::EndChild();
    if (ui::DialogButtons("Save to the calendar note")) {
        const dnd::VaultIndex& vault = vaultStore().index();
        if (const auto text = vault.text(s.calendarPath)) {
            std::string out = dnd::calendarNoteWithWeekdays(*text, s.weekdayEdit);
            out = dnd::calendarNoteWithMonths(out, c);
            if (c.holidays.size() != s.calendar.holidays.size() || c.holidayRegions != s.calendar.holidayRegions ||
                dnd::calendarNoteWithHolidays("", c) != dnd::calendarNoteWithHolidays("", s.calendar))
                out = dnd::calendarNoteWithHolidays(out, c); // only when they changed
            std::string error;
            if (out == *text) {
                Toast("Nothing changed", ToastKind::Info);
            } else if (dnd::writeFileAtomic(vault.absolutePath(s.calendarPath), out, &error)) {
                vaultStore().refreshSoon();
                s.calendarFor = -1; // read it again
                Toast("Saved the calendar", ToastKind::Success);
            } else {
                Toast("Couldn't save: " + error, ToastKind::Error);
            }
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void DrawEventEditor(WorldPageState& s) {
    if (s.askEvent) {
        ImGui::OpenPopup("Add event");
        s.askEvent = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Add event", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    dnd::WorldEvent& e = s.eventDraft;
    const bool campaign = campaigns().active();
    if (campaign) {
        static const char* const kTargets[] = {"This campaign", "The world calendar"};
        int target = s.eventForCampaign ? 0 : 1;
        if (ui::SegmentedControl("##evtarget", kTargets, 2, &target)) s.eventForCampaign = target == 0;
    }
    const bool toCampaign = campaign && s.eventForCampaign;
    ImGui::TextColored(palette().textMuted, "%s",
                       toCampaign
                           ? "Saved into the campaign's DnD Toolbox/Schedule.md (only this campaign)"
                           : ("Saved into the \"Events\" list of " + s.calendarPath + " (every campaign)").c_str());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 22);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##text", "Festival of Light, the ritual completes...", &e.text);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    const int months = static_cast<int>(s.calendar.months.size());
    e.month = std::clamp(e.month, 0, std::max(0, months - 1));
    if (ImGui::BeginCombo("##month", months ? s.calendar.months[static_cast<std::size_t>(e.month)].name.c_str() : "")) {
        for (int m = 0; m < months; ++m)
            if (ui::Selectable(s.calendar.months[static_cast<std::size_t>(m)].name.c_str(), m == e.month)) e.month = m;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ui::InputInt("day", &e.day);
    const int monthDays = months ? s.calendar.months[static_cast<std::size_t>(e.month)].days : 1;
    e.day = std::clamp(e.day, 1, std::max(1, monthDays));
    ImGui::Checkbox("Every year", &s.eventYearly);
    if (!s.eventYearly) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (e.year <= 0) e.year = s.now.year;
        ui::InputInt("year", &e.year);
        e.year = std::max(1, e.year);
    }
    ImGui::Spacing();
    if (ui::DialogButtons(ICON_FA_FLOPPY_DISK "  Add to the calendar", !dnd::trim(e.text).empty())) {
        dnd::WorldEvent event = e;
        event.text = dnd::trim(event.text);
        if (s.eventYearly) event.year = 0;
        const dnd::VaultIndex& vault = vaultStore().index();
        if (toCampaign) {
            const std::string path = schedulePath();
            std::string current = dnd::readFile(path).value_or(
                "# Schedule\n\nThe campaign's planned events (faction moves, plot events), one per line: "
                "\"- Month day, year: what happens\" (leave out the year for every year).\n");
            std::string error;
            if (dnd::writeFileAtomic(path, dnd::calendarNoteWithEvent(current, event, s.calendar), &error)) {
                s.schedule.push_back(event);
                Toast("Added " + event.text + " on " + dnd::formatEventDate(event, s.calendar), ToastKind::Success);
            } else {
                Toast("Couldn't save: " + error, ToastKind::Error);
            }
        } else if (const auto text = vault.text(s.calendarPath)) {
            std::string error;
            if (dnd::writeFileAtomic(vault.absolutePath(s.calendarPath),
                                     dnd::calendarNoteWithEvent(*text, event, s.calendar), &error)) {
                s.events.push_back(event);
                vaultStore().refreshSoon();
                Toast("Added " + event.text + " on " + dnd::formatEventDate(event, s.calendar), ToastKind::Success);
            } else {
                Toast("Couldn't save: " + error, ToastKind::Error);
            }
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Session timer: play time, plus the in-game dates it covered for the session note.
void DrawTimer(WorldPageState& s) {
    ImGui::Spacing();
    ui::SectionLabel("Session timer");
    const double elapsed = s.timerElapsed + (s.timerRunning ? ImGui::GetTime() - s.timerStartedAt : 0.0);
    {
        ScopedFont font(fonts().heading, 1.1f);
        ImGui::TextUnformatted(clockText(elapsed).c_str());
    }
    ImGui::SameLine();
    if (ui::Button(s.timerRunning ? ICON_FA_PAUSE "  Pause" : ICON_FA_PLAY "  Start")) {
        if (s.timerRunning) {
            s.timerElapsed += ImGui::GetTime() - s.timerStartedAt;
        } else {
            s.timerStartedAt = ImGui::GetTime();
            if (!s.sessionStarted) {
                s.sessionStart = s.now;
                s.sessionStarted = true;
            }
        }
        s.timerRunning = !s.timerRunning;
    }
    ui::FlowSameLine(ui::ButtonWidth("Reset"));
    if (ui::Button("Reset")) {
        s.timerRunning = false;
        s.timerElapsed = 0;
        s.sessionStarted = false;
    }
    if (campaigns().active()) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FEATHER_POINTED "  Write to session note"));
        if (ui::Button(ICON_FA_FEATHER_POINTED "  Write to session note")) WriteSessionNote(s);
        ui::Tooltip("Adds play time and the in-game dates to today's session note (and its properties)");
    }
}

// The month at a glance (#402): weeks by weekdays, today ringed, and a mark per holiday or world event, campaign
// event and quest deadline; hover a day for its list. The arrows page through months; Today comes back.
void DrawMonthGrid(WorldPageState& s) {
    const Palette& p = palette();
    const dnd::Calendar& c = s.calendar;
    if (!c.valid()) return;
    const float em = ImGui::GetFontSize();
    if (s.gridMonth < 0 || s.gridMonth >= static_cast<int>(c.months.size())) {
        s.gridYear = s.now.year;
        s.gridMonth = s.now.month;
    }
    ImGui::Spacing();
    ui::SectionLabel("Month");
    const auto step = [&](int by) {
        const int count = static_cast<int>(c.months.size());
        int m = s.gridMonth + by, y = s.gridYear;
        if (m < 0) m += count, --y;
        if (m >= count) m -= count, ++y;
        if (y >= 1) s.gridYear = y, s.gridMonth = m;
    };
    if (ui::SmallIconButton(ICON_FA_CHEVRON_LEFT, "##prev_month")) step(-1);
    ui::Tooltip("Previous month");
    ImGui::SameLine();
    const bool atToday = s.gridYear == s.now.year && s.gridMonth == s.now.month;
    const std::string title = c.months[static_cast<std::size_t>(s.gridMonth)].name + " " + std::to_string(s.gridYear);
    const float todayWidth = atToday ? 0.0f : ui::ButtonWidth("Today") + ImGui::GetStyle().ItemSpacing.x;
    ui::FitText(title, ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - todayWidth -
                           ImGui::GetStyle().ItemSpacing.x * 2);
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_CHEVRON_RIGHT, "##next_month")) step(1);
    ui::Tooltip("Next month");
    if (!atToday) {
        ImGui::SameLine();
        if (ui::Button("Today")) s.gridMonth = -1;
    }
    const int cols = std::max(1, static_cast<int>(c.weekdays.size()));
    const int days = c.months[static_cast<std::size_t>(s.gridMonth)].days;
    const int first = dnd::weekdayOf({s.gridYear, s.gridMonth, 1, 0}, c);
    const int rows = (first + days + cols - 1) / cols;
    const float width = ImGui::GetContentRegionAvail().x;
    const float cellW = width / static_cast<float>(cols),
                cellH = std::max(em * 2.4f, std::min(cellW * 0.8f, em * 3.2f));
    const float headH = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##month_grid", ImVec2(width, headH + cellH * static_cast<float>(rows)));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Weekday headings: the name (or its number when unnamed), fitted to the column.
    for (int d = 0; d < cols; ++d) {
        const std::string name = c.weekdays.empty() || dnd::trim(c.weekdays[static_cast<std::size_t>(d)]).empty()
                                     ? std::to_string(d + 1)
                                     : c.weekdays[static_cast<std::size_t>(d)];
        const float x = origin.x + cellW * static_cast<float>(d);
        const float tw = std::min(ImGui::CalcTextSize(name.c_str()).x, cellW - em * 0.4f);
        ui::DrawFittedText(dl, ImVec2(x + (cellW - tw) * 0.5f, origin.y), x + cellW - em * 0.2f,
                           ImGui::GetColorU32(p.textMuted), name.c_str());
    }
    struct Mark {
        const std::vector<dnd::WorldEvent>* list;
        ImVec4 color;
        const char* kind;
    };
    const Mark marks[] = {
        {&s.events, p.accent, "World"}, {&s.schedule, p.info, "Campaign"}, {&s.deadlines, p.warning, "Deadline"}};
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for (int day = 1; day <= days; ++day) {
        const int cell = first + day - 1;
        const int row = cell / cols, col = cell % cols; // whole rows
        const ImVec2 a(origin.x + cellW * static_cast<float>(col) + 1,
                       origin.y + headH + cellH * static_cast<float>(row) + 1);
        const ImVec2 b(a.x + cellW - 2, a.y + cellH - 2);
        const bool today = atToday && day == s.now.day;
        const bool hot = hovered && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
        dl->AddRectFilled(a, b, ImGui::GetColorU32(hot ? p.border : p.surfaceHover), em * 0.2f);
        if (today) dl->AddRect(a, b, ImGui::GetColorU32(p.accent), em * 0.2f, 0, 2.0f);
        const std::string number = std::to_string(day);
        dl->AddText(ImVec2(a.x + em * 0.3f, a.y + em * 0.15f), ImGui::GetColorU32(today ? p.accent : p.text),
                    number.c_str());
        // A dot per kind of event that day.
        std::string tip;
        float dotX = a.x + em * 0.5f + ImGui::CalcTextSize(number.c_str()).x + em * 0.25f;
        for (const auto& m : marks) {
            const auto on = dnd::eventsOn(*m.list, s.gridYear, s.gridMonth, day);
            if (on.empty()) continue;
            if (dotX < b.x - em * 0.3f)
                dl->AddCircleFilled(ImVec2(dotX, a.y + em * 0.15f + ImGui::GetTextLineHeight() * 0.5f), em * 0.2f,
                                    ImGui::GetColorU32(m.color));
            dotX += em * 0.55f;
            for (const auto& e : on) tip += std::string(tip.empty() ? "" : "\n") + m.kind + ": " + e.text;
        }
        if (hot) {
            const std::string date =
                c.weekdayName(cell % cols) + ", " + c.months[static_cast<std::size_t>(s.gridMonth)].name + " " + number;
            ui::ShowTooltip((tip.empty() ? date : std::string(date).append("\n").append(tip)).c_str());
        }
    }
}

void DrawClock(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    loadCalendar(s);
    loadDate(s);
    if (!s.calendar.valid()) {
        ImGui::TextWrapped(
            "No calendar note found. Add a note called \"Calendar\" with \"## Months\" (a numbered list) to "
            "your vault, like Sagar's Celecian Calendar.");
        return;
    }
    if (!campaigns().active()) ui::WrapText(p.warning, "Open a campaign to keep its date (each campaign has its own).");
    {
        ScopedFont font(fonts().heading, 1.2f);
        ImGui::TextUnformatted(dnd::formatGameTime(s.now, s.calendar).c_str());
    }
    const std::string season = dnd::seasonOf(s.now, s.calendar);
    ImGui::TextColored(p.textMuted, "%s%s%s", s.calendar.name.c_str(), season.empty() ? "" : " - ", season.c_str());
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_PEN, "Edit the calendar: months, weekdays and holidays")) s.editCalendar = true;
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_CALENDAR_DAYS, "Set the date")) {
        s.setYear = s.now.year;
        s.setMonth = s.now.month;
        s.setDay = s.now.day;
        s.setHour = s.now.minute / 60;
        ImGui::OpenPopup("set_date");
    }
    if (ImGui::BeginPopup("set_date")) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ui::InputInt("Year", &s.setYear);
        std::vector<const char*> months;
        months.reserve(s.calendar.months.size());
        for (const auto& m : s.calendar.months) months.push_back(m.name.c_str());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
        ImGui::Combo("Month", &s.setMonth, months.data(), static_cast<int>(months.size()));
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ui::InputInt("Day", &s.setDay);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ui::InputInt("Hour", &s.setHour);
        s.setYear = std::max(1, s.setYear);
        s.setDay = std::clamp(s.setDay, 1, s.calendar.months[static_cast<std::size_t>(s.setMonth)].days);
        s.setHour = std::clamp(s.setHour, 0, 23);
        if (ui::PrimaryButton("Set")) {
            s.now = {s.setYear, s.setMonth, s.setDay, s.setHour * 60};
            syncSeason(s);
            saveDate(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // Advance.
    struct Step {
        const char* label;
        long long minutes;
        const char* tip;
    };
    static const Step steps[] = {{"+10 min", 10, "10 minutes"},
                                 {"+1 h", 60, "1 hour"},
                                 {ICON_FA_MUG_HOT " Short rest", 60, "Short rest: 1 hour"},
                                 {ICON_FA_BED " Long rest", 8 * 60, "Long rest: 8 hours"},
                                 {"+1 day", 1440, "1 day"}};
    for (std::size_t i = 0; i < std::size(steps); ++i) {
        if (i) ImGui::SameLine();
        if (ui::Button(steps[i].label)) advanceClock(ctx, s, steps[i].minutes);
        ui::Tooltip(steps[i].tip);
    }
    ImGui::Checkbox("Weather follows the season", &s.autoSeason);

    DrawTimer(s);

    // Reminders.
    ImGui::Spacing();
    ui::SectionLabel("Reminders (in-game time)");
    static const std::pair<const char*, int> presets[] = {
        {"Torch", 60}, {"Light spell", 60}, {"Short rest", 60}, {"Long rest", 480}, {"Rations", 1440}};
    for (std::size_t i = 0; i < std::size(presets); ++i) {
        if (i) ImGui::SameLine();
        if (ImGui::SmallButton(presets[i].first))
            s.reminders.push_back({presets[i].first, dnd::toMinutes(s.now, s.calendar) + presets[i].second});
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    ImGui::InputTextWithHint("##rem", "Custom, e.g. Bless", &s.reminderLabel);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ui::InputInt("min", &s.reminderMinutes);
    s.reminderMinutes = std::clamp(s.reminderMinutes, 1, 60 * 24 * 30);
    ImGui::SameLine();
    ImGui::BeginDisabled(dnd::trim(s.reminderLabel).empty());
    if (ui::SmallIconButton(ICON_FA_PLUS, "##addrem")) {
        s.reminders.push_back({dnd::trim(s.reminderLabel), dnd::toMinutes(s.now, s.calendar) + s.reminderMinutes});
        s.reminderLabel.clear();
    }
    ImGui::EndDisabled();
    const long long nowMin = dnd::toMinutes(s.now, s.calendar);
    int remove = -1;
    for (std::size_t i = 0; i < s.reminders.size(); ++i) {
        const auto& r = s.reminders[i];
        ImGui::PushID(static_cast<int>(i));
        const long long left = r.ends - nowMin;
        ImGui::Text("%s", r.label.c_str());
        ImGui::SameLine();
        ImGui::TextColored(left <= 10 ? p.warning : p.textMuted, "%lld h %02lld min left", left / 60, left % 60);
        ImGui::SameLine();
        if (ui::SmallIconButton(ICON_FA_XMARK, "##remove")) remove = static_cast<int>(i);
        ImGui::PopID();
    }
    if (remove >= 0) s.reminders.erase(s.reminders.begin() + remove);

    // Timeline.
    ImGui::Spacing();
    ui::SectionLabel("Upcoming events (next 30 days)");
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_PLUS, "##addevent")) {
        s.eventDraft = {0, s.now.month, s.now.day, ""};
        s.eventYearly = true;
        s.askEvent = true;
    }
    ui::Tooltip("Add an event: to the campaign's schedule (faction moves, plot events) or the world calendar "
                "(festivals). Quest deadlines come from a \"Deadline: Celis 20, 3\" line in a quest.");
    loadSchedule(s);
    struct Upcoming {
        int days;
        dnd::WorldEvent event;
        const char* icon;
        const char* tip;
    };
    std::vector<Upcoming> upcoming;
    const auto add = [&](const std::vector<dnd::WorldEvent>& list, const char* icon, const char* tip) {
        for (const auto& [days, e] : dnd::upcomingEvents(list, s.now, 30, s.calendar))
            upcoming.push_back({days, e, icon, tip});
    };
    add(s.events, ICON_FA_FLAG, "World calendar");
    add(s.schedule, ICON_FA_CHESS_KNIGHT, "Campaign schedule");
    add(s.deadlines, ICON_FA_HOURGLASS_END, "Quest deadline");
    std::stable_sort(upcoming.begin(), upcoming.end(),
                     [](const Upcoming& a, const Upcoming& b) { return a.days < b.days; });
    if (upcoming.empty())
        ImGui::TextColored(p.textMuted, s.events.empty() && s.schedule.empty() && s.deadlines.empty()
                                            ? "No events yet: add faction moves, festivals or plot events with +."
                                            : "Nothing in the next 30 days.");
    for (const auto& u : upcoming) {
        ImGui::PushID(&u);
        ImGui::TextColored(u.icon == std::string(ICON_FA_HOURGLASS_END) ? p.warning : p.textMuted, "%s", u.icon);
        ui::Tooltip(u.tip);
        ImGui::SameLine();
        ImGui::TextColored(
            u.days == 0 ? p.accent : p.textMuted, "%s",
            u.days == 0 ? "Today" : (u.days == 1 ? "Tomorrow" : ("In " + std::to_string(u.days) + " days")).c_str());
        ImGui::SameLine();
        ImGui::Text("%s: %s", dnd::formatEventDate(u.event, s.calendar).c_str(), u.event.text.c_str());
        ImGui::PopID();
    }
    DrawMonthGrid(s);
    DrawEventEditor(s);
    DrawCalendarEditor(s);
}

} // namespace MyApp::wp
