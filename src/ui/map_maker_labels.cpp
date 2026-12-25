// The map maker's labels on the map (#261): shows them, places new ones, and bends, stretches and moves them.

#include "core/text.h"
#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <algorithm>
#include <cmath>

namespace MyApp::mm {

namespace {

using Grab = Editor::LabelGrab;
constexpr float kReach = 12, kAway = 16; // in screen pixels

dnd::MapLabel* chosen(Editor& e) {
    return e.label >= 0 && e.label < static_cast<int>(e.map.labels.size())
               ? &e.map.labels[static_cast<std::size_t>(e.label)]
               : nullptr;
}

struct Handles {
    ImVec2 from, to, bend, size;
    std::pair<double, double> ends[2], middle; // what they stand for on the map
};
Handles handlesOf(const dnd::MapLabel& l, const View& v) {
    const dnd::LabelLine line = dnd::labelLine(l);
    Handles h;
    h.ends[0] = line.from, h.ends[1] = line.to, h.middle = line.middle;
    const float high = static_cast<float>(l.size) * v.k * 0.5f;
    const auto turned = [&](std::pair<double, double> at, double turn, float along, float up) {
        const ImVec2 p = v.at(at.first, at.second);
        const float c = static_cast<float>(std::cos(turn)), n = static_cast<float>(std::sin(turn));
        return ImVec2(p.x + along * c + up * n, p.y + along * n - up * c);
    };
    const double half = l.bend / 2;
    h.from = turned(line.from, l.turn - half, -kAway, 0);
    h.to = turned(line.to, l.turn + half, kAway, 0);
    h.bend = turned(line.middle, l.turn, 0, high + kAway);
    h.size = turned(line.to, l.turn + half, kAway, -high - 6);
    return h;
}

void drawHandles(const dnd::MapLabel& l, const View& v, const Handles& h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 accent = ImGui::GetColorU32(palette().accent), dark = IM_COL32(0, 0, 0, 160);
    // The arc under its letters.
    std::vector<ImVec2> line;
    const double arc = dnd::labelLine(l).long_, c = std::cos(l.turn), n = std::sin(l.turn);
    for (int i = 0; i <= 32; ++i) {
        const double s = arc * (i / 32.0 - 0.5);
        double x = s, y = 0;
        if (std::fabs(l.bend) > 1e-4) {
            const double r = arc / l.bend;
            x = r * std::sin(s / r), y = r * (1 - std::cos(s / r));
        }
        const double low = l.size * 0.5, a = l.bend * (i / 32.0 - 0.5);
        x -= low * std::sin(a), y += low * std::cos(a);
        line.push_back(v.at(l.x + x * c - y * n, l.y + x * n + y * c));
    }
    dl->AddPolyline(line.data(), static_cast<int>(line.size()), dark, 0, 3.5f);
    dl->AddPolyline(line.data(), static_cast<int>(line.size()), accent, 0, 1.5f);
    for (const ImVec2& p : {h.from, h.to, h.bend}) {
        dl->AddCircleFilled(p, 7, accent);
        dl->AddCircle(p, 7, dark);
    }
    dl->AddRectFilled(ImVec2(h.size.x - 6, h.size.y - 6), ImVec2(h.size.x + 6, h.size.y + 6), accent, 2);
    dl->AddRect(ImVec2(h.size.x - 6, h.size.y - 6), ImVec2(h.size.x + 6, h.size.y + 6), dark, 2);
}

int labelUnder(const Editor& e, double x, double y, double slack) {
    for (std::size_t i = e.map.labels.size(); i-- > 0;)
        if (dnd::labelAt(e.map.labels[i], x, y, slack)) return static_cast<int>(i);
    return -1;
}

void dragLabel(Editor& e, dnd::MapLabel& l, double x, double y, bool shift) {
    l = e.labelFrom;
    switch (e.labelGrab) {
    case Grab::Move:
        l.x += x - e.fromX;
        l.y += y - e.fromY;
        break;
    case Grab::From:
    case Grab::To: {
        const bool far = e.labelGrab == Grab::To;
        x += e.offX, y += e.offY;
        if (shift) { // in steps of 15 degrees
            const dnd::LabelLine line = dnd::labelLine(l);
            const auto [fx, fy] = far ? line.from : line.to;
            const double step = 0.2617993878, long_ = std::hypot(x - fx, y - fy),
                         a = std::round(std::atan2(y - fy, x - fx) / step) * step;
            x = fx + long_ * std::cos(a), y = fy + long_ * std::sin(a);
        }
        dnd::pullLabel(l, far, x, y);
        break;
    }
    case Grab::Bend: dnd::bendLabel(l, x + e.offX, y + e.offY); break;
    case Grab::Size: {
        const double was = std::hypot(e.fromX - l.x, e.fromY - l.y), now = std::hypot(x - l.x, y - l.y);
        l.size = std::clamp(l.size * now / std::max(was, 1.0), dnd::kSmallestLabel, dnd::kLargestLabel);
        break;
    }
    case Grab::None: break;
    }
}

} // namespace

void drawLabels(State& s, const View& v) {
    for (const dnd::MapLabel& l : s.ed.map.labels) drawLetters(s, v, dnd::labelLetters(l, s.ed.map.paint.look));
}

void labelsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos;
    const double x = v.x(mouse.x), y = v.y(mouse.y);
    if (!s.labelStyle.empty()) {
        letGoLabel(e);
        if (!hovered || x < 0 || y < 0 || x > e.map.paint.width || y > e.map.paint.height) return;
        dnd::MapLabel l = dnd::newLabel(s.labelStyle);
        l.text = dnd::labelStyle(s.labelStyle).name;
        l.x = x, l.y = y;
        if (!pressed) {
            drawLetters(s, v, dnd::labelLetters(l, e.map.paint.look), 190);
            return;
        }
        chooseLabel(s, -1);
        beginChange(e);
        e.map.labels.push_back(l);
        endChange(e);
        chooseLabel(s, static_cast<int>(e.map.labels.size()) - 1);
        e.typeLabel = true; // its name is typed right away
        s.labelStyle.clear();
        return;
    }
    dnd::MapLabel* l = chosen(e);
    Grab over = Grab::None;
    Handles h;
    if (l) {
        h = handlesOf(*l, v);
        const auto near = [&](const ImVec2& p) { return hovered && std::hypot(p.x - mouse.x, p.y - mouse.y) < kReach; };
        over = near(h.bend)   ? Grab::Bend
               : near(h.size) ? Grab::Size
               : near(h.to)   ? Grab::To
               : near(h.from) ? Grab::From
                              : Grab::None;
        if (over != Grab::None && e.labelGrab == Grab::None)
            ImGui::SetMouseCursor(over == Grab::Size ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_Hand);
    }
    if (pressed) {
        if (over == Grab::None) {
            const int hit = labelUnder(e, x, y, 5.0 / static_cast<double>(v.k));
            if (hit != e.label) chooseLabel(s, hit < 0 ? -1 : hit);
            l = chosen(e);
            if (l) {
                over = Grab::Move;
                h = handlesOf(*l, v);
            }
        }
        if (l && over != Grab::None) {
            const auto [px, py] = over == Grab::To ? h.ends[1] : over == Grab::From ? h.ends[0] : h.middle;
            e.labelGrab = over;
            e.labelFrom = *l;
            e.fromX = x, e.fromY = y;
            e.offX = px - x, e.offY = py - y;
            beginChange(e);
        }
    } else if (e.labelGrab != Grab::None && l && down) {
        if (e.labelGrab != Grab::Move || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3))
            dragLabel(e, *l, x, y, io.KeyShift);
    } else
        letGoLabel(e);
    l = chosen(e);
    if (l) drawHandles(*l, v, handlesOf(*l, v));
}

