// World page: the Calendar tab (#449). The date at the top, then Month (a big grid and a day panel), Year (every
// month small), Agenda (what's coming up and what happened) and the world Timeline as sub-tabs.

#include "ui/world_page_internal.h"

#include "core/calendar.h"
#include "core/calendar_agenda.h"
#include "core/recap.h"
#include "core/storage.h"
#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/fonts.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace MyApp::wp {

namespace {

struct KindLook {
    const char* icon;
    const char* name;
    ImVec4 color;
};
// Each kind's icon and color: the dots never say the kind by color alone (#409), the day panel and agenda show
// the icons.
KindLook kindLook(dnd::AgendaKind kind) {
    const Palette& p = palette();
    switch (kind) {
    case dnd::AgendaKind::World: return {ICON_FA_FLAG, "World event or holiday", p.accent};
    case dnd::AgendaKind::Campaign: return {ICON_FA_CHESS_KNIGHT, "Campaign event", p.info};
    case dnd::AgendaKind::Deadline: return {ICON_FA_HOURGLASS_END, "Quest deadline", p.warning};
    case dnd::AgendaKind::Session: return {ICON_FA_FEATHER_POINTED, "Session played", p.success};
    }
    return {"", "", p.textMuted};
}

// What falls on one day: events and deadlines, and every session whose in-game span covers it.
std::vector<dnd::AgendaItem> itemsOn(const WorldPageState& s, int year, int month, int day) {
    const dnd::GameTime d{year, month, day, 0};
    auto items = dnd::agendaBetween(s.events, s.schedule, s.deadlines, {}, d, d, s.calendar);
    for (const auto& p : s.played)
        if (dnd::sessionOnDay(p, year, month, day, s.calendar))
            items.push_back({dnd::AgendaKind::Session,
                             d,
                             "Session " + (p.number > 0 ? std::to_string(p.number) + " " : "") + "(" + p.title + ")",
                             p.path,
                             false,
                             {p.end.year, p.end.month, p.end.day, 0}});
    return items;
}

std::string dayTitle(const WorldPageState& s, const dnd::GameTime& d) {
    const dnd::Calendar& c = s.calendar;
    return c.weekdayName(dnd::weekdayOf(d, c)) + ", " + c.months[static_cast<std::size_t>(d.month)].name + " " +
           std::to_string(d.day) + ", year " + std::to_string(d.year);
}

bool sameDay(const dnd::GameTime& a, const dnd::GameTime& b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

void stepMonth(WorldPageState& s, int by) {
    const int count = static_cast<int>(s.calendar.months.size());
    int m = s.gridMonth + by, y = s.gridYear;
    if (m < 0) m += count, --y;
    if (m >= count) m -= count, ++y;
    if (y >= 1) s.gridYear = y, s.gridMonth = m;
}

void showDay(WorldPageState& s, const dnd::GameTime& d) {
    s.gridYear = d.year;
    s.gridMonth = d.month;
    s.picked = true;
    s.pick = {d.year, d.month, d.day, 0};
    s.calendarSub = 0;
}

// The month grid: weekday headings, a cell per day with its number, a dot per kind and, when there's room, the
// first items' names. Today is ringed, the picked day filled; a click picks a day.
void drawMonth(WorldPageState& s) {
    const Palette& p = palette();
    const dnd::Calendar& c = s.calendar;
    const float em = ImGui::GetFontSize();
    // Month and year, the arrows, Today.
    if (ui::SmallIconButton(ICON_FA_CHEVRON_LEFT, "##prev_month")) stepMonth(s, -1);
    ui::Tooltip("Previous month");
    ImGui::SameLine();
    const bool atToday = s.gridYear == s.now.year && s.gridMonth == s.now.month;
    {
        ScopedFont font(fonts().heading, 1.15f);
        const std::string title =
            c.months[static_cast<std::size_t>(s.gridMonth)].name + ", year " + std::to_string(s.gridYear);
        ui::FitText(title, ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 2 - ui::ButtonWidth("Today"));
    }
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_CHEVRON_RIGHT, "##next_month")) stepMonth(s, 1);
    ui::Tooltip("Next month");
    if (!atToday) {
        ImGui::SameLine();
        if (ui::Button("Today")) {
            s.gridMonth = -1;
            s.picked = false;
        }
    }
    if (const std::string& note = c.months[static_cast<std::size_t>(s.gridMonth)].note; !note.empty())
        ImGui::TextColored(p.textMuted, "%s", note.c_str());

