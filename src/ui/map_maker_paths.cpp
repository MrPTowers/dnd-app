// The map maker's paths and regions on the map (#262): draws new ones, and bends, moves and selects them. The picture
// itself shows them; here are only the handles.

#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <cmath>

namespace MyApp::mm {

namespace {

using Grab = Editor::LineGrab;
constexpr float kReach = 11, kSnap = 16; // in screen pixels
constexpr ImU32 kDark = IM_COL32(0, 0, 0, 170), kLight = IM_COL32(255, 255, 255, 255);

float apart(const ImVec2& a, const ImVec2& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool isWater(dnd::PathKind k) { return k == dnd::PathKind::River || k == dnd::PathKind::Canal; }

// Where the end of a river or a road goes: onto another one that's near, or a river's into the sea. On a city map a
// street goes to the middle of the one it runs into, or to the edge of a square.
struct End {
    double x, y;
    bool joined = false;
};
End joinEnd(const State& s, const View& v, dnd::PathKind kind, int self, double x, double y) {
    const bool river = isWater(kind);
    if (ImGui::GetIO().KeyAlt || (!river && !dnd::isWay(kind))) return {x, y};
    const dnd::WorldPaint& m = s.ed.map.paint;
    const double reach = static_cast<double>(kSnap / v.k);
    End out{x, y};
    double least = reach;
    for (std::size_t i = 0; i < m.paths.size(); ++i) {
        const dnd::MapPath& p = m.paths[i];
        const bool square = dnd::isSquare(p.kind);
        if (static_cast<int>(i) == self || (river ? !isWater(p.kind) : !square && !dnd::isWay(p.kind))) continue;
        if (square && dnd::besidePath(p, x, y) <= 0) continue; // it's on it already
        const dnd::NearPath at = dnd::nearPath(p, x, y);
        if (const double off = at.dist - (isCity(s) && !square ? p.width / 2 : 0); off < least) {
            least = off;
            out = {at.x, at.y, true};
        }
    }
    if (out.joined || !river || dnd::groundInfo(dnd::groundAt(m, x, y)).sea) return out;
    if (const auto sea = dnd::seaNear(m, x, y, std::min(reach + 8, 120.0))) return {sea->first, sea->second, true};
    return out;
}

void polyline(const View& v, const std::vector<dnd::PathSpot>& line, ImU32 color, float width) {
    std::vector<ImVec2> at;
    at.reserve(line.size());
    for (const dnd::PathSpot& s : line) { // no closer together than can be seen
        const ImVec2 p = v.at(static_cast<double>(s.x), static_cast<double>(s.y));
        if (at.empty() || &s == &line.back() || apart(at.back(), p) > 2.5f) at.push_back(p);
    }
    ImGui::GetWindowDrawList()->AddPolyline(at.data(), static_cast<int>(at.size()), color, 0, width);
}

void dot(const ImVec2& p, float r, ImU32 fill) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(p, r, fill);
    dl->AddCircle(p, r, kDark, 0, 1.5f);
}

void clearDraft(Editor& e) {
    e.draft.clear();
    e.draftSteps.clear();
    e.drawn.clear();
    e.draftDrag = false;
}

void addLine(State& s, dnd::MapPoints points) {
    Editor& e = s.ed;
    const bool region = s.lineKind == dnd::kPathKinds;
    dnd::WorldPaint& m = e.map.paint;
    beginChange(e);
    if (region) {
        // Another color for each, so neighbours differ.
        static constexpr std::uint32_t kColors[] = {0xa8322a, 0x2f5fa8, 0xc78a1e, 0x3e7d3a, 0x7a3f94, 0x2d8a8a};
        dnd::MapRegion g = s.nextRegion;
        g.color = kColors[m.regions.size() % std::size(kColors)];
        g.points = std::move(points);
        m.regions.push_back(std::move(g));
    } else {
        dnd::MapPath p = s.nextPaths[static_cast<std::size_t>(s.lineKind)];
        p.points = std::move(points);
        m.paths.push_back(std::move(p));
    }
    endChange(e);
    if (region)
        chooseRegion(s, static_cast<int>(m.regions.size()) - 1);
    else
        chooseLine(s, static_cast<int>(m.paths.size()) - 1);
    s.lineKind = -1;
}

void drawNew(State& s, const View& v, bool hovered, bool pressed, bool down) {
    const bool region = s.lineKind == dnd::kPathKinds;
    const auto kind = region ? dnd::PathKind::DashedBorder : static_cast<dnd::PathKind>(s.lineKind);
    DraftStyle style;
    style.straight = dnd::isSquare(kind);
    style.around = region || style.straight;
    style.closes = style.around || kind == dnd::PathKind::Wall;
    if (!region) style.wide = s.nextPaths[static_cast<std::size_t>(s.lineKind)].width;
    style.join = [&](double& x, double& y) {
        const End to = joinEnd(s, v, kind, -1, x, y);
        x = to.x, y = to.y;
        return to.joined;
    };
    style.finish = [&](dnd::MapPoints points) { addLine(s, std::move(points)); };
    drawDraft(s, v, hovered, pressed, down, style);
}

dnd::MapPoints* chosenPoints(Editor& e) {
    dnd::WorldPaint& m = e.map.paint;
    if (e.line >= 0) return &m.paths[static_cast<std::size_t>(e.line)].points;
    if (e.region >= 0) return &m.regions[static_cast<std::size_t>(e.region)].points;
    return nullptr;
}

// The path or region under the mouse; of the regions the one whose edge is there, or else the top one around it.
bool chooseUnder(State& s, double x, double y, double slack) {
    const dnd::WorldPaint& m = s.ed.map.paint;
    int line = -1, region = -1;
    double least = 1e9;
    const dnd::LayerView& view = s.ed.map.view;
    for (std::size_t i = 0; i < m.paths.size() && view.free(dnd::MapLayer::Paths); ++i) {
        const dnd::MapPath& p = m.paths[i];
        const double d = dnd::besidePath(p, x, y);
        if (d < slack && d < least) least = d, line = static_cast<int>(i);
    }
    if (line < 0 && view.free(dnd::MapLayer::Regions)) {
        least = slack;
        for (std::size_t i = 0; i < m.regions.size(); ++i)
            if (const double d = dnd::nearPath(m.regions[i].points, true, x, y).dist; d < least)
                least = d, region = static_cast<int>(i);
        for (std::size_t i = m.regions.size(); region < 0 && i-- > 0;)
            if (dnd::insideRegion(m.regions[i].points, x, y)) region = static_cast<int>(i);
    }
    if (line >= 0)
        chooseLine(s, line);
    else
        chooseRegion(s, region);
    return line >= 0 || region >= 0;
}

const char* crossingName(const dnd::Crossing& c) {
    return c.gate ? "gate" : c.kind == dnd::PathKind::Trail ? "ford" : "bridge";
}
ImVec2 markerAt(const View& v, const dnd::Crossing& c) {
    const ImVec2 at = v.at(static_cast<double>(c.x), static_cast<double>(c.y));
    return {at.x, at.y - std::max(26.0f, 34 * v.k)};
}
void drawMarker(const View& v, const dnd::Crossing& c, bool over, bool chosen) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 at = v.at(static_cast<double>(c.x), static_cast<double>(c.y)), p = markerAt(v, c);
    const float r = over ? 13.0f : 11.0f;
    dl->AddLine(ImVec2(p.x, p.y + r), at, kDark, 3);
    dl->AddLine(ImVec2(p.x, p.y + r), at, kLight, 1);
    const Palette& pal = palette();
    dl->AddCircleFilled(p, r, ImGui::GetColorU32(c.off ? pal.surfaceRaised : pal.accent));
    dl->AddCircle(p, r, chosen ? kLight : kDark, 0, chosen ? 3.0f : 1.5f);
    const char* icon = c.gate ? ICON_FA_DUNGEON : c.kind == dnd::PathKind::Trail ? ICON_FA_WATER : ICON_FA_BRIDGE;
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 0.72f);
    const ImVec2 size = ImGui::CalcTextSize(icon);
    dl->AddText(ImVec2(std::round(p.x - size.x / 2), std::round(p.y - size.y / 2)),
                ImGui::GetColorU32(c.off ? pal.textMuted : pal.onAccent), icon);
    ImGui::PopFont();
    if (c.off) dl->AddLine(ImVec2(p.x - r * 0.7f, p.y + r * 0.7f), ImVec2(p.x + r * 0.7f, p.y - r * 0.7f), kLight, 2);
}

