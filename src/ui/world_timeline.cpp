// The world timeline (#399), from the world's Timeline note: an overview strip across the top (eras as coloured
// spans, a marker per date; click one to jump there) and a vertical rail below (era bands, a dot per date, its
// entries as cards, a party's with a coloured tag). "Tidy the note" rewrites the note in the tidy shape after a
// preview. Its own tab on the World page (#435), with a list of eras and dates beside the rail; the Campaign page
// keeps the strip, whose dates open the tab there.
#include "core/storage.h"
#include "core/text.h"
#include "core/timeline.h"
#include "ui/campaign_store.h"
#include "ui/markdown_view.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

namespace {

struct TimelineViewState {
    int generation = -1;
    std::string path;
    std::string text;
    dnd::WorldTimeline timeline;
    bool strip = true;          // the overview strip shows
    std::vector<float> dateY;   // each date's y in the rail (last frame), in order
    int jumpTo = -1;            // a date to scroll the rail to
    int atTop = -1;             // the date at the top of the rail (last frame), for the side list
    bool openRequested = false; // the World page should show Calendar > Timeline (from the Campaign strip)
    dnd::TimelineFilter filter; // what the tab shows (#436)
    std::string goTo;           // the "Go to date" field
    int jumpToday = 0;          // frames left to keep the rail on the Today marker (#437; the layout may still grow)
    float todayY = -1;          // the marker's y in the rail (last frame)
    // Editing (#438): the rail shows controls; one popup at a time.
    bool editing = false;
    enum class Edit { None, AddEntry, EditEntry, AddDate, RenameDate, DeleteDate, AddEra } edit = Edit::None;
    bool editOpen = false; // open the popup next frame
    int editLine = -1;     // the date's or entry's line in the note
    int editEra = 0;       // AddDate: which era
    int editDate = -1;     // EditEntry: the date it goes under (its line)
    std::string editText, editParty, editDetails, editLabel;
    int editCount = 0;          // DeleteDate: its entries
    bool confirmDelete = false; // EditEntry: Delete clicked once
    bool tidyOpen = false;
    std::string tidyText;
};
TimelineViewState& tv() {
    static TimelineViewState s;
    return s;
}

void load(TimelineViewState& s) {
    if (!vaultStore().ready()) return;
    const dnd::VaultIndex& vault = vaultStore().index();
    if (s.generation == WorldViewGeneration()) return;
    s.generation = WorldViewGeneration();
    s.path = WorldTimelinePath();
    const auto text = s.path.empty() ? std::nullopt : vault.text(s.path);
    s.text = text ? *text : "";
    s.timeline = dnd::parseTimeline(s.text, WorldCalendar());
}

// A steady colour per party name.
ImVec4 partyColor(const std::string& party) {
    const float hue =
        std::fmod(static_cast<float>(std::hash<std::string>{}(party) % 1000) / 1000.0f * 0.618034f * 7.0f, 1.0f);
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB(hue, 0.5f, 0.85f, r, g, b);
    return ImVec4(r, g, b, 1.0f);
}
ImVec4 eraColor(std::size_t i) {
    float r, g, b;
    ImGui::ColorConvertHSVtoRGB(std::fmod(0.58f + static_cast<float>(i) * 0.17f, 1.0f), 0.35f, 0.7f, r, g, b);
    return ImVec4(r, g, b, 1.0f);
}

// The strip's short label: "380y ago", "Y48 PC", "14 Arc 357".
std::string shortDate(const dnd::TimelineDate& d, const dnd::Calendar& c) {
    using K = dnd::TimelineDate::Kind;
    const auto month = [&]() {
        const std::string m = d.month >= 0 && d.month < static_cast<int>(c.months.size())
                                  ? c.months[static_cast<std::size_t>(d.month)].name
                                  : "";
        return m.substr(0, std::min<std::size_t>(3, m.size()));
    };
    switch (d.kind) {
    case K::LongAgo: return "Long ago";
    case K::YearsAgo: return std::to_string(d.yearsAgo) + "y ago";
    case K::Year: return "Year " + std::to_string(d.year);
    case K::Month: return month() + (d.year ? " " + std::to_string(d.year) : "");
    case K::Day: return std::to_string(d.day) + " " + month() + (d.year ? " " + std::to_string(d.year) : "");
    case K::Undated: break;
    }
    return dnd::trim(d.label).empty() ? "..." : d.label;
}

// Writes the note's new text (#438), and reads it back at once so the next edit's lines are right.
// `undoable`: a delete, whose toast offers Undo (#455).
bool commitTimeline(TimelineViewState& s, const std::string& text, const std::string& done, bool undoable = false) {
    if (text == s.text) {
        Toast("Nothing changed in the Timeline note", ToastKind::Warning);
        return false;
    }
    std::optional<UndoableDelete> undo;
    if (undoable) undo.emplace(done);
    std::string error;
    if (!dnd::writeFileAtomic(vaultStore().index().absolutePath(s.path), text, &error)) {
        Toast("Couldn't write " + s.path + ": " + error, ToastKind::Error);
        return false;
    }
    s.text = text;
    s.timeline = dnd::parseTimeline(s.text, WorldCalendar());
    vaultStore().refreshSoon();
    if (!undoable) Toast(done, ToastKind::Success);
    return true;
}
void openEdit(TimelineViewState& s, TimelineViewState::Edit kind, int line) {
    s.edit = kind;
    s.editOpen = true;
    s.editLine = line;
    s.confirmDelete = false;
}

// Today in the World calendar, as a timeline date.
dnd::TimelineDate todayDate() {
    const dnd::GameTime now = CampaignGameTime();
    dnd::TimelineDate today;
    today.kind = dnd::TimelineDate::Kind::Day;
    today.year = now.year;
    today.month = now.month;
    today.day = now.day;
    return today;
}
std::string todayLabel(const dnd::Calendar& cal) { return "Today, " + dnd::formatTimelineDate(todayDate(), cal); }

// Where today falls (#437): the index of the first date after it, over every era's dates in order (the note's order
// is the timeline's); the number of dates when it's after them all; -1 without a calendar.
int todaySlot(const dnd::WorldTimeline& tl, const dnd::Calendar& cal) {
    if (!cal.valid()) return -1;
    const int year = CampaignGameTime().year;
    const auto key = dnd::timelineDateKey(todayDate(), year);
    int index = 0;
    for (const auto& era : tl.eras)
        for (const auto& d : era.dates) {
            if (const auto k = dnd::timelineDateKey(d, year); k && *k > *key) return index;
            ++index;
        }
    return index;
}

// An entry's text: [[links]] open the note on the Notes page (#437); plain text otherwise.
void entryText(ToolContext& ctx, const std::string& text, const ImVec4* color) {
    if (text.find("[[") == std::string::npos) {
        if (color)
            ImGui::TextColored(*color, "%s", text.c_str());
        else
            ImGui::TextUnformatted(text.c_str());
        return;
    }
    MarkdownContext md;
    md.vault = &vaultStore().index();
    md.openNote = [&ctx](const std::string& path) { OpenNoteInBrowser(ctx, path); };
    if (color) ImGui::PushStyleColor(ImGuiCol_Text, *color);
    RenderMarkdown(text, md);
    if (color) ImGui::PopStyleColor();
}

void drawStrip(TimelineViewState& s, const dnd::WorldTimeline& tl, const dnd::Calendar& cal) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    int count = 0;
    for (const auto& e : tl.eras) count += static_cast<int>(e.dates.size());
    if (count == 0) return;
    // Fits the width: markers spread evenly; a label wherever there's room for one (hover shows every date).
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x, height = em * 3.6f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), ImGui::GetColorU32(p.surfaceRaised),
                      em * 0.3f);
    const float left = origin.x + em * 0.6f, right = origin.x + width - em * 0.6f;
    const float step = count > 1 ? (right - left) / static_cast<float>(count - 1) : 0.0f;
    const float lineY = origin.y + em * 1.9f;
    dl->AddLine(ImVec2(left, lineY), ImVec2(right, lineY), ImGui::GetColorU32(p.border), 2.0f);
    const float labelWidth = em * 4.6f;
    const int every = step > 0 ? std::max(1, static_cast<int>(std::ceil(labelWidth / step))) : 1;
    int index = 0, hover = -1;
    float labelsEnd = origin.x - em; // where the last label drawn ends: the next must start after it
    std::string hoverText;
    for (std::size_t e = 0; e < tl.eras.size(); ++e) {
        const auto& era = tl.eras[e];
        if (era.dates.empty()) continue;
        const float x0 = left + step * static_cast<float>(index) - (index ? step * 0.5f : em * 0.4f);
        const float x1 = std::min(right + em * 0.4f,
                                  left + step * static_cast<float>(index + static_cast<int>(era.dates.size()) - 1) +
                                      (index + static_cast<int>(era.dates.size()) < count ? step * 0.5f : em * 0.4f));
        const ImVec4 c = eraColor(e);
        dl->AddRectFilled(ImVec2(x0 + 1, origin.y + em * 0.25f), ImVec2(x1 - 1, origin.y + em * 1.25f),
                          ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, 0.35f)), em * 0.25f);
        ui::DrawFittedText(dl, ImVec2(x0 + em * 0.3f, origin.y + em * 0.27f), x1 - em * 0.3f,
                           ImGui::GetColorU32(p.text), era.title.empty() ? "History" : era.title.c_str());
        for (std::size_t d = 0; d < era.dates.size(); ++d, ++index) {
            const float x = left + step * static_cast<float>(index);
            const ImVec2 m = ImGui::GetIO().MousePos;
            const bool hot = ImGui::IsWindowHovered() && std::fabs(m.x - x) <= std::max(step * 0.5f, em * 0.3f) &&
                             m.y >= origin.y && m.y <= origin.y + height;
            if (hot) hover = index, hoverText = dnd::formatTimelineDate(era.dates[d], cal);
            dl->AddCircleFilled(ImVec2(x, lineY), hot ? em * 0.36f : em * 0.26f,
                                ImGui::GetColorU32(hot ? p.accent : c));
            const std::string label = shortDate(era.dates[d], cal);
            const float lw = std::min(labelWidth, ImGui::CalcTextSize(label.c_str()).x);
            const float lx = std::clamp(x - lw * 0.5f, origin.x + em * 0.2f, origin.x + width - em * 0.2f - lw);
            if (index % every == 0 && lx >= labelsEnd + em * 0.5f) {
                ui::DrawFittedText(dl, ImVec2(lx, lineY + em * 0.45f), lx + lw + 1.0f,
                                   ImGui::GetColorU32(hot ? p.text : p.textMuted), label.c_str());
                labelsEnd = lx + lw;
            }
        }
    }
    // Today (#437): a line between the dates before and after it.
    if (const int slot = todaySlot(tl, cal); slot >= 0) {
        const float x = std::clamp(left + step * (static_cast<float>(slot) - 0.5f), left, right);
        dl->AddLine(ImVec2(x, origin.y + em * 1.35f), ImVec2(x, origin.y + height - em * 0.2f),
                    ImGui::GetColorU32(p.accent), 2.0f);
    }
    ImGui::InvisibleButton("##strip", ImVec2(width, height));
    if (hover >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ui::ShowTooltip((hoverText + "\nClick to go there").c_str());
        if (ImGui::IsItemClicked()) s.jumpTo = hover;
    }
}