    const int cols = std::max(1, static_cast<int>(c.weekdays.size()));
    const int days = c.months[static_cast<std::size_t>(s.gridMonth)].days;
    const int first = dnd::weekdayOf({s.gridYear, s.gridMonth, 1, 0}, c);
    const int rows = (first + days + cols - 1) / cols;
    const float width = ImGui::GetContentRegionAvail().x;
    const float cellW = width / static_cast<float>(cols);
    const float headH = ImGui::GetTextLineHeightWithSpacing();
    const float cellH = std::clamp((ImGui::GetContentRegionAvail().y - headH) / static_cast<float>(rows), em * 3.0f,
                                   std::max(em * 3.0f, cellW * 0.9f));
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##month_grid", ImVec2(width, headH + cellH * static_cast<float>(rows)));
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int d = 0; d < cols; ++d) {
        const std::string name = c.weekdays.empty() || dnd::trim(c.weekdays[static_cast<std::size_t>(d)]).empty()
                                     ? std::to_string(d + 1)
                                     : c.weekdays[static_cast<std::size_t>(d)];
        const float x = origin.x + cellW * static_cast<float>(d);
        const float tw = std::min(ImGui::CalcTextSize(name.c_str()).x, cellW - em * 0.4f);
        ui::DrawFittedText(dl, ImVec2(x + (cellW - tw) * 0.5f, origin.y), x + cellW - em * 0.2f,
                           ImGui::GetColorU32(p.textMuted), name.c_str());
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float line = ImGui::GetTextLineHeight();
    for (int day = 1; day <= days; ++day) {
        const int cell = first + day - 1;
        const int row = cell / cols, col = cell % cols;
        const ImVec2 a(origin.x + cellW * static_cast<float>(col) + 1,
                       origin.y + headH + cellH * static_cast<float>(row) + 1);
        const ImVec2 b(a.x + cellW - 2, a.y + cellH - 2);
        const bool today = atToday && day == s.now.day;
        const bool picked = s.picked && sameDay(s.pick, {s.gridYear, s.gridMonth, day, 0});
        const bool hot = hovered && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
        if (hot && clicked) {
            s.picked = true;
            s.pick = {s.gridYear, s.gridMonth, day, 0};
        }
        dl->AddRectFilled(a, b,
                          ImGui::GetColorU32(picked ? ui::WithAlpha(p.accent, 0.18f)
                                             : hot  ? p.border
                                                    : p.surfaceHover),
                          em * 0.25f);
        if (today) dl->AddRect(a, b, ImGui::GetColorU32(p.accent), em * 0.25f, 0, 2.0f);
        const std::string number = std::to_string(day);
        dl->AddText(ImVec2(a.x + em * 0.35f, a.y + em * 0.2f), ImGui::GetColorU32(today ? p.accent : p.text),
                    number.c_str());
        const auto items = itemsOn(s, s.gridYear, s.gridMonth, day);
        // A dot per kind beside the number, then the first items' names as long as they fit.
        float dotX = a.x + em * 0.6f + ImGui::CalcTextSize(number.c_str()).x + em * 0.2f;
        bool seen[4] = {false, false, false, false};
        for (const auto& item : items) {
            const int k = static_cast<int>(item.kind);
            if (seen[k]) continue;
            seen[k] = true;
            if (dotX < b.x - em * 0.3f)
                dl->AddCircleFilled(ImVec2(dotX, a.y + em * 0.2f + line * 0.5f), em * 0.2f,
                                    ImGui::GetColorU32(kindLook(item.kind).color));
            dotX += em * 0.55f;
        }
        float y = a.y + em * 0.25f + line;
        std::size_t shown = 0;
        for (const auto& item : items) {
            if (y + line > b.y - em * 0.1f) break;
            // A session's cell shows "Session 20"; its real date is in the tooltip and the day panel.
            const std::string label = item.kind == dnd::AgendaKind::Session && item.text.find(" (") != std::string::npos
                                          ? item.text.substr(0, item.text.find(" ("))
                                          : item.text;
            ui::DrawFittedText(dl, ImVec2(a.x + em * 0.35f, y), b.x - em * 0.3f,
                               ImGui::GetColorU32(kindLook(item.kind).color), label.c_str());
            y += line;
            ++shown;
        }
        if (shown < items.size() && shown > 0) // "+2 more" over the last line
            dl->AddText(ImVec2(b.x - em * 0.3f - ImGui::CalcTextSize("...").x, y - line),
                        ImGui::GetColorU32(p.textMuted), "...");
        if (hot) {
            std::string tip = dayTitle(s, {s.gridYear, s.gridMonth, day, 0});
            for (const auto& item : items) tip += std::string("\n") + kindLook(item.kind).icon + "  " + item.text;
            ui::ShowTooltip((tip + "\nClick to see the day").c_str());
        }
    }
}