// A point's own index in the gates of a wall, or -1.
int gateOf(const dnd::MapPath& wall, const dnd::Crossing& c) {
    int best = -1;
    double least = 30;
    for (std::size_t i = 0; i < wall.gates.size(); ++i)
        if (const double d = std::hypot(wall.gates[i].first - static_cast<double>(c.x),
                                        wall.gates[i].second - static_cast<double>(c.y));
            d < least)
            least = d, best = static_cast<int>(i);
    return best;
}

void dragLine(State& s, const View& v, double x, double y) {
    Editor& e = s.ed;
    dnd::WorldPaint& m = e.map.paint;
    dnd::MapPoints& points = *chosenPoints(e);
    const double dx = x - e.fromX, dy = y - e.fromY;
    if (e.lineGrab == Grab::All) {
        points = e.pointsFrom;
        for (auto& p : points) p.first += dx, p.second += dy;
        if (e.line >= 0) {
            dnd::MapPath& p = m.paths[static_cast<std::size_t>(e.line)];
            p.gates = e.gatesFrom;
            for (auto& g : p.gates) g.first += dx, g.second += dy;
            p.dark = e.darkFrom;
            for (auto& g : p.dark) g.first += dx, g.second += dy;
        }
        return;
    }
    if (e.lineGrab == Grab::Gate) {
        dnd::MapPath& wall = m.paths[static_cast<std::size_t>(e.line)];
        const dnd::NearPath at = dnd::nearPath(wall.points, false, x + e.offX, y + e.offY);
        wall.gates[static_cast<std::size_t>(e.gate)] = {at.x, at.y};
        return;
    }
    const auto i = static_cast<std::size_t>(e.point);
    const std::pair<double, double> was = points[i];
    double px = x + e.offX, py = y + e.offY;
    const bool end = e.line >= 0 && (i == 0 || i + 1 == points.size());
    if (end && !dnd::isSquare(m.paths[static_cast<std::size_t>(e.line)].kind)) {
        const bool ring = e.ringFrom;
        const End to =
            ring ? End{px, py} : joinEnd(s, v, m.paths[static_cast<std::size_t>(e.line)].kind, e.line, px, py);
        px = to.x, py = to.y;
        if (to.joined)
            ImGui::GetWindowDrawList()->AddCircle(v.at(px, py), 12, ImGui::GetColorU32(palette().accent), 0, 2.5f);
        if (ring) points.front() = points.back() = {px, py}; // a wall all around stays closed
    }
    if (was != std::pair(px, py)) points[i] = {px, py};
}

} // namespace