void drawRail(ToolContext& ctx, TimelineViewState& s, const dnd::WorldTimeline& tl, const dnd::Calendar& cal,
              float height) {
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    ImGui::BeginChild("##rail", ImVec2(0, height), ImGuiChildFlags_Borders);
    if (s.jumpTo >= 0 && s.jumpTo < static_cast<int>(s.dateY.size())) {
        ImGui::SetScrollY(s.dateY[static_cast<std::size_t>(s.jumpTo)]);
        s.jumpTo = -1;
    }
    if (s.jumpToday > 0 && s.todayY >= 0) {
        ImGui::SetScrollY(std::max(0.0f, s.todayY - ImGui::GetFontSize() * 2));
        --s.jumpToday;
    }
    s.atTop = -1;
    for (std::size_t i = 0; i < s.dateY.size(); ++i)
        if (s.dateY[i] <= ImGui::GetScrollY() + ImGui::GetFontSize()) s.atTop = static_cast<int>(i);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->ChannelsSplit(2); // 0: rail, bands and card backgrounds; 1: text
    dl->ChannelsSetCurrent(1);
    const float railX = ImGui::GetCursorScreenPos().x + em * 0.6f;
    const int today = todaySlot(tl, cal);
    int dateIndex = 0;
    // The Today marker (#437): an accent line across the rail with the date on it.
    const auto drawToday = [&]() {
        s.todayY = ImGui::GetCursorPosY();
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const float y = a.y + ImGui::GetTextLineHeight() * 0.5f;
        dl->ChannelsSetCurrent(0);
        dl->AddLine(ImVec2(a.x, y), ImVec2(a.x + w, y), ImGui::GetColorU32(p.accent), 1.5f);
        const std::string label = todayLabel(cal);
        const ImVec2 size = ImGui::CalcTextSize(label.c_str());
        const float lx = a.x + em * 1.6f;
        dl->AddRectFilled(ImVec2(lx - em * 0.3f, a.y - 1), ImVec2(lx + size.x + em * 0.3f, a.y + size.y + 1),
                          ImGui::GetColorU32(p.surface), em * 0.25f);
        dl->ChannelsSetCurrent(1);
        dl->AddText(ImVec2(lx, a.y), ImGui::GetColorU32(p.accent), label.c_str());
        ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeight()));
        ImGui::Spacing();
    };
    s.todayY = -1;
    const float indent = em * 1.6f;
    std::vector<float> dots;
    s.dateY.clear();
    for (std::size_t e = 0; e < tl.eras.size(); ++e) {
        const auto& era = tl.eras[e];
        if (era.dates.empty()) continue; // filtered out (or a heading with nothing under it)
        if (!era.title.empty()) {        // the era's band
            ImGui::Spacing();
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            ImGui::Dummy(ImVec2(w, em * 1.7f));
            const ImVec4 c = eraColor(e);
            dl->ChannelsSetCurrent(0);
            dl->AddRectFilled(a, ImVec2(a.x + w, a.y + em * 1.7f), ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, 0.28f)),
                              em * 0.3f);
            dl->ChannelsSetCurrent(1);
            ui::DrawFittedText(dl, ImVec2(a.x + em * 0.6f, a.y + em * 0.3f), a.x + w - em * 0.6f,
                               ImGui::GetColorU32(p.text), era.title.c_str());
            ImGui::Spacing();
        }
        for (const auto& d : era.dates) {
            if (dateIndex++ == today) drawToday();
            s.dateY.push_back(ImGui::GetCursorPosY());
            const bool dated = d.kind != dnd::TimelineDate::Kind::Undated || !dnd::trim(d.label).empty();
            if (dated) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                dots.push_back(at.y + ImGui::GetTextLineHeight() * 0.5f);
                ImGui::SetCursorScreenPos(ImVec2(at.x + indent, at.y));
                const std::string label = dnd::formatTimelineDate(d, cal);
                if (s.editing && d.line >= 0) { // + entry, rename, delete beside the date
                    ImGui::PushID(d.line);
                    const float tools = (ImGui::CalcTextSize(ICON_FA_TRASH).x + ImGui::GetStyle().FramePadding.x * 2 +
                                         ImGui::GetStyle().ItemSpacing.x) *
                                        3;
                    ui::FitTextColored(p.accent, label, std::max(em * 4, ImGui::GetContentRegionAvail().x - tools));
                    ImGui::SameLine();
                    if (ui::SmallIconButton(ICON_FA_PLUS, "##add_entry")) {
                        openEdit(s, TimelineViewState::Edit::AddEntry, d.line);
                        s.editText.clear();
                        s.editDetails.clear();
                        s.editParty = s.filter.party;
                        s.editLabel = label;
                    }
                    ui::Tooltip("Add an entry on this date");
                    ImGui::SameLine();
                    if (ui::SmallIconButton(ICON_FA_PEN, "##rename_date")) {
                        openEdit(s, TimelineViewState::Edit::RenameDate, d.line);
                        s.editLabel = d.label.empty() ? label : d.label;
                    }
                    ui::Tooltip("Change this date");
                    ImGui::SameLine();
                    if (ui::SmallIconButton(ICON_FA_TRASH, "##delete_date")) {
                        openEdit(s, TimelineViewState::Edit::DeleteDate, d.line);
                        s.editLabel = label;
                        s.editCount = 0;
                        if (const auto* full = [&]() -> const dnd::TimelineDate* {
                                for (const auto& fe : s.timeline.eras)
                                    for (const auto& fd : fe.dates)
                                        if (fd.line == d.line) return &fd;
                                return nullptr;
                            }())
                            s.editCount = static_cast<int>(full->entries.size());
                    }
                    ui::Tooltip("Delete this date and everything under it");
                    ImGui::PopID();
                } else {
                    ui::FitTextColored(p.accent, label);
                }
            }
            for (const auto& entry : d.entries) {
                // A card per entry; a party's carries its coloured edge and name.
                ImGui::Indent(indent);
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const float w = ImGui::GetContentRegionAvail().x;
                const float pad = em * 0.5f;
                ImGui::BeginGroup();
                ImGui::Dummy(ImVec2(0, em * 0.1f));
                ImGui::Indent(pad);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - pad * 2);
                if (!entry.party.empty()) ImGui::TextColored(partyColor(entry.party), "%s", entry.party.c_str());
                entryText(ctx, entry.text, nullptr);
                for (const auto& det : entry.details) {
                    entryText(ctx, "\xe2\x80\xa2 " + dnd::trim(det), &p.textMuted);
                }
                ImGui::PopTextWrapPos();
                ImGui::Unindent(pad);
                ImGui::Dummy(ImVec2(w, em * 0.1f));
                ImGui::EndGroup();
                ImGui::Unindent(indent);
                const float bottom = ImGui::GetItemRectMax().y;
                const bool hovered = s.editing && entry.line >= 0 && ImGui::IsItemHovered();
                if (hovered) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    ui::ShowTooltip("Click to edit, move or delete");
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        openEdit(s, TimelineViewState::Edit::EditEntry, entry.line);
                        s.editText = entry.text;
                        s.editParty = entry.party;
                        s.editDetails.clear();
                        for (const auto& det : entry.details) s.editDetails += det + "\n";
                        s.editDate = d.line;
                    }
                }
                dl->ChannelsSetCurrent(0);
                dl->AddRectFilled(a, ImVec2(a.x + w, bottom), ImGui::GetColorU32(p.surfaceHover), em * 0.3f);
                if (hovered) dl->AddRect(a, ImVec2(a.x + w, bottom), ImGui::GetColorU32(p.accent), em * 0.3f, 0, 1.5f);
                if (!entry.party.empty())
                    dl->AddRectFilled(a, ImVec2(a.x + em * 0.2f, bottom), ImGui::GetColorU32(partyColor(entry.party)),
                                      em * 0.1f);
                dl->ChannelsSetCurrent(1);
            }
            ImGui::Spacing();
        }
    }
    if (today >= 0 && today >= dateIndex) drawToday(); // after every date
    // The rail through the dots.
    dl->ChannelsSetCurrent(0);
    if (dots.size() > 1)
        dl->AddLine(ImVec2(railX, dots.front()), ImVec2(railX, dots.back()), ImGui::GetColorU32(p.border), 2.0f);
    for (float y : dots) dl->AddCircleFilled(ImVec2(railX, y), em * 0.3f, ImGui::GetColorU32(p.accent));
    dl->ChannelsMerge();
    ImGui::EndChild();
}

