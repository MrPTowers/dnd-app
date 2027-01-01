// The names and numbers of a city map's buildings (#263): the options of the one that's chosen, and the list of all of
// them, which can stand on the picture too.

#include "core/text.h"
#include "ui/campaign_store.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace MyApp::mm {

namespace {

// A text of one stamp: from the first letter to leaving the field it's one step to undo.
void textField(Editor& e, std::size_t which, std::string dnd::MapStamp::*field, const char* id, const char* hint) {
    dnd::MapStamp& m = e.map.stamps[which];
    const std::string was = m.*field;
    ImGui::PushID(static_cast<int>(which));
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool edited = ImGui::InputTextWithHint(id, hint, &(m.*field));
    if (ImGui::IsItemActivated() || (edited && !e.changing)) {
        const std::string now = std::exchange(m.*field, was);
        beginChange(e);
        m.*field = now;
    }
    if (edited) dnd::tidyNumbers(e.map.stamps, e.map.paint); // a list on the map grows with it
    if (ImGui::IsItemDeactivated()) endChange(e);
    ImGui::PopID();
}

void goTo(State& s, std::size_t which) {
    Editor& e = s.ed;
    s.stampId.clear();
    e.chosen = {which};
    const dnd::StampBox box = dnd::solidBox(e.map.stamps[which]);
    e.goTo = std::pair{box.midX(), box.midY()};
}

// One building: its number, its name, whether it's hidden and a button for its note.
void drawRow(State& s, std::size_t which, int* from, int* to) {
    Editor& e = s.ed;
    const Palette& p = palette();
    const dnd::MapStamp& m = e.map.stamps[which];
    const bool on = std::find(e.chosen.begin(), e.chosen.end(), which) != e.chosen.end();
    const float line = ImGui::GetFrameHeight(), gap = Px(ds::kSpace1);
    const std::string battle = BattleMapFor(m.battles);
    const float room =
        ImGui::GetContentRegionAvail().x - (m.note.empty() ? 0 : line + gap) - (battle.empty() ? 0 : line + gap);
    ImGui::PushID(static_cast<int>(which));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##row", ImVec2(room, line))) goTo(s, which);
    const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    const std::string name = dnd::buildingName(m);
    if (m.number > 0) {
        if (ImGui::BeginDragDropSource()) {
            ImGui::SetDragDropPayload("map-number", &m.number, sizeof(int));
            ImGui::Text("%d  %s", m.number, name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* load = ImGui::AcceptDragDropPayload("map-number")) {
                *from = *static_cast<const int*>(load->Data);
                *to = m.number;
            }
            ImGui::EndDragDropTarget();
        }
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + room, at.y + line);
    if (on || over)
        dl->AddRectFilled(at, end, ImGui::GetColorU32(on ? p.accentMuted : p.surfaceRaised), Px(ds::kRadiusSm));
    float x = at.x + gap;
    const float down = at.y + (line - ImGui::GetTextLineHeight()) / 2;
    if (m.number > 0) {
        const std::string number = std::to_string(m.number);
        const float wide = ImGui::CalcTextSize("99").x, w = ImGui::CalcTextSize(number.c_str()).x;
        dl->AddText(ImVec2(x + std::max(0.0f, wide - w), down), ImGui::GetColorU32(p.accent), number.c_str());
        x += std::max(wide, w) + Px(ds::kSpace2);
    }
    const float right = end.x - (m.hidden ? line : gap);
    const bool cut = ui::DrawFittedText(dl, ImVec2(x, down), right, ImGui::GetColorU32(p.text), name.c_str());
    if (m.hidden) ui::DrawCenteredIcon(ICON_FA_EYE_SLASH, ImVec2(right, at.y), end, ImGui::GetColorU32(p.textMuted));
    if (over && (cut || m.hidden)) ui::ShowTooltip((name + (m.hidden ? "\nHidden from players" : "")).c_str());
    if (!m.note.empty()) {
        ImGui::SameLine(0, gap);
        if (ui::IconButton(ICON_FA_BOOK_OPEN "##note", ("Open the note " + m.note).c_str())) s.openNote = m.note;
    }
    if (!battle.empty()) {
        ImGui::SameLine(0, gap);
        if (ui::IconButton(ICON_FA_MAP "##battle", ("Open the battle map " + battle).c_str())) s.openBattle = battle;
    }
    ImGui::PopID();
}

} // namespace