dnd::MapPoints drawDraft(State& s, const View& v, bool hovered, bool pressed, bool down, const DraftStyle& style) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const bool around = style.around, closes = style.closes || around;
    double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    const bool joined = style.join && style.join(x, y);
    const auto finish = [&] {
        dnd::MapPoints points = std::exchange(e.draft, {});
        clearDraft(e);
        if (points.size() >= (around ? 3u : 2u)) style.finish(std::move(points));
    };
    const auto atStart = [&] {
        return closes && e.draft.size() >= 3 &&
               apart(v.at(e.draft.front().first, e.draft.front().second), io.MousePos) < kReach;
    };
    if (pressed) {
        // Clicked again where the last point is: that ends it. A double click's first one has put the point there.
        if (e.draft.size() >= 2 && apart(v.at(e.draft.back().first, e.draft.back().second), v.at(x, y)) < 5) {
            finish();
            return {};
        }
        if (atStart()) {
            if (!around) e.draft.push_back(e.draft.front());
            finish();
            return {};
        }
        e.draftSteps.push_back(e.draft.size());
        e.draft.emplace_back(x, y);
        e.draftDrag = true;
        e.drawn = {{x, y}};
    } else if (e.draftDrag && down) {
        const double mx = v.x(io.MousePos.x), my = v.y(io.MousePos.y);
        if (std::hypot(mx - e.drawn.back().first, my - e.drawn.back().second) * static_cast<double>(v.k) > 3)
            e.drawn.emplace_back(mx, my);
    } else if (e.draftDrag) {
        e.draftDrag = false;
        const dnd::MapPoints drawn = std::exchange(e.drawn, {});
        double far = 0;
        for (const auto& p : drawn)
            far = std::max(far, std::hypot(p.first - drawn[0].first, p.second - drawn[0].second));
        if (far * static_cast<double>(v.k) > 12) { // drawn, not clicked
            const dnd::MapPoints few = dnd::fewerPoints(drawn, static_cast<double>(2.5f / v.k));
            e.draft.insert(e.draft.end(), few.begin() + 1, few.end());
            e.draft.back() = {x, y};
            const bool round = atStart();
            if (round && around) e.draft.pop_back();
            if (round && !around) e.draft.back() = e.draft.front();
            if (round || e.draftSteps.back() == 0) { // all in one go
                finish();
                return {};
            }
        }
    }
    if (!io.WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))) {
        finish();
        return {};
    }
    dnd::MapPoints shown = e.draft;
    if (e.draftDrag)
        shown.insert(shown.end(), e.drawn.begin() + 1, e.drawn.end());
    else if (hovered && !shown.empty())
        shown.push_back(atStart() ? e.draft.front() : std::pair(x, y));
    if (shown.size() > 1) {
        std::vector<dnd::PathSpot> line;
        if (style.straight)
            for (const auto& p : shown) line.push_back({static_cast<float>(p.first), static_cast<float>(p.second), 0});
        else
            line = dnd::pathCurve(shown);
        const float wide = around ? 2 : std::max(2.0f, static_cast<float>(style.wide) * v.k);
        polyline(v, line, kDark, wide + 2);
        polyline(v, line, kLight, wide);
    }
    for (const auto& p : e.draft) dot(v.at(p.first, p.second), 4, kLight);
    if (closes && e.draft.size() >= 3)
        dot(v.at(e.draft.front().first, e.draft.front().second), atStart() ? 8.0f : 6.0f,
            ImGui::GetColorU32(palette().accent));
    if (hovered && !e.draftDrag) {
        const ImVec2 at = v.at(x, y);
        dot(at, 3, kLight);
        if (joined) ImGui::GetWindowDrawList()->AddCircle(at, 10, ImGui::GetColorU32(palette().accent), 0, 2.5f);
    }
    return shown;
}