// Beside the rail on wide windows: every era and its dates, the one at the top of the rail marked; click to jump.
void drawSideList(TimelineViewState& s, const dnd::WorldTimeline& tl, const dnd::Calendar& cal, float width,
                  float height) {
    const Palette& p = palette();
    ImGui::BeginChild("##timeline_list", ImVec2(width, height), ImGuiChildFlags_Borders);
    int index = 0;
    for (std::size_t e = 0; e < tl.eras.size(); ++e) {
        const auto& era = tl.eras[e];
        if (era.dates.empty()) continue;
        ImGui::PushID(static_cast<int>(e));
        ui::FitTextColored(eraColor(e), era.title.empty() ? "History" : era.title);
        for (std::size_t d = 0; d < era.dates.size(); ++d, ++index) {
            ImGui::PushID(static_cast<int>(d));
            ImGui::Indent(ImGui::GetFontSize() * 0.6f);
            if (ui::FitSelectable(dnd::formatTimelineDate(era.dates[d], cal), index == s.atTop)) s.jumpTo = index;
            ImGui::Unindent(ImGui::GetFontSize() * 0.6f);
            ImGui::PopID();
        }
        ImGui::Spacing();
        ImGui::PopID();
    }
    (void)p;
    ImGui::EndChild();
}

// The toolbar: open the note, tidy it (with the strip toggle when `stripToggle`).
void drawToolbar(ToolContext& ctx, TimelineViewState& s, const dnd::Calendar& cal, bool stripToggle) {
    if (stripToggle) {
        ImGui::Checkbox("Overview strip", &s.strip);
        ui::Tooltip("Eras and dates across the top; click a date to jump to it");
        ImGui::SameLine();
    }
    ui::BeginRightAligned("timeline_tools");
    if (!stripToggle) {
        // (the Campaign page's strip has no editing)
    } else if (s.editing) {
        if (ui::Button(ICON_FA_PLUS "  Date")) {
            openEdit(s, TimelineViewState::Edit::AddDate, -1);
            s.editLabel.clear();
            s.editEra = std::max(0, static_cast<int>(s.timeline.eras.size()) - 1);
        }
        ui::Tooltip("Add a date to an era");
        ImGui::SameLine();
        if (ui::Button(ICON_FA_PLUS "  Era")) {
            openEdit(s, TimelineViewState::Edit::AddEra, -1);
            s.editLabel.clear();
        }
        ui::Tooltip("Add an era heading at the end of the note");
        ImGui::SameLine();
        if (ui::Button(ICON_FA_CHECK "  Done")) s.editing = false;
        ui::Tooltip("Stop editing");
        ImGui::SameLine();
    } else {
        if (ui::Button(ICON_FA_PEN "  Edit")) s.editing = true;
        ui::Tooltip("Add, change, move and delete dates and entries (written to the Timeline note)");
        ImGui::SameLine();
    }
    if (ui::SmallIconButton(ICON_FA_UP_RIGHT_FROM_SQUARE, "##open_timeline")) OpenNoteInBrowser(ctx, s.path);
    ui::Tooltip("Open the Timeline note");
    ImGui::SameLine();
    const std::string tidy = dnd::timelineTidyText(s.timeline, cal);
    ImGui::BeginDisabled(tidy == s.text || s.timeline.empty());
    if (ui::SmallIconButton(ICON_FA_BROOM, "##tidy")) {
        s.tidyText = tidy;
        s.tidyOpen = true;
    }
    ImGui::EndDisabled();
    ui::Tooltip(tidy == s.text
                    ? "The note is already tidy"
                    : "Tidy the note: \"## Era\", \"### 14 Arcanus 357 PC\" headings and bullets (you see it "
                      "first)");
    ui::EndRightAligned();
}