// The picked day (today when none): what's on it, and buttons to add an event, make it today and add a session to
// the timeline. Today's panel also has the reminders.
void drawDayPanel(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    const dnd::GameTime day = s.picked ? s.pick : dnd::GameTime{s.now.year, s.now.month, s.now.day, 0};
    const bool today = sameDay(day, s.now);
    {
        ScopedFont font(fonts().heading, 1.1f);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(dayTitle(s, day).c_str());
        ImGui::PopTextWrapPos();
    }
    if (today) ui::Chip("Today", p.accent);
    ImGui::Spacing();
    const auto items = itemsOn(s, day.year, day.month, day.day);
    if (items.empty()) ImGui::TextColored(p.textMuted, "Nothing on this day.");
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        const KindLook look = kindLook(item.kind);
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(look.color, "%s", look.icon);
        ui::Tooltip(look.name);
        ImGui::SameLine();
        if (item.path.empty()) {
            ui::WrapText(p.text, item.text);
        } else {
            if (ui::FitSelectable(item.text)) OpenNoteInBrowser(ctx, item.path);
            ui::Tooltip("Open the session note");
            // One click to the timeline: the session's recap, under this day.
            const auto text = vaultStore().index().text(item.path);
            const std::string recap = text ? dnd::trim(dnd::noteRecap(*text)) : "";
            ImGui::Indent(ImGui::GetFontSize() * 1.4f);
            DrawAddToTimeline(&day, recap.empty() ? item.text : recap);
            ImGui::Unindent(ImGui::GetFontSize() * 1.4f);
        }
        ImGui::PopID();
    }
    ImGui::Spacing();
    if (ui::Button(ICON_FA_PLUS "  Event")) {
        s.eventDraft = {day.year, day.month, day.day, ""};
        s.eventYearly = false;
        s.askEvent = true;
    }
    ui::Tooltip("Add an event on this day: to the campaign's schedule or the world calendar");
    if (!today) {
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_CALENDAR_CHECK "  Make this today"));
        if (ui::Button(ICON_FA_CALENDAR_CHECK "  Make this today")) {
            s.now = {day.year, day.month, day.day, s.now.minute};
            syncSeason(s);
            saveDate(s);
        }
        ui::Tooltip("Set the campaign's date to this day (the time of day stays)");
    }
    // Sessions played before the clock stamped them (#454): put one on this day by hand.
    if (campaigns().active()) {
        const auto sessions = CampaignSessions();
        std::vector<std::string> labels;
        for (auto it = sessions.rbegin(); it != sessions.rend(); ++it)
            labels.push_back((it->number > 0 ? "Session " + std::to_string(it->number) + " - " : "") + it->title);
        if (!labels.empty()) {
            int pick = -1;
            ImGui::Spacing();
            if (ui::SearchCombo("##session_day", labels, &pick, "Played this day...",
                                ImGui::GetContentRegionAvail().x) &&
                pick >= 0) {
                const auto& sn = sessions[sessions.size() - 1 - static_cast<std::size_t>(pick)];
                const std::string full = vaultStore().index().absolutePath(sn.path);
                if (const auto text = dnd::readFile(full)) {
                    if (SaveOrToast(full, dnd::sessionNoteWithGameDay(*text, day, s.calendar), "the session note")) {
                        vaultStore().refreshSoon();
                        Toast(labels[static_cast<std::size_t>(pick)] + " is now on " + dayTitle(s, day),
                              ToastKind::Success);
                    }
                }
            }
            ui::Tooltip("Put a session on this day (sessions already dated stretch to include it)");
        }
    }
    if (today) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        DrawReminders(s);
    }
}