void sendPaths(Editor& e) {
    dnd::WorldPaint& m = e.map.paint;
    if (!e.live || (m.paths == e.shownPaths && m.regions == e.shownRegions)) return;
    // While something is dragged, the next picture waits for the last.
    if (e.changing && e.live->waiting() > 0) return;
    const dnd::LayerView& v = e.map.view;
    const auto where = dnd::pathsRedraw(m, e.shownPaths, e.shownRegions);
    if (v.shows(dnd::MapLayer::Paths) && v.shows(dnd::MapLayer::Regions))
        e.live->repath(m, where);
    else
        e.live->repath(dnd::shownPaint(m, v), where);
    e.shownPaths = m.paths;
    e.shownRegions = m.regions;
}

void linesWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    if (s.lineKind >= 0) {
        letGoLine(e);
        drawNew(s, v, hovered, pressed, down);
        return;
    }
    dnd::WorldPaint& m = e.map.paint;
    if (e.line >= static_cast<int>(m.paths.size())) e.line = -1;
    if (e.region >= static_cast<int>(m.regions.size())) e.region = -1;
    const bool region = e.region >= 0;
    const auto mouseAt = [&](const ImVec2& p) { return hovered && apart(p, io.MousePos) < kReach; };

    // What's under the mouse of the selected one.
    dnd::MapPoints* points = chosenPoints(e);
    std::vector<dnd::Crossing> marks;
    int overPoint = -1, overMid = -1, overMark = -1;
    std::vector<std::pair<std::size_t, ImVec2>> mids; // where a point can be added: after which one
    if (points) {
        if (e.point >= static_cast<int>(points->size())) e.point = -1;
        const bool around = region || dnd::isSquare(m.paths[static_cast<std::size_t>(e.line)].kind);
        const auto line =
            region ? dnd::pathCurve(*points, true) : dnd::pathLine(m.paths[static_cast<std::size_t>(e.line)]);
        polyline(v, line, kDark, 4);
        polyline(v, line, ImGui::GetColorU32(palette().accent), 2);
        std::size_t next = 1, from = 0;
        const std::size_t n = points->size();
        for (std::size_t i = 1; i < line.size() && next <= (around ? n : n - 1); ++i) {
            const auto& p = (*points)[next % n];
            if (std::hypot(p.first - static_cast<double>(line[i].x), p.second - static_cast<double>(line[i].y)) > 0.02)
                continue;
            if ((line[i].along - line[from].along) * v.k > 46) {
                const dnd::PathSpot& mid = line[(from + i) / 2];
                mids.emplace_back(next - 1, v.at(static_cast<double>(mid.x), static_cast<double>(mid.y)));
            }
            from = i;
            ++next;
        }
        for (std::size_t i = 0; i < n; ++i)
            if (mouseAt(v.at((*points)[i].first, (*points)[i].second))) overPoint = static_cast<int>(i);
        for (std::size_t i = 0; overPoint < 0 && i < mids.size(); ++i)
            if (mouseAt(mids[i].second)) overMid = static_cast<int>(i);
        if (e.line >= 0)
            for (const dnd::Crossing& c : dnd::crossings(m.paths))
                if (static_cast<int>(c.road) == e.line || static_cast<int>(c.over) == e.line) marks.push_back(c);
        for (std::size_t i = 0; i < marks.size(); ++i)
            if (mouseAt(markerAt(v, marks[i]))) overMark = static_cast<int>(i), overPoint = overMid = -1;
    }
    const double slack = static_cast<double>(6 / v.k);
    const bool wall = e.line >= 0 && m.paths[static_cast<std::size_t>(e.line)].kind == dnd::PathKind::Wall;
    if (!wall) s.addGate = false;
    if (s.addGate && hovered) { // shows where it would stand
        dnd::MapPath& p = m.paths[static_cast<std::size_t>(e.line)];
        const dnd::NearPath at = dnd::nearPath(p.points, false, x, y);
        const bool near = at.dist * static_cast<double>(v.k) < 40;
        if (near) {
            const ImVec2 c = v.at(at.x, at.y);
            ImGui::GetWindowDrawList()->AddCircle(c, 14, kDark, 0, 5);
            ImGui::GetWindowDrawList()->AddCircle(c, 14, ImGui::GetColorU32(palette().accent), 0, 2.5f);
        }
        if (pressed) {
            s.addGate = false;
            if (near) {
                beginChange(e);
                p.gates.emplace_back(at.x, at.y);
                endChange(e);
                e.gate = static_cast<int>(p.gates.size()) - 1;
                e.point = -1;
            }
            return;
        }
    } else if (pressed) {
        const auto grab = [&](Grab what, double px, double py) {
            e.lineGrab = what;
            e.fromX = x, e.fromY = y;
            e.offX = px - x, e.offY = py - y;
            beginChange(e);
            points = chosenPoints(e);
            e.pointsFrom = *points;
            e.gatesFrom = e.line >= 0 ? m.paths[static_cast<std::size_t>(e.line)].gates : dnd::MapPoints{};
            e.darkFrom = e.line >= 0 ? m.paths[static_cast<std::size_t>(e.line)].dark : dnd::MapPoints{};
            e.ringFrom = e.line >= 0 && points->size() > 3 && points->front() == points->back();
        };
        if (overMark >= 0) {
            const dnd::Crossing c = marks[static_cast<std::size_t>(overMark)];
            e.point = -1;
            if (c.own) {
                e.gate = gateOf(m.paths[c.over], c);
                if (static_cast<int>(c.over) == e.line && e.gate >= 0)
                    grab(Grab::Gate, static_cast<double>(c.x), static_cast<double>(c.y));
            } else {
                e.gate = -1;
                beginChange(e);
                dnd::switchCrossing(m.paths, c);
                endChange(e);
            }
        } else if (overPoint >= 0) {
            e.point = overPoint;
            e.gate = -1;
            const auto p = (*points)[static_cast<std::size_t>(overPoint)];
            grab(Grab::Point, p.first, p.second);
        } else if (overMid >= 0) { // a new point, which goes with the mouse at once
            const auto& mid = mids[static_cast<std::size_t>(overMid)];
            const double px = v.x(mid.second.x), py = v.y(mid.second.y);
            grab(Grab::Point, px, py);
            points->insert(points->begin() + static_cast<std::ptrdiff_t>(mid.first) + 1, {px, py});
            e.point = static_cast<int>(mid.first) + 1;
            e.gate = -1;
        } else {
            const double off = e.line >= 0 ? dnd::besidePath(m.paths[static_cast<std::size_t>(e.line)], x, y)
                               : points    ? dnd::nearPath(*points, region, x, y).dist
                                           : 1e9;
            // A street that lies on the selected square is what's meant.
            const bool onSquare = e.line >= 0 && dnd::isSquare(m.paths[static_cast<std::size_t>(e.line)].kind) &&
                                  std::any_of(m.paths.begin(), m.paths.end(), [&](const dnd::MapPath& p) {
                                      return !dnd::isSquare(p.kind) && dnd::besidePath(p, x, y) < 0;
                                  });
            if (points && off < slack && !onSquare)
                grab(Grab::All, x, y);
            else
                chooseUnder(s, x, y, slack);
            e.point = e.gate = -1;
        }
    } else if (e.lineGrab != Grab::None && points && down) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3)) dragLine(s, v, x, y);
    } else
        letGoLine(e);

    points = chosenPoints(e);
    if (!points) return;
    if (e.lineGrab == Grab::None && (overPoint >= 0 || overMid >= 0 || overMark >= 0))
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (e.lineGrab == Grab::None)
        for (std::size_t i = 0; i < mids.size(); ++i)
            dot(mids[i].second, static_cast<int>(i) == overMid ? 6.0f : 4.0f, IM_COL32(255, 255, 255, 150));
    for (std::size_t i = 0; i < points->size(); ++i) {
        const bool on = static_cast<int>(i) == e.point;
        dot(v.at((*points)[i].first, (*points)[i].second), on || static_cast<int>(i) == overPoint ? 8.0f : 6.0f,
            on ? kLight : ImGui::GetColorU32(palette().accent));
    }
    if (e.lineGrab == Grab::All || e.lineGrab == Grab::Point) return; // the marks come back when it lies still
    for (std::size_t i = 0; i < marks.size(); ++i) {
        const dnd::Crossing& c = marks[i];
        const bool over = static_cast<int>(i) == overMark;
        drawMarker(v, c, over, c.own && e.gate >= 0 && gateOf(m.paths[c.over], c) == e.gate);
        if (!over || e.lineGrab != Grab::None) continue;
        const std::string name = crossingName(c);
        ui::ShowTooltip((c.own   ? "Drag to move this gate, Del removes it"
                         : c.off ? "Click to put the " + name + " back"
                                 : "Click to leave out this " + name)
                            .c_str());
    }
}