void letGoLabel(Editor& e) {
    if (e.labelGrab == Grab::None) return;
    e.labelGrab = Grab::None;
    endChange(e);
}

void chooseLabel(State& s, int label) {
    Editor& e = s.ed;
    letGoLabel(e);
    const dnd::MapLabel* old = chosen(e);
    if (old && e.label != label && dnd::trim(old->text).empty()) { // nothing to see: gone
        endChange(e);
        beginChange(e);
        e.map.labels.erase(e.map.labels.begin() + e.label);
        endChange(e);
        if (label > e.label) --label;
    }
    e.label = label;
    s.noteTitles.clear();
}

void deleteLabel(State& s) {
    Editor& e = s.ed;
    if (!chosen(e)) return;
    letGoLabel(e);
    endChange(e);
    beginChange(e);
    e.map.labels.erase(e.map.labels.begin() + e.label);
    endChange(e);
    e.label = -1;
}

void copyLabel(State& s) {
    if (const dnd::MapLabel* l = chosen(s.ed)) s.copiedLabel = *l;
}

void pasteLabel(State& s) {
    Editor& e = s.ed;
    if (!s.copiedLabel) return;
    s.labelStyle.clear();
    chooseLabel(s, -1);
    dnd::MapLabel l = *s.copiedLabel;
    l.x = std::min(l.x + 40, static_cast<double>(e.map.paint.width));
    l.y = std::min(l.y + 40, static_cast<double>(e.map.paint.height));
    beginChange(e);
    e.map.labels.push_back(l);
    endChange(e);
    s.copiedLabel = l; // the next one goes further on
    chooseLabel(s, static_cast<int>(e.map.labels.size()) - 1);
}

bool labelKeys(State& s) {
    Editor& e = s.ed;
    if (dnd::MapLabel* l = chosen(e))
        if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket) || ImGui::IsKeyPressed(ImGuiKey_RightBracket)) {
            beginChange(e);
            l->size = std::clamp(l->size * (ImGui::IsKeyPressed(ImGuiKey_LeftBracket) ? 1 / 1.1 : 1.1),
                                 dnd::kSmallestLabel, dnd::kLargestLabel);
            endChange(e);
        }
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) copyLabel(s);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) pasteLabel(s);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D) && chosen(e)) {
        copyLabel(s);
        pasteLabel(s);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) deleteLabel(s);
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return false;
    if (e.labelGrab != Grab::None && chosen(e)) { // back to how it was
        *chosen(e) = e.labelFrom;
        letGoLabel(e);
    } else if (!s.labelStyle.empty())
        s.labelStyle.clear();
    else if (e.label >= 0)
        chooseLabel(s, -1);
    else
        return false;
    return true;
}

} // namespace MyApp::mm
