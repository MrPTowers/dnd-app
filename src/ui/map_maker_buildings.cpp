// The buildings of a city map (#263): rows along a street or a drawn line, and filled blocks. What a click would place
// is shown first. Single buildings are stamps (map_maker_stamps.cpp), and so are these once they're placed.

#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace MyApp::mm {

namespace {

constexpr float kTurnBy = 15; // degrees

dnd::HouseMix mixOf(State& s) {
    fillNeighborhoods(s);
    const auto n = static_cast<std::size_t>(s.neighborhood);
    dnd::HouseMix mix;
    mix.gap = static_cast<double>(s.gaps[n]);
    const auto often = [](const std::vector<std::pair<std::string, double>>& kinds, const std::string& id) {
        const auto it = std::find_if(kinds.begin(), kinds.end(), [&](const auto& k) { return k.first == id; });
        return it == kinds.end() ? 0.0 : it->second;
    };
    for (const std::string& id : s.ticked[n]) {
        const double usual = often(dnd::neighborhoods()[n].kinds, id);
        mix.kinds.emplace_back(id, usual > 0 ? usual : often(dnd::rowKinds(), id));
    }
    return mix;
}

// The ghosts, worked out again only when something about them changed.
template <class Work>
const std::vector<dnd::MapStamp>& ghosts(State& s, const std::string& what, const dnd::MapPoints& points,
                                         const Work& work) {
    const dnd::WorldPaint& m = s.ed.map.paint;
    const dnd::HouseMix mix = mixOf(s);
    const dnd::TownView view{m.townUnit * static_cast<double>(s.buildSize), m.above};
    std::string of = what;
    const auto add = [&](double v) { of.append("|").append(std::to_string(v)); };
    for (const double v : {view.unit, static_cast<double>(m.above), static_cast<double>(s.houseSeed), mix.gap}) add(v);
    for (const auto& [id, often] : mix.kinds) of.append("|").append(id);
    for (const auto& p : points) add(p.first), add(p.second);
    if (of != s.ghostsOf) {
        s.ghosts = work(mix, view);
        for (dnd::MapStamp& g : s.ghosts)
            if (const auto it = s.stampColors.find(g.id); it != s.stampColors.end()) g.color = it->second;
        s.ghostsOf = of;
    }
    return s.ghosts;
}

const std::vector<dnd::MapStamp>& rowGhosts(State& s, const std::vector<std::pair<dnd::MapPoints, int>>& fronts) {
    dnd::MapPoints all;
    for (const auto& [line, side] : fronts) {
        all.insert(all.end(), line.begin(), line.end());
        all.emplace_back(side, side);
    }
    return ghosts(s, "row", all, [&](const dnd::HouseMix& mix, const dnd::TownView& view) {
        std::vector<dnd::MapStamp> out;
        std::uint32_t seed = s.houseSeed;
        for (const auto& [line, side] : fronts) {
            const auto row = dnd::houseRow(line, side, mix, view, seed);
            out.insert(out.end(), row.begin(), row.end());
            seed += 7919; // the other side isn't the same
        }
        return out;
    });
}

const std::vector<dnd::MapStamp>& blockGhosts(State& s, const dnd::MapPoints& outline) {
    return ghosts(s, "block" + std::to_string(static_cast<int>(s.fill)), outline,
                  [&](const dnd::HouseMix& mix, const dnd::TownView& view) {
                      return dnd::houseBlock(outline, s.fill, mix, view, s.houseSeed);
                  });
}

// The ground each would stand on, its front marked; and with `pictures` the buildings themselves.
void drawGhosts(State& s, const View& v, const std::vector<dnd::MapStamp>& all, bool pictures) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 accent = ImGui::GetColorU32(palette().accent);
    for (const dnd::MapStamp& g : all) {
        const auto ground = dnd::groundOf(g, s.ed.map.paint.above);
        ImVec2 at[4];
        for (std::size_t i = 0; i < 4; ++i) at[i] = v.at(ground[i].first, ground[i].second);
        dl->AddConvexPolyFilled(at, 4, IM_COL32(255, 255, 255, pictures ? 40 : 90));
        dl->AddPolyline(at, 4, IM_COL32(0, 0, 0, 150), ImDrawFlags_Closed, 1.0f);
        dl->AddLine(at[2], at[3], accent, 2.5f);
    }
    if (!pictures) return;
    for (const std::size_t i : dnd::stampOrder(all)) drawStamp(s, v, all[i], 200);
}

void place(State& s, const std::vector<dnd::MapStamp>& all) {
    if (all.empty()) return;
    Editor& e = s.ed;
    e.chosen.clear();
    beginChange(e);
    e.map.stamps.insert(e.map.stamps.end(), all.begin(), all.end());
    endChange(e);
    ++s.houseSeed;
}

bool nothingTicked(State& s) {
    fillNeighborhoods(s);
    return s.ticked[static_cast<std::size_t>(s.neighborhood)].empty();
}

std::vector<std::pair<dnd::MapPoints, int>> frontsAlong(const State& s, const dnd::StreetSide& at, double from,
                                                        double to) {
    const dnd::WorldPaint& m = s.ed.map.paint;
    const dnd::MapPath& p = m.paths[at.path];
    const dnd::TownView view{m.townUnit * static_cast<double>(s.buildSize), m.above};
    std::vector<std::pair<dnd::MapPoints, int>> out = {{dnd::rowBeside(p, at.side, from, to, view), at.side}};
    if (s.rowBoth && !dnd::isSquare(p.kind)) out.emplace_back(dnd::rowBeside(p, -at.side, from, to, view), -at.side);
    return out;
}