void letGoLine(Editor& e) {
    if (e.lineGrab == Grab::None) return;
    e.lineGrab = Grab::None;
    endChange(e);
}

void letGoDraft(Editor& e) {
    if (!e.draft.empty()) clearDraft(e);
}

void chooseLine(State& s, int line) {
    Editor& e = s.ed;
    letGoLine(e);
    e.line = line;
    e.region = e.point = e.gate = -1;
    s.addGate = false;
}

void chooseRegion(State& s, int region) {
    chooseLine(s, -1);
    s.ed.region = region;
}

void deleteLine(State& s, bool whole) {
    Editor& e = s.ed;
    dnd::MapPoints* points = chosenPoints(e);
    if (!points) return;
    letGoLine(e);
    endChange(e);
    beginChange(e);
    dnd::WorldPaint& m = e.map.paint;
    const bool square = e.line >= 0 && dnd::isSquare(m.paths[static_cast<std::size_t>(e.line)].kind);
    const std::size_t least = e.region >= 0 || square ? 3 : 2;
    if (!whole && e.gate >= 0 && e.line >= 0) {
        auto& gates = m.paths[static_cast<std::size_t>(e.line)].gates;
        if (e.gate < static_cast<int>(gates.size())) gates.erase(gates.begin() + e.gate);
    } else if (!whole && e.point >= 0 && points->size() > least) {
        const bool ring = e.line >= 0 && points->size() > 3 && points->front() == points->back();
        const auto last = static_cast<int>(points->size()) - 1;
        if (ring && (e.point == 0 || e.point == last)) { // its first point is its last one too
            points->pop_back();
            points->erase(points->begin());
            points->push_back(points->front());
        } else
            points->erase(points->begin() + e.point);
    } else {
        if (e.region >= 0)
            m.regions.erase(m.regions.begin() + e.region);
        else {
            m.paths.erase(m.paths.begin() + e.line);
        }
        e.line = e.region = -1;
    }
    e.point = e.gate = -1;
    endChange(e);
}