void drawMonthTab(ToolContext& ctx, WorldPageState& s) {
    const float em = ImGui::GetFontSize();
    const float avail = ImGui::GetContentRegionAvail().x;
    const bool side = avail > em * 44;
    const float panel = side ? std::min(em * 18, avail * 0.32f) : 0.0f;
    ImGui::BeginChild("##month", ImVec2(side ? avail - panel - ImGui::GetStyle().ItemSpacing.x : 0,
                                        side ? 0 : ImGui::GetContentRegionAvail().y * 0.65f));
    drawMonth(s);
    ImGui::EndChild();
    if (side) ImGui::SameLine();
    ImGui::BeginChild("##day", ImVec2(0, 0), ImGuiChildFlags_Borders);
    drawDayPanel(ctx, s);
    ImGui::EndChild();
}

// Every month of a year, small, with a dot on each day that has something; a click opens it in Month.
void drawYearTab(WorldPageState& s) {
    const Palette& p = palette();
    const dnd::Calendar& c = s.calendar;
    const float em = ImGui::GetFontSize();
    if (s.yearView < 1) s.yearView = s.now.year;
    if (ui::SmallIconButton(ICON_FA_CHEVRON_LEFT, "##prev_year") && s.yearView > 1) --s.yearView;
    ui::Tooltip("Previous year");
    ImGui::SameLine();
    {
        ScopedFont font(fonts().heading, 1.15f);
        ImGui::TextUnformatted(("Year " + std::to_string(s.yearView)).c_str());
    }
    ImGui::SameLine();
    if (ui::SmallIconButton(ICON_FA_CHEVRON_RIGHT, "##next_year")) ++s.yearView;
    ui::Tooltip("Next year");
    if (s.yearView != s.now.year) {
        ImGui::SameLine();
        if (ui::Button("This year")) s.yearView = s.now.year;
    }
    ImGui::BeginChild("##year");
    const int cols = std::max(1, static_cast<int>(c.weekdays.size()));
    const float cell = em * 1.55f;
    const float monthW = cell * static_cast<float>(cols) + em;
    const int perRow = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / (monthW + em * 0.5f)));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for (int m = 0; m < static_cast<int>(c.months.size()); ++m) {
        if (m % perRow) ImGui::SameLine(0, em * 0.5f);
        const int days = c.months[static_cast<std::size_t>(m)].days;
        const int first = dnd::weekdayOf({s.yearView, m, 1, 0}, c);
        const int rows = (first + days + cols - 1) / cols;
        ImGui::BeginGroup();
        ImGui::PushID(m);
        const bool current = s.yearView == s.now.year && m == s.now.month;
        if (ui::FitSelectable(c.months[static_cast<std::size_t>(m)].name, current, 0, ImVec2(monthW, 0)))
            showDay(s, {s.yearView, m, current ? s.now.day : 1, 0});
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##days", ImVec2(monthW, cell * static_cast<float>(rows)));
        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        for (int day = 1; day <= days; ++day) {
            const int at = first + day - 1;
            const int row = at / cols, column = at % cols;
            const ImVec2 a(origin.x + em * 0.5f + cell * static_cast<float>(column),
                           origin.y + cell * static_cast<float>(row));
            const ImVec2 b(a.x + cell - 2, a.y + cell - 2);
            const bool today = current && day == s.now.day;
            const bool hot = hovered && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
            const auto items = itemsOn(s, s.yearView, m, day);
            if (hot || today)
                dl->AddRectFilled(a, b, ImGui::GetColorU32(today ? ui::WithAlpha(p.accent, 0.25f) : p.border),
                                  em * 0.2f);
            const std::string number = std::to_string(day);
            const float scale = 0.8f;
            const ImVec2 ts = ImGui::CalcTextSize(number.c_str());
            dl->AddText(ImGui::GetFont(), em * scale, ImVec2(a.x + (cell - 2 - ts.x * scale) * 0.5f, a.y + em * 0.12f),
                        ImGui::GetColorU32(items.empty() ? p.textMuted : p.text), number.c_str());
            if (!items.empty())
                dl->AddCircleFilled(ImVec2(a.x + (cell - 2) * 0.5f, b.y - em * 0.18f), em * 0.12f,
                                    ImGui::GetColorU32(kindLook(items.front().kind).color));
            if (hot) {
                std::string tip = dayTitle(s, {s.yearView, m, day, 0});
                for (const auto& item : items) tip += std::string("\n") + kindLook(item.kind).icon + "  " + item.text;
                ui::ShowTooltip(tip.c_str());
                if (clicked) showDay(s, {s.yearView, m, day, 0});
            }
        }
        ImGui::PopID();
        ImGui::EndGroup();
        if ((m + 1) % perRow == 0) ImGui::Spacing();
    }
    ImGui::EndChild();
}