// The filter bar (#436): party, era, search, and "Go to date" (the closest date in what's shown).
void drawFilters(TimelineViewState& s, const dnd::WorldTimeline& shown, const dnd::Calendar& cal) {
    const float em = ImGui::GetFontSize();
    dnd::TimelineFilter& f = s.filter;
    const std::vector<std::string> parties = dnd::timelineParties(s.timeline);
    const std::string partyLabel = f.worldOnly ? "World events only" : f.party.empty() ? "Everyone" : f.party;
    ImGui::SetNextItemWidth(em * 11);
    if (ImGui::BeginCombo("##tl_party", partyLabel.c_str())) {
        if (ui::Selectable("Everyone", f.party.empty() && !f.worldOnly)) f.party.clear(), f.worldOnly = false;
        if (ui::Selectable("World events only", f.worldOnly)) f.party.clear(), f.worldOnly = true;
        for (const auto& party : parties)
            if (ui::FitSelectable(party, f.party == party)) f.party = party, f.worldOnly = false;
        ImGui::EndCombo();
    }
    ui::Tooltip("A party's entries, with the world's events (the ones with no party)");
    ui::FlowSameLine(em * 11);
    const bool eraValid = f.era >= 0 && f.era < static_cast<int>(s.timeline.eras.size());
    if (!eraValid) f.era = -1;
    const std::string eraTitle = eraValid ? s.timeline.eras[static_cast<std::size_t>(f.era)].title : "";
    ImGui::SetNextItemWidth(em * 11);
    if (ImGui::BeginCombo("##tl_era", eraValid ? (eraTitle.empty() ? "History" : eraTitle.c_str()) : "All eras")) {
        if (ui::Selectable("All eras", f.era < 0)) f.era = -1;
        for (std::size_t e = 0; e < s.timeline.eras.size(); ++e) {
            ImGui::PushID(static_cast<int>(e));
            const std::string& t = s.timeline.eras[e].title;
            if (ui::FitSelectable(t.empty() ? "History" : t, f.era == static_cast<int>(e))) f.era = static_cast<int>(e);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ui::FlowSameLine(em * 12);
    ImGui::SetNextItemWidth(em * 12);
    ImGui::InputTextWithHint("##tl_search", ICON_FA_MAGNIFYING_GLASS "  Search", &f.query);
    ui::Tooltip("Entries (and dates) containing this text");
    ui::FlowSameLine(em * 12);
    ImGui::SetNextItemWidth(em * 12);
    const bool go = ImGui::InputTextWithHint("##tl_goto", ICON_FA_LOCATION_CROSSHAIRS "  Go to date", &s.goTo,
                                             ImGuiInputTextFlags_EnterReturnsTrue);
    ui::Tooltip("A date like \"16 Arcanus 357\", \"Year 48\" or \"400 years ago\", then Enter: the closest date shown");
    if (go) {
        const int index = dnd::nearestTimelineDate(shown, dnd::parseTimelineDate(s.goTo, cal), CampaignGameTime().year);
        if (index >= 0)
            s.jumpTo = index;
        else
            Toast("\"" + s.goTo + "\" isn't a date the timeline can place", ToastKind::Warning);
    }
    if (cal.valid()) {
        ui::FlowSameLine(em * 6);
        if (ui::Button(ICON_FA_CALENDAR_DAY "  Today")) s.jumpToday = 10;
        ui::Tooltip((todayLabel(cal) + ": where it falls in the timeline").c_str());
    }
    if (f.active()) {
        ui::FlowSameLine(em * 6);
        if (ui::Button(ICON_FA_XMARK "  Clear")) f = {};
    }
}

void drawTidyPopup(TimelineViewState& s);
void drawEditPopup(TimelineViewState& s, const dnd::Calendar& cal);

// Before anything is drawn: connected, a Timeline note. False (with a hint shown) when there's nothing to draw.
bool ready(TimelineViewState& s) {
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::WrapText(p.textMuted, "Connect your vault to see the world's timeline.");
        return false;
    }
    load(s);
    if (s.path.empty()) {
        ui::WrapText(p.textMuted,
                     "The world timeline comes from a note called \"Timeline\" (next to the calendar note): "
                     "era headings, dates, and what happened as bullets under each date.");
        return false;
    }
    return true;
}

} // namespace