void rowAlongStreet(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const auto& paths = e.map.paint.paths;
    const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    if (e.rowPath >= static_cast<int>(paths.size())) e.rowPath = -1;
    if (e.rowPath >= 0) { // drawn out along the street, or only clicked
        const dnd::MapPath& p = paths[static_cast<std::size_t>(e.rowPath)];
        const double to = std::clamp(static_cast<double>(dnd::nearPath(p, x, y).along), e.row.from, e.row.to);
        const bool part = std::fabs(to - e.row.along) * static_cast<double>(v.k) > 10;
        const auto fronts = part ? frontsAlong(s, e.row, e.row.along, to) : frontsAlong(s, e.row, e.row.from, e.row.to);
        const std::vector<dnd::MapStamp>& row = rowGhosts(s, fronts);
        if (down) {
            drawGhosts(s, v, row, true);
            return;
        }
        place(s, row);
        e.rowPath = -1;
        return;
    }
    if (!hovered) return;
    const auto at = dnd::streetSide(paths, x, y, std::max(static_cast<double>(24 / v.k), e.map.paint.townUnit * 30));
    if (!at) {
        ui::ShowTooltip("Point at the side of a street, a square or a canal");
        return;
    }
    drawGhosts(s, v, rowGhosts(s, frontsAlong(s, *at, at->from, at->to)), true);
    if (pressed) {
        e.rowPath = static_cast<int>(at->path);
        e.row = *at;
    }
}

} // namespace

void fillNeighborhoods(State& s) {
    if (!s.ticked.empty()) return;
    for (const dnd::Neighborhood& n : dnd::neighborhoods()) {
        auto& ids = s.ticked.emplace_back();
        for (const auto& [id, often] : n.kinds) ids.push_back(id);
        s.gaps.push_back(static_cast<float>(n.gap));
    }
}

void chooseBuild(State& s, State::Build build) {
    const auto selects = [](State::Build b) { return b == State::Build::Single || b == State::Build::List; };
    if (!selects(build) || !selects(s.build)) s.ed.chosen.clear();
    s.build = build;
    s.stampId.clear();
    s.ed.rowPath = -1;
    letGoDraft(s.ed);
}

void buildingsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    if (s.build == State::Build::Single || s.build == State::Build::List) {
        letGoDraft(e);
        stampsWithMouse(s, v, hovered, pressed, down);
        return;
    }
    letGo(e);
    if (nothingTicked(s)) {
        if (hovered) ui::ShowTooltip("Tick one or more buildings in the list");
        return;
    }
    if (s.build == State::Build::Rows && !s.rowLine) {
        letGoDraft(e);
        rowAlongStreet(s, v, hovered, pressed, down);
        return;
    }
    e.rowPath = -1;
    DraftStyle style;
    dnd::MapPoints shown;
    if (s.build == State::Build::Blocks) {
        style.around = style.straight = true;
        style.finish = [&](const dnd::MapPoints& outline) { place(s, blockGhosts(s, outline)); };
        shown = drawDraft(s, v, hovered, pressed, down, style);
        if (shown.size() > 3 && shown.back() == shown.front()) shown.pop_back();
        if (shown.size() >= 3) drawGhosts(s, v, blockGhosts(s, shown), false);
        return;
    }
    const auto fronts = [&](const dnd::MapPoints& points) {
        dnd::MapPoints line;
        for (const dnd::PathSpot& p : dnd::pathCurve(points))
            line.emplace_back(static_cast<double>(p.x), static_cast<double>(p.y));
        const int side = s.rowLeft ? -1 : 1;
        std::vector<std::pair<dnd::MapPoints, int>> out = {{line, side}};
        if (s.rowBoth) out.emplace_back(line, -side);
        return out;
    };
    style.finish = [&](const dnd::MapPoints& points) { place(s, rowGhosts(s, fronts(points))); };
    shown = drawDraft(s, v, hovered, pressed, down, style);
    if (shown.size() >= 2) drawGhosts(s, v, rowGhosts(s, fronts(shown)), false);
}

bool buildingKeys(State& s) {
    Editor& e = s.ed;
    const bool shift = ImGui::GetIO().KeyShift;
    if (s.build == State::Build::Single || s.build == State::Build::List) {
        if (ImGui::IsKeyPressed(ImGuiKey_R) && !ImGui::GetIO().KeyCtrl) {
            const float by = shift ? -kTurnBy : kTurnBy;
            if (!s.stampId.empty())
                s.buildTurn = std::remainder(s.buildTurn + by, 360.0f);
            else if (!e.chosen.empty() && !e.changing) {
                const auto middle = middleOf(e.map.stamps, e.chosen);
                forEachChosen(e, [&](dnd::MapStamp& m) {
                    dnd::turnStamp(m, static_cast<double>(by) * 3.14159265358979 / 180, middle.first, middle.second,
                                   turnsOnGround(e));
                });
            }
        }
        return stampKeys(s);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_R, false) && !ImGui::GetIO().KeyCtrl) ++s.houseSeed;
    if (s.build == State::Build::Rows && s.rowLine && ImGui::IsKeyPressed(ImGuiKey_X, false)) s.rowLeft = !s.rowLeft;
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !e.draft.empty()) undoStep(s);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) s.buildSize = std::max(0.25f, s.buildSize / 1.1f);
    if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) s.buildSize = std::min(4.0f, s.buildSize * 1.1f);
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return false;
    if (e.rowPath >= 0)
        e.rowPath = -1;
    else if (!e.draft.empty())
        letGoDraft(e);
    else
        chooseBuild(s, State::Build::Single);
    return true;
}

} // namespace MyApp::mm
