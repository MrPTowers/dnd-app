// District maps (#264): a box on a city map, dragged or put around a district, becomes a larger map of its own
// (core/map_part.h). The two know each other and open from each other.

#include "core/map_part.h"
#include "core/text.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace MyApp::mm {

namespace {

constexpr double kLeastBox = 40;    // map pixels
constexpr int kLeastPicture = 1000; // the longer side of a district map
enum Grab { kNone = 0, kMove = 1, kLeft = 2, kRight = 4, kTop = 8, kBottom = 16, kNew = 32 };

std::string nameOf(const std::string& rel) { return std::filesystem::u8path(rel).stem().u8string(); }

bool there(const std::string& rel) {
    std::error_code ec;
    return !rel.empty() && std::filesystem::exists(std::filesystem::u8path(vaultStore().index().absolutePath(rel)), ec);
}

int sideOf(int size) { return dnd::worldMapPixels(static_cast<dnd::MapSize>(size), dnd::MapShape::Wide).first; }

void drawBox(ImDrawList* dl, const View& v, const dnd::PartBox& b, ImU32 color, float thick) {
    dl->AddRect(v.at(b.x, b.y), v.at(b.x + b.w, b.y + b.h), color, 0, 0, thick);
}

std::string regionLabel(const dnd::MapRegion& g, std::size_t i) {
    return dnd::trim(g.name).empty() ? "District " + std::to_string(i + 1) : dnd::trim(g.name);
}

// The box's options, and the button that makes the map.
void newPart(State& s) {
    Editor& e = s.ed;
    const Palette& p = palette();
    const dnd::PartBox& box = *e.part;
    ImGui::Spacing();
    ui::SectionLabel("Its name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##name", "The Docks", &s.partName);
    ui::SectionLabel("Its note");
    NotePickerOptions fits;
    fits.types = {"district"};
    fits.name = s.partName;
    noteChoice(s, "##note", s.partNote, fits);
    ui::Tooltip("This note's place on the city map then opens the district map, once it's published");
    ui::SectionLabel("Size");
    int i = 0;
    for (const char* name : {"Small", "Medium", "Large"}) {
        if (i) ui::FlowSameLine(ImGui::GetFrameHeight() * 1.5f + ImGui::CalcTextSize(name).x);
        ImGui::RadioButton(name, &s.partSize, i++);
    }
    const dnd::WorldPaint& m = e.map.paint;
    const auto [w, h] = dnd::partPixels(m, box, sideOf(s.partSize));
    const double times = dnd::partTimes(m, box, sideOf(s.partSize));
    const bool tooSmall = std::max(w, h)<kLeastPicture, tooLarge = std::max(w, h)> MaxTextureSize();
    char text[200];
    std::snprintf(text, sizeof(text), "%s x %s, %d x %d pixels. Everything is %.1f times as large as here.",
                  dnd::townDistance(e.map.scale, box.w).c_str(), dnd::townDistance(e.map.scale, box.h).c_str(), w, h,
                  times);
    ui::WrapText(p.textMuted, text);
    if (tooSmall)
        ui::WrapText(p.warning, "This part is too small for a map of its own. Make the box larger.");
    else if (tooLarge)
        ui::WrapText(p.warning, "This computer's graphics can't show a map this large.");
    else if (times < 1.25)
        ui::WrapText(p.warning,
                     "That's hardly larger than on this map. Make the box smaller, or choose a larger size.");
    ImGui::Spacing();
    ImGui::BeginDisabled(tooSmall || tooLarge || dnd::trim(s.partName).empty());
    const bool make = ui::Button(ICON_FA_PLUS "  Make the map");
    ImGui::EndDisabled();
    ui::Tooltip("A copy of what's in the box, as pieces you can change. After that, a change on one map doesn't touch "
                "the other");
    ui::FlowSameLine(ui::ButtonWidth("Cancel"));
    const bool cancel = ui::Button("Cancel");
    if (make)
        createPart(s, box, dnd::trim(s.partName), s.partNote, sideOf(s.partSize));
    else if (cancel)
        e.part.reset();
}

} // namespace

std::vector<dnd::MapPart> partsThere(const dnd::WorldMapFile& map) {
    std::vector<dnd::MapPart> out;
    std::copy_if(map.parts.begin(), map.parts.end(), std::back_inserter(out),
                 [](const dnd::MapPart& part) { return there(part.map); });
    return out;
}

void drawPartOf(State& s) {
    const std::string& of = s.ed.map.partOf;
    if (of.empty()) return;
    ui::SectionLabel("A part of");
    ImGui::BeginDisabled(!there(of));
    if (ui::FitButton((ICON_FA_ARROW_LEFT "  " + nameOf(of) + "##partof").c_str())) s.openCity = of;
    ImGui::EndDisabled();
    ui::Tooltip(there(of) ? "Opens the map this one was made from" : "That map isn't there any more");
}

void drawPartsPanel(State& s) {
    Editor& e = s.ed;
    const Palette& p = palette();
    drawPartOf(s);
    e.partOver = -1;
    const auto parts = partsThere(e.map);
    if (!parts.empty()) {
        ui::SectionLabel("District maps");
        for (std::size_t i = 0; i < parts.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ui::Selectable((ICON_FA_MAP "  " + nameOf(parts[i].map)).c_str())) s.openCity = parts[i].map;
            if (ImGui::IsItemHovered()) e.partOver = static_cast<int>(i);
            ui::Tooltip("Open this map");
            ImGui::PopID();
        }
        ImGui::Spacing();
    }
    ui::SectionLabel("A new district map");
    ui::WrapText(p.textMuted, "A larger map of a part of this one. Drag a box on the map, or pick a district.");
    const auto& regions = e.map.paint.regions;
    if (!regions.empty()) {
        std::vector<std::string> names;
        for (std::size_t i = 0; i < regions.size(); ++i) names.push_back(regionLabel(regions[i], i));
        int at = -1;
        if (ui::SearchCombo("##district", names, &at, "Pick a district", ImGui::GetContentRegionAvail().x) && at >= 0) {
            const dnd::MapRegion& g = regions[static_cast<std::size_t>(at)];
            e.part = dnd::boxAround(g.points, e.map.paint);
            s.partName = names[static_cast<std::size_t>(at)];
            s.partNote = g.note;
        }
        ui::Tooltip("The box goes around it. You can still move its edges");
    }
    if (e.part) newPart(s);
}

void partsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const dnd::WorldPaint& m = e.map.paint;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const Palette& p = palette();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const double x = v.x(mouse.x), y = v.y(mouse.y);

    int over = kNone;
    if (e.part && hovered) {
        const dnd::PartBox& b = *e.part;
        const ImVec2 from = v.at(b.x, b.y), to = v.at(b.x + b.w, b.y + b.h);
        const float near = Px(8);
        if (mouse.x > from.x - near && mouse.x < to.x + near && mouse.y > from.y - near && mouse.y < to.y + near) {
            if (std::abs(mouse.x - from.x) < near)
                over |= kLeft;
            else if (std::abs(mouse.x - to.x) < near)
                over |= kRight;
            if (std::abs(mouse.y - from.y) < near)
                over |= kTop;
            else if (std::abs(mouse.y - to.y) < near)
                over |= kBottom;
            if (!over) over = kMove;
        }
    }
    if (pressed) {
        e.partGrab = over ? over : static_cast<int>(kNew);
        e.grabX = x, e.grabY = y;
        if (over) e.partFrom = *e.part;
    }
    if (e.partGrab && !down) {
        if (e.partGrab == kNew && e.part && (e.part->w < kLeastBox || e.part->h < kLeastBox)) e.part.reset();
        e.partGrab = kNone;
    }
    const auto on = [](double value, int most) { return std::clamp(value, 0.0, static_cast<double>(most)); };
    if (e.partGrab == kNew) {
        const double x0 = on(e.grabX, m.width), y0 = on(e.grabY, m.height), x1 = on(x, m.width), y1 = on(y, m.height);
        if (std::hypot(x - e.grabX, y - e.grabY) * static_cast<double>(v.k) > 4) {
            if (!e.part) s.partName.clear(), s.partNote.clear();
            e.part = dnd::PartBox{std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0), std::abs(y1 - y0)};
        }
    } else if (e.partGrab == kMove) {
        dnd::PartBox b = e.partFrom;
        b.x += x - e.grabX, b.y += y - e.grabY;
        e.part = dnd::boxInside(b, m);
    } else if (e.partGrab) {
        const dnd::PartBox& f = e.partFrom;
        double x0 = f.x, y0 = f.y, x1 = f.x + f.w, y1 = f.y + f.h;
        if (e.partGrab & kLeft) x0 = std::min(on(x0 + x - e.grabX, m.width), x1 - kLeastBox);
        if (e.partGrab & kRight) x1 = std::max(on(x1 + x - e.grabX, m.width), x0 + kLeastBox);
        if (e.partGrab & kTop) y0 = std::min(on(y0 + y - e.grabY, m.height), y1 - kLeastBox);
        if (e.partGrab & kBottom) y1 = std::max(on(y1 + y - e.grabY, m.height), y0 + kLeastBox);
        e.part = dnd::boxInside({x0, y0, x1 - x0, y1 - y0}, m);
    }

    const auto parts = partsThere(e.map);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const dnd::PartBox b{parts[i].x, parts[i].y, parts[i].w, parts[i].h};
        const bool lit = static_cast<int>(i) == e.partOver;
        drawBox(dl, v, b, IM_COL32(0, 0, 0, 150), lit ? 5.0f : 3.0f);
        drawBox(dl, v, b, ImGui::GetColorU32(lit ? p.accent : p.text), lit ? 3.0f : 1.0f);
    }
    if (!e.part) {
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return;
    }
    const dnd::PartBox& b = *e.part;
    const ImVec2 all0 = v.at(0, 0), all1 = v.at(m.width, m.height), from = v.at(b.x, b.y),
                 to = v.at(b.x + b.w, b.y + b.h);
    constexpr ImU32 kShade = IM_COL32(0, 0, 0, 110); // what isn't on the new map
    dl->AddRectFilled(all0, ImVec2(all1.x, from.y), kShade);
    dl->AddRectFilled(ImVec2(all0.x, to.y), all1, kShade);
    dl->AddRectFilled(ImVec2(all0.x, from.y), ImVec2(from.x, to.y), kShade);
    dl->AddRectFilled(ImVec2(to.x, from.y), ImVec2(all1.x, to.y), kShade);
    drawBox(dl, v, b, ImGui::GetColorU32(p.accent), 2);
    const ImVec2 mid((from.x + to.x) / 2, (from.y + to.y) / 2);
    for (const ImVec2& c : {from, to, ImVec2(from.x, to.y), ImVec2(to.x, from.y), ImVec2(mid.x, from.y),
                            ImVec2(mid.x, to.y), ImVec2(from.x, mid.y), ImVec2(to.x, mid.y)})
        dl->AddCircleFilled(c, Px(4), ImGui::GetColorU32(p.accent));
    const int now = e.partGrab ? e.partGrab : over;
    if (now == kMove)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else if (now == (kLeft | kTop) || now == (kRight | kBottom))
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    else if (now == (kRight | kTop) || now == (kLeft | kBottom))
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
    else if (now == kLeft || now == kRight)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    else if (now == kTop || now == kBottom)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
}

} // namespace MyApp::mm