void nameOptions(State& s) {
    Editor& e = s.ed;
    const std::size_t which = e.chosen.front();
    ui::SectionLabel("Its name");
    const auto* kind = dnd::findStamp(e.map.stamps[which].id); // what it's called without a name
    textField(e, which, &dnd::MapStamp::name, "##name", kind ? kind->name.c_str() : "Building");
    const dnd::MapStamp& m = e.map.stamps[which];
    std::string note = m.note;
    NotePickerOptions fits;
    fits.types = {"building", "shop", "landmark"};
    fits.name = m.name;
    fits.in = [&s, &m] { return noteAround(s, m.x, m.y); };
    if (noteChoice(s, "##buildingnote", note, fits)) forEachChosen(e, [&](dnd::MapStamp& c) { c.note = note; });
    ui::Tooltip("With a name or a number it becomes a place on the map when you publish it");
    bool shown = m.showName, number = m.number > 0, hidden = m.hidden;
    if (ui::CheckboxWrapped("Write its name on the map", &shown))
        forEachChosen(e, [&](dnd::MapStamp& c) { c.showName = shown; });
    const std::string label = number ? "Number " + std::to_string(m.number) + "###number" : "Give it a number###number";
    if (ui::CheckboxWrapped(label.c_str(), &number)) {
        beginChange(e);
        if (number)
            dnd::giveNumber(e.map.stamps, which, e.map.paint);
        else
            e.map.stamps[which].number = 0;
        endChange(e);
    }
    ui::Tooltip("Numbered buildings are listed under List, and in the map's note");
    if (ui::CheckboxWrapped("Hide both from players", &hidden))
        forEachChosen(e, [&](dnd::MapStamp& c) { c.hidden = hidden; });
    ui::Tooltip("Publishing then makes a second picture for players, without its name and number. The building itself "
                "stays. Hidden numbers come last");
    if (!campaigns().active()) return;
    ui::SectionLabel("Its battle map"); // (#264)
    if (BattleMapNames().empty()) {
        ui::WrapText(palette().textMuted, "This campaign has no battle maps yet.");
        if (ui::Button(ICON_FA_PLUS "  Make one...")) s.openBattle = "generate";
        ui::Tooltip("The generator on the Maps page");
        return;
    }
    std::vector<std::string> battles = e.map.stamps[which].battles;
    const std::string battle = BattleMapFor(battles);
    const float open = battle.empty() ? 0 : ImGui::GetFrameHeight() + Px(ds::kSpace1);
    if (BattleMapChoice("##battlemap", battles, ImGui::GetContentRegionAvail().x - open))
        forEachChosen(e, [&](dnd::MapStamp& c) { c.battles = battles; });
    ui::Tooltip("Such as its floor plan. The building opens it on the World page, and only you see that it's there. "
                "Each campaign has its own");
    if (!battle.empty()) {
        ImGui::SameLine(0, Px(ds::kSpace1));
        if (ui::IconButton(ICON_FA_MAP "##openbattle", ("Open the battle map " + battle).c_str()))
            s.openBattle = battle;
    }
}