// Coming up (the next year) and what happened (sessions and one-off events before today), with filters by kind.
void drawAgendaTab(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    const char* const labels[] = {"World and holidays", "Campaign", "Deadlines", "Sessions"};
    for (int k = 0; k < 4; ++k) {
        const KindLook look = kindLook(static_cast<dnd::AgendaKind>(k));
        const std::string label = std::string(look.icon) + "  " + labels[k];
        if (k) ui::FlowSameLine(ui::CheckboxWidth(label.c_str()));
        ImGui::Checkbox(label.c_str(), &s.agendaKinds[k]);
    }
    ImGui::BeginChild("##agenda");
    const dnd::GameTime today{s.now.year, s.now.month, s.now.day, 0};
    auto row = [&](const dnd::AgendaItem& item, int index) {
        const KindLook look = kindLook(item.kind);
        ImGui::PushID(index);
        const std::string date = dnd::formatDaySpan(item.day, item.last, s.calendar, true);
        if (ui::FitSelectable(date, false, 0, ImVec2(ImGui::GetFontSize() * 11, 0))) showDay(s, item.day);
        ui::Tooltip("Show this day in the month");
        ImGui::SameLine();
        ImGui::TextColored(look.color, "%s", look.icon);
        ui::Tooltip(look.name);
        ImGui::SameLine();
        if (item.path.empty()) {
            ui::FitText(item.text);
        } else {
            if (ui::FitSelectable(item.text)) OpenNoteInBrowser(ctx, item.path);
            ui::Tooltip("Open the session note");
        }
        ImGui::PopID();
    };
    // Coming up: from today through the same day next year.
    ui::SectionLabel("Coming up");
    const auto ahead =
        dnd::agendaBetween(s.events, s.schedule, s.deadlines, s.played, today,
                           dnd::previousDay({today.year + 1, today.month, today.day, 0}, s.calendar), s.calendar);
    int shown = 0;
    for (std::size_t i = 0; i < ahead.size(); ++i)
        if (s.agendaKinds[static_cast<int>(ahead[i].kind)]) row(ahead[i], static_cast<int>(i)), ++shown;
    if (shown == 0) ImGui::TextColored(p.textMuted, "Nothing in the next year.");
    // Happened: one-off events and sessions, newest first, back to the oldest one (at most 20 years).
    ImGui::Spacing();
    ui::SectionLabel("Happened");
    int oldest = today.year;
    for (const auto* list : {&s.events, &s.schedule, &s.deadlines})
        for (const auto& e : *list)
            if (e.year > 0) oldest = std::min(oldest, e.year);
    for (const auto& pl : s.played) oldest = std::min(oldest, pl.start.year);
    oldest = std::max({1, oldest, today.year - 20});
    auto past = dnd::agendaBetween(s.events, s.schedule, s.deadlines, s.played, {oldest, 0, 1, 0},
                                   dnd::previousDay(today, s.calendar), s.calendar);
    shown = 0;
    if (!sameDay(today, {1, 0, 1, 0}))
        for (std::size_t i = past.size(); i-- > 0;)
            if (!past[i].yearly && s.agendaKinds[static_cast<int>(past[i].kind)])
                row(past[i], 100000 + static_cast<int>(i)), ++shown;
    if (shown == 0)
        ui::WrapText(p.textMuted, "Nothing yet. Sessions show here once the session timer's \"Write to session note\" "
                                  "has put their in-game dates on them; one-off events once their day has passed.");
    ImGui::EndChild();
}

} // namespace