bool lineKeys(State& s) {
    Editor& e = s.ed;
    if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
        if (s.lineKind >= 0) {
            if (!e.draft.empty()) undoStep(s);
        } else
            deleteLine(s, false);
    }
    if (e.line >= 0 && e.lineGrab == Grab::None)
        if (const bool less = ImGui::IsKeyPressed(ImGuiKey_LeftBracket);
            less || ImGui::IsKeyPressed(ImGuiKey_RightBracket)) {
            beginChange(e);
            dnd::MapPath& p = e.map.paint.paths[static_cast<std::size_t>(e.line)];
            for (double* w : {&p.width, &p.widthEnd})
                *w = std::clamp(*w * (less ? 1 / 1.15 : 1.15), dnd::kThinnestPath, dnd::kWidestPath);
            endChange(e);
        }
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return false;
    if (!e.draft.empty())
        clearDraft(e);
    else if (e.lineGrab != Grab::None) { // back to how it was
        e.map.paint.paths = e.beforePaths;
        e.map.paint.regions = e.beforeRegions;
        e.point = e.gate = -1;
        letGoLine(e);
    } else if (s.addGate)
        s.addGate = false;
    else if (s.lineKind >= 0)
        s.lineKind = -1;
    else if (e.line >= 0 || e.region >= 0)
        chooseLine(s, -1);
    else
        return false;
    return true;
}

} // namespace MyApp::mm