void numberListOptions(State& s, std::size_t which) {
    Editor& e = s.ed;
    const auto change = [&](const auto& how) {
        const bool within = e.changing;
        beginChange(e);
        how(e.map.stamps[which]);
        dnd::tidyNumbers(e.map.stamps, e.map.paint);
        if (!within) endChange(e);
    };
    ui::SectionLabel("The list on the picture");
    ImGui::BeginDisabled(!e.map.view.free(e.map.stamps[which]));
    textField(e, which, &dnd::MapStamp::text, "##listtitle", "A title for it");
    static const char* const kLooks[] = {"Parchment", "Text only"};
    int look = e.map.stamps[which].variant == 0 ? 0 : 1;
    if (ui::SegmentedControl("##listlook", kLooks, 2, &look, ImGui::GetContentRegionAvail().x))
        change([&](dnd::MapStamp& m) { m.variant = look; });
    asOneStep(e, [&] {
        auto columns = static_cast<float>(e.map.stamps[which].columns);
        if (slider("Columns", "##columns", &columns, 1, static_cast<float>(dnd::kMostColumns), "%.0f"))
            change([&](dnd::MapStamp& m) { m.columns = static_cast<int>(std::lround(columns)); });
    });
    asOneStep(e, [&] {
        const double unit = (e.map.paint.townUnit > 0 ? e.map.paint.townUnit : 1) * 1.5;
        auto size = static_cast<float>(e.map.stamps[which].size / unit);
        if (sizeSlider(&size))
            change([&](dnd::MapStamp& m) {
                const auto [x, y] = dnd::listCorner(m, e.map.paint); // it stays
                dnd::growStamp(m, static_cast<double>(size) * unit / m.size, x, y);
            });
    });
    if (ui::Button(ICON_FA_TRASH "  Take it off")) {
        beginChange(e);
        e.map.stamps.erase(e.map.stamps.begin() + static_cast<std::ptrdiff_t>(which));
        e.chosen.clear();
        endChange(e);
    }
    ImGui::EndDisabled();
}

void drawNumbers(State& s) {
    Editor& e = s.ed;
    const Palette& p = palette();
    keepChosen(e);
    if (e.chosen.size() == 1 && e.map.stamps[e.chosen.front()].building()) nameOptions(s);
    const auto list = std::find_if(e.map.stamps.begin(), e.map.stamps.end(), dnd::isNumberList);
    const auto numbers = dnd::numbered(e.map.stamps);
    ui::SectionLabel("Numbers");
    if (numbers.empty())
        ui::WrapText(p.textMuted, "No building has a number yet. Click one on the map and tick \"Give it a number\".");
    int from = 0, to = 0;
    for (const std::size_t i : numbers) drawRow(s, i, &from, &to);
    if (numbers.size() > 1) ui::WrapText(p.textMuted, "Drag one to another place in the list. Hidden ones come last.");
    const bool free =
        std::all_of(numbers.begin(), numbers.end(), [&](std::size_t i) { return e.map.view.free(e.map.stamps[i]); });
    if (from > 0 && from != to && free) {
        beginChange(e);
        dnd::moveNumber(e.map.stamps, from, to, e.map.paint);
        endChange(e);
    }
    if (std::any_of(e.map.stamps.begin(), e.map.stamps.end(),
                    [](const dnd::MapStamp& m) { return m.number <= 0 && !dnd::trim(m.name).empty(); })) {
        ui::SectionLabel("Names without a number");
        for (std::size_t i = 0; i < e.map.stamps.size(); ++i)
            if (e.map.stamps[i].number <= 0 && !dnd::trim(e.map.stamps[i].name).empty()) drawRow(s, i, &from, &to);
    }
    ImGui::Spacing();
    if (list != e.map.stamps.end())
        numberListOptions(s, static_cast<std::size_t>(list - e.map.stamps.begin()));
    else if (!numbers.empty()) {
        if (ui::Button(ICON_FA_LIST_OL "  Put the list on the picture")) {
            beginChange(e);
            e.map.stamps.push_back(dnd::newNumberList(e.map.stamps, e.map.paint));
            e.chosen = {e.map.stamps.size() - 1};
            e.zoom = 1, e.pan = {0, 0}; // it's in a corner of the map
            endChange(e);
        }
        ui::Tooltip("A box with the numbers and names, to drag wherever there's room");
    }
}

} // namespace MyApp::mm