void DrawCalendarTab(ToolContext& ctx, WorldPageState& s) {
    const Palette& p = palette();
    loadCalendar(s);
    loadDate(s);
    if (!s.calendar.valid()) {
        ui::EmptyState(ICON_FA_CALENDAR_DAYS,
                       "No calendar note found. Add a note called \"Calendar\" with \"## Months\" "
                       "(a numbered list) to your vault.");
        ImGui::Spacing();
        DrawWorldTimeline(ctx);
        return;
    }
    loadSchedule(s);
    loadPlayed(s);
    if (s.gridMonth < 0 || s.gridMonth >= static_cast<int>(s.calendar.months.size())) {
        s.gridYear = s.now.year;
        s.gridMonth = s.now.month;
    }
    // The date and the clock buttons.
    ImGui::BeginGroup();
    DrawDateControls(s);
    ImGui::EndGroup();
    ImGui::SameLine(0, ImGui::GetFontSize() * 2);
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.3f));
    DrawAdvanceButtons(ctx, s);
    ImGui::EndGroup();
    (void)p;
    ImGui::Spacing();
    static const char* const kSubs[] = {"Month", "Year", "Agenda", "Timeline"};
    static const char* const kIcons[] = {ICON_FA_CALENDAR_DAYS, ICON_FA_CALENDAR, ICON_FA_LIST, ICON_FA_TIMELINE};
    static const char* const kIds[] = {"month", "year", "agenda", "timeline"};
    if (const char* sub = std::getenv("DND_CALENDAR_SUB"); sub && s.calendarSub < 0) { // screenshots
        static bool once = true;
        if (once) s.calendarSub = std::atoi(sub), once = false;
    }
    if (ImGui::BeginTabBar("##calendar_tabs")) {
        const bool iconsOnly = !ui::TabNamesFit({ICON_FA_CALENDAR_DAYS "  Month", ICON_FA_CALENDAR "  Year",
                                                 ICON_FA_LIST "  Agenda", ICON_FA_TIMELINE "  Timeline"});
        const int want = s.calendarSub;
        s.calendarSub = -1;
        for (int i = 0; i < 4; ++i) {
            if (!ui::TabItem(kIcons[i], kSubs[i], kIds[i], iconsOnly, want == i ? ImGuiTabItemFlags_SetSelected : 0))
                continue;
            if (i == 0) drawMonthTab(ctx, s);
            if (i == 1) drawYearTab(s);
            if (i == 2) drawAgendaTab(ctx, s);
            if (i == 3) DrawWorldTimeline(ctx); // the world's history (#435), moved here (#449)
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    DrawEventEditor(s);
    DrawCalendarEditor(s);
}

} // namespace MyApp::wp