bool TakeWorldTimelineRequest() { return std::exchange(tv().openRequested, false); }
void RequestWorldTimeline(const std::string& search, bool today) {
    tv().openRequested = true;
    tv().jumpToday = today ? 10 : 0;
    tv().filter.query = search;
}

// The Campaign page's card: the strip only; a date (or "Open timeline") opens the World page's tab there.
void DrawCampaignTimelineStrip(ToolContext& ctx) {
    TimelineViewState& s = tv();
    if (!ready(s)) return;
    const Palette& p = palette();
    if (s.timeline.empty()) {
        ui::WrapText(p.textMuted, "The Timeline note has no dates yet.");
    } else {
        const int before = s.jumpTo;
        drawStrip(s, s.timeline, WorldCalendar());
        if (s.jumpTo != before && s.jumpTo >= 0) { // a date clicked: show it in the World tab, unfiltered
            s.filter = {};
            s.openRequested = true;
            ctx.navigate("world");
        }
    }
    if (ui::Button(ICON_FA_TIMELINE "  Open timeline")) {
        s.filter = {};
        s.openRequested = true;
        ctx.navigate("world");
    }
    ui::Tooltip("The whole timeline, on the World page");
}

void DrawWorldTimeline(ToolContext& ctx) {
    TimelineViewState& s = tv();
    const Palette& p = palette();
    if (!ready(s)) return;
    const dnd::Calendar& cal = WorldCalendar();
    // Screenshots (#438): DND_TIMELINE_EDIT=1 starts in edit mode; "entry" / "date" also opens an editor.
    static bool envChecked = false;
    if (!envChecked && !s.timeline.empty()) {
        envChecked = true;
        if (const char* e = std::getenv("DND_TIMELINE_EDIT")) {
            s.editing = true;
            const std::string what = e;
            for (const auto& era : s.timeline.eras)
                for (const auto& d : era.dates)
                    for (const auto& en : d.entries)
                        if (what == "entry" && s.edit == TimelineViewState::Edit::None && !en.party.empty()) {
                            openEdit(s, TimelineViewState::Edit::EditEntry, en.line);
                            s.editText = en.text;
                            s.editParty = en.party;
                            for (const auto& det : en.details) s.editDetails += det + "\n";
                            s.editDate = d.line;
                        }
            if (what == "date") {
                openEdit(s, TimelineViewState::Edit::AddDate, -1);
                s.editLabel = "16th of Kholm";
                s.editEra = static_cast<int>(s.timeline.eras.size()) - 1;
            }
        }
    }
    drawToolbar(ctx, s, cal, true);
    if (s.timeline.empty()) {
        ui::WrapText(p.textMuted, "The Timeline note has no dates yet. Click Edit, then + Date, or write one per line "
                                  "or bullet in the note, like \"14th of Arcanus YEAR 357 PC\", with what happened as "
                                  "bullets under it.");
    } else {
        const dnd::WorldTimeline shown = dnd::filterTimeline(s.timeline, s.filter, cal);
        drawFilters(s, shown, cal);
        if (s.filter.active() && shown.empty())
            ui::WrapText(p.textMuted, "Nothing in the timeline matches. Clear the filters to see everything.");
        if (s.strip) drawStrip(s, shown, cal);
        // The rail takes the tab's full height; on wide windows the list of eras and dates sits beside it.
        const float em = ImGui::GetFontSize();
        const float height = std::max(em * 14, ImGui::GetContentRegionAvail().y);
        const float listWidth = em * 15;
        if (ImGui::GetContentRegionAvail().x > em * 48) {
            drawSideList(s, shown, cal, listWidth, height);
            ImGui::SameLine();
        }
        drawRail(ctx, s, shown, cal, height);
    }
    drawTidyPopup(s);
    drawEditPopup(s, cal);
}

namespace {
// The parties to pick from: the timeline's, plus the campaign's own.
void partyField(TimelineViewState& s) {
    const float em = ImGui::GetFontSize();
    ImGui::SetNextItemWidth(
        std::max(em * 8, ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##party", "World event (no party)", &s.editParty);
    ImGui::SameLine();
    if (ImGui::BeginCombo("##party_pick", nullptr, ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft)) {
        if (ui::Selectable("World event (no party)", s.editParty.empty())) s.editParty.clear();
        for (const auto& party : dnd::timelineParties(s.timeline))
            if (ui::FitSelectable(party, s.editParty == party)) s.editParty = party;
        ImGui::EndCombo();
    }
}
std::vector<std::string> detailLines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        std::size_t tabs = 0;
        while (tabs < l.size() && l[tabs] == '\t') ++tabs;
        l = std::string(tabs * 2, ' ') + l.substr(tabs);
        if (!dnd::trim(l).empty()) out.push_back(l);
    }
    return out;
}

void drawEditPopup(TimelineViewState& s, const dnd::Calendar& cal) {
    using Edit = TimelineViewState::Edit;
    const Palette& p = palette();
    const float em = ImGui::GetFontSize();
    static const char* kId = "Edit the timeline";
    if (s.editOpen) {
        ImGui::OpenPopup(kId);
        s.editOpen = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->WorkSize.x * 0.9f, em * 32), 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(kId, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    bool close = false;
    const auto label = [&](const char* text) { ui::FitTextColored(p.textMuted, text); };
    // Every date, to move an entry to.
    const auto dateCombo = [&]() {
        std::string current = "?";
        for (const auto& e : s.timeline.eras)
            for (const auto& d : e.dates)
                if (d.line == s.editDate) current = dnd::formatTimelineDate(d, cal);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##move_to", current.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (const auto& e : s.timeline.eras) {
                if (!e.title.empty()) ui::FitTextColored(p.textMuted, e.title);
                for (const auto& d : e.dates) {
                    if (d.line < 0) continue;
                    ImGui::PushID(d.line);
                    if (ui::FitSelectable(dnd::formatTimelineDate(d, cal), d.line == s.editDate)) s.editDate = d.line;
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }
    };
    const auto detailsField = [&]() {
        label("Details (one per line; a tab or two spaces at the start goes a level deeper)");
        ImGui::InputTextMultiline("##details", &s.editDetails, ImVec2(-FLT_MIN, em * 5),
                                  ImGuiInputTextFlags_AllowTabInput);
    };
    switch (s.edit) {
    case Edit::AddEntry:
    case Edit::EditEntry: {
        const bool adding = s.edit == Edit::AddEntry;
        ui::FitText(adding ? "New entry on " + s.editLabel : "Edit the entry");
        label("What happened");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputText("##text", &s.editText);
        label("Party");
        partyField(s);
        detailsField();
        if (!adding) {
            label("Date");
            dateCombo();
        }
        ImGui::Spacing();
        ImGui::BeginDisabled(dnd::trim(s.editText).empty());
        if (ui::PrimaryButton(adding ? "Add" : "Save")) {
            const auto details = detailLines(s.editDetails);
            std::string out;
            if (adding) {
                out = dnd::addEntryToDate(s.text, cal, s.editLine, dnd::trim(s.editParty), s.editText, details);
            } else {
                const dnd::TimelineEntry* old = nullptr;
                int oldDate = -1;
                for (const auto& e : s.timeline.eras)
                    for (const auto& d : e.dates)
                        for (const auto& en : d.entries)
                            if (en.line == s.editLine) old = &en, oldDate = d.line;
                const bool moved = old && (oldDate != s.editDate || dnd::trim(s.editParty) != old->party);
                out = moved ? dnd::moveTimelineEntry(s.text, cal, s.editLine, s.editDate, dnd::trim(s.editParty),
                                                     dnd::trim(s.editText), details)
                            : dnd::editTimelineEntry(s.text, cal, s.editLine, s.editText, details);
            }
            close = commitTimeline(s, out, adding ? "Added to the timeline" : "Saved the entry");
        }
        ImGui::EndDisabled();
        if (!adding) {
            ImGui::SameLine();
            if (!s.confirmDelete) {
                if (ui::Button(ICON_FA_TRASH "  Delete")) s.confirmDelete = true;
            } else if (ui::DangerButton("Delete it")) {
                close = commitTimeline(s, dnd::deleteTimelineEntry(s.text, cal, s.editLine), "Deleted the entry", true);
            }
        }
        break;
    }
    case Edit::AddDate:
    case Edit::RenameDate: {
        const bool adding = s.edit == Edit::AddDate;
        ui::FitText(adding ? "New date" : "Change the date");
        if (adding && s.timeline.eras.size() > 1) {
            label("Era");
            const auto eraName = [&](int i) {
                const std::string& t = s.timeline.eras[static_cast<std::size_t>(i)].title;
                return t.empty() ? std::string("(before the first era)") : t;
            };
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##era", eraName(s.editEra).c_str())) {
                for (int i = 0; i < static_cast<int>(s.timeline.eras.size()); ++i) {
                    ImGui::PushID(i);
                    if (ui::FitSelectable(eraName(i), i == s.editEra)) s.editEra = i;
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }
        label("Date");
        ImGui::SetNextItemWidth(std::max(em * 8, ImGui::GetContentRegionAvail().x - em * 6));
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##label", "14th of Arcanus YEAR 357 PC, 380 years ago, Year 48", &s.editLabel);
        ImGui::SameLine();
        if (cal.valid() && ui::Button(ICON_FA_CALENDAR_DAY "  Today")) s.editLabel = todayLabel(cal).substr(7);
        ui::Tooltip("Today's date in the World calendar");
        // The year (and its era) carry on from the dates before, as in the note.
        int carryYear = 0;
        std::string carryEra;
        for (std::size_t e = 0; e < s.timeline.eras.size(); ++e)
            for (const auto& d : s.timeline.eras[e].dates) {
                if (adding ? static_cast<int>(e) > s.editEra : d.line >= s.editLine) break;
                if (d.year) carryYear = d.year, carryEra = d.era;
            }
        const dnd::TimelineDate parsed = dnd::parseTimelineDate(s.editLabel, cal, carryYear, carryEra);
        if (!dnd::trim(s.editLabel).empty())
            ui::WrapText(p.textMuted, parsed.kind == dnd::TimelineDate::Kind::Undated
                                          ? "Not a date the timeline can place: it's kept as written (in a note "
                                            "of bullet dates it has to be a date)."
                                          : "Reads as " + dnd::formatTimelineDate(parsed, cal) + ".");
        ImGui::Spacing();
        ImGui::BeginDisabled(dnd::trim(s.editLabel).empty());
        if (ui::PrimaryButton(adding ? "Add" : "Save")) {
            const int year = CampaignGameTime().year;
            const std::string out = adding ? dnd::addTimelineDate(s.text, cal, s.editEra, s.editLabel, year)
                                           : dnd::renameTimelineDate(s.text, cal, s.editLine, s.editLabel);
            if (out == s.text)
                Toast("\"" + s.editLabel + "\" isn't a date the note can take", ToastKind::Warning);
            else
                close = commitTimeline(s, out, adding ? "Added the date" : "Changed the date");
        }
        ImGui::EndDisabled();
        break;
    }
    case Edit::DeleteDate:
        ui::WrapText(p.text, "Delete " + s.editLabel +
                                 (s.editCount == 0 ? "?"
                                                   : " and its " + std::to_string(s.editCount) +
                                                         (s.editCount == 1 ? " entry?" : " entries?")));
        ImGui::Spacing();
        if (ui::DangerButton("Delete")) {
            close = commitTimeline(s, dnd::deleteTimelineDate(s.text, cal, s.editLine), "Deleted " + s.editLabel, true);
        }
        break;
    case Edit::AddEra:
        ui::FitText("New era");
        label("Its heading, added at the end of the note");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##era_title", "The Age of Ash", &s.editLabel);
        ImGui::Spacing();
        ImGui::BeginDisabled(dnd::trim(s.editLabel).empty());
        if (ui::PrimaryButton("Add"))
            close = commitTimeline(s, dnd::addTimelineEra(s.text, s.editLabel), "Added the era");
        ImGui::EndDisabled();
        break;
    case Edit::None: close = true; break;
    }
    ImGui::SameLine();
    if (ui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) close = true;
    if (close) {
        s.edit = Edit::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void drawTidyPopup(TimelineViewState& s) {
    const Palette& p = palette();
    // Tidy: the rewritten note, to look over before it's written.
    if (s.tidyOpen) {
        ImGui::OpenPopup("Tidy the Timeline note");
        s.tidyOpen = false;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(vp->WorkSize.x * 0.8f, ImGui::GetFontSize() * 40),
                                    std::min(vp->WorkSize.y * 0.8f, ImGui::GetFontSize() * 34)),
                             ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Tidy the Timeline note", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        ui::WrapText(p.textMuted,
                     "The note will read like this: an \"##\" heading per era, a \"###\" heading per date, "
                     "a party's entries under its name. Only the dates' wording changes; every entry stays.");
        const float buttons = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
        ImGui::InputTextMultiline("##tidy_preview", &s.tidyText, ImVec2(-FLT_MIN, -buttons),
                                  ImGuiInputTextFlags_ReadOnly);
        if (ui::PrimaryButton("Write it to the note")) {
            std::string error;
            if (dnd::writeFileAtomic(vaultStore().index().absolutePath(s.path), s.tidyText, &error)) {
                vaultStore().refreshSoon();
                Toast("Tidied " + s.path, ToastKind::Success);
            } else {
                Toast("Couldn't write " + s.path + ": " + error, ToastKind::Error);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

} // namespace

// ---- Add to timeline (#400) ----------------------------------------------------------------------

void DrawAddToTimeline(const dnd::GameTime* when, const std::string& prefill) {
    static std::string text, party;
    static bool asked = false;
    const Palette& p = palette();
    const dnd::Calendar& cal = WorldCalendar();
    if (!vaultStore().ready() || !cal.valid() || !campaigns().active()) return;
    if (ui::Button(ICON_FA_TIMELINE "  Add to timeline")) {
        ImGui::OpenPopup("add_to_timeline");
        if (!prefill.empty()) text = prefill;
        // The party's name in the timeline: the one used last in this campaign, else "Party 1" style from its name.
        party = campaigns().campaign->property("timeline-party");
        if (party.empty()) party = campaigns().campaign->name();
        asked = true;
    }
    ui::Tooltip(when ? "Write what happened under this in-game date in the world's Timeline note"
                     : "Write what happened under today's in-game date in the world's Timeline note");
    if (!ImGui::BeginPopup("add_to_timeline")) return;
    const float em = ImGui::GetFontSize();
    const dnd::GameTime now = when ? *when : CampaignGameTime();
    dnd::TimelineDate today;
    today.kind = dnd::TimelineDate::Kind::Day;
    today.year = now.year;
    today.month = now.month;
    today.day = now.day;
    ImGui::TextColored(p.accent, "%s", dnd::formatTimelineDate(today, cal).c_str());
    std::string path = WorldTimelinePath();
    if (path.empty())
        ui::WrapText(p.textMuted, "There's no Timeline note yet: this makes one beside the calendar note.");
    ImGui::SetNextItemWidth(em * 22);
    ImGui::InputTextWithHint("##party", "Party (blank: the whole world)", &party);
    ui::Tooltip("Entries are grouped under this name for the date, like \"Party 1\"");
    if (asked) {
        ImGui::SetKeyboardFocusHere();
        asked = false;
    }
    ImGui::InputTextMultiline("##what", &text, ImVec2(em * 22, em * 4));
    ImGui::BeginDisabled(dnd::trim(text).empty());
    if (ui::PrimaryButton("Add")) {
        if (path.empty()) {
            const std::string calPath = WorldCalendarPath();
            const std::string world = CurrentWorldFolder();
            if (calPath.empty() && !world.empty()) // a world without a calendar (#441)
                path = world + "/" + world.substr(world.rfind('/') + 1) + " Timeline.md";
            else
                path = (calPath.find('/') == std::string::npos ? "" : calPath.substr(0, calPath.rfind('/') + 1)) +
                       "Timeline.md";
        }
        const std::string full = vaultStore().index().absolutePath(path);
        const auto existing = dnd::readFile(full);
        const std::string before = existing ? *existing : "---\ntags:\n  - lore\n---\n";
        // One line per entry: a multi-line text becomes one bullet each.
        std::string out = before;
        for (std::size_t a = 0; a <= text.size();) {
            const std::size_t b = std::min(text.find('\n', a), text.size());
            const std::string line = dnd::trim(text.substr(a, b - a));
            if (!line.empty()) out = dnd::addTimelineEntry(out, cal, now, dnd::trim(party), line);
            a = b + 1;
        }
        std::string error;
        if (dnd::writeFileAtomic(full, out, &error)) {
            vaultStore().refreshSoon();
            campaigns().campaign->setProperty("timeline-party", dnd::trim(party));
            Toast("Added to " + path, ToastKind::Success);
            text.clear();
            ImGui::CloseCurrentPopup();
        } else {
            Toast("Couldn't write " + path + ": " + error, ToastKind::Error);
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace MyApp
