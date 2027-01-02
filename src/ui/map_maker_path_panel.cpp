// The map maker's options for paths and regions (#262): what to draw, and the selected one's width, colors and name.

#include "core/folder_layout.h"
#include "core/text.h"
#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>

namespace MyApp::mm {

namespace {

using Kind = dnd::PathKind;

// Small pictures of every kind and of a region, beside each other in one texture.
constexpr int kTiles = dnd::kPathKinds + 1, kTileW = 120, kTileH = 72;

const Texture& tilePictures(State& s) {
    const dnd::PaintLook look = s.ed.map.paint.look;
    const bool city = isCity(s), above = s.ed.map.paint.above;
    const int which = look == dnd::PaintLook::Ink ? 1 : 0, of = city ? 1 + above : 0;
    Texture& t = s.pathSamples[which];
    if (t.valid() && s.pathSamplesOf[which] == of) return t;
    s.pathSamplesOf[which] = of;
    if (!t.valid()) t = CreateDrawnTexture(kTileW * kTiles, kTileH, 1);
    constexpr int kAround = 80; // so that no edge shows
    for (int i = 0; i < kTiles; ++i) {
        dnd::WorldPaint m = dnd::newWorldPaint(kTileW + 2 * kAround, kTileH + 2 * kAround, 7);
        m.look = look;
        m.above = above;
        if (city) m.townUnit = 2;
        if (i != static_cast<int>(Kind::SeaRoute)) m.land.assign(m.land.size(), 255);
        const double x = kAround, y = kAround;
        if (i < dnd::kPathKinds) {
            dnd::MapPath p = dnd::newPath(static_cast<Kind>(i));
            p.points = {{x - 30, y + 60}, {x + 36, y + 26}, {x + 80, y + 48}, {x + 150, y + 14}};
            if (p.kind == Kind::Wall) p.points = {{x + 12, y + 50}, {x + 60, y + 34}, {x + 108, y + 52}};
            if (dnd::isSquare(p.kind))
                p.points = {{x + 14, y + 12}, {x + 104, y + 8}, {x + 108, y + 60}, {x + 18, y + 64}};
            if (city) p.width = p.widthEnd = std::min(30.0, dnd::townWidth(p.kind, 2));
            m.paths.push_back(p);
        } else {
            dnd::MapRegion g;
            g.points = {{x + 14, y + 12}, {x + 70, y + 8}, {x + 108, y + 24}, {x + 100, y + 62}, {x + 24, y + 60}};
            g.reach = 26;
            m.regions.push_back(g);
        }
        UpdateDrawnTexture(t, 0, i * kTileW, 0, kTileW, kTileH,
                           dnd::drawWorldPaint(m, {kAround, kAround, kTileW, kTileH}, 1).data());
    }
    return t;
}

const char* tileName(const State& s, int kind) {
    if (kind < dnd::kPathKinds) return dnd::pathKind(static_cast<Kind>(kind)).name;
    return isCity(s) ? "District" : "Region";
}

// What the open tool draws: city maps have their streets apart from the rest.
std::vector<int> kindsOf(const State& s) {
    std::vector<int> out;
    const auto add = [&](std::initializer_list<Kind> kinds) {
        for (const Kind k : kinds) out.push_back(static_cast<int>(k));
    };
    if (s.tool == Tool::Streets) {
        add({Kind::PavedStreet, Kind::DirtStreet, Kind::Alley, Kind::CobbleSquare, Kind::FlagstoneSquare, Kind::Canal});
        return out;
    }
    if (isCity(s))
        add({Kind::River, Kind::Wall, Kind::Trail, Kind::DashedBorder, Kind::DottedBorder});
    else
        for (int i = 0; i < dnd::kWorldPathKinds; ++i) out.push_back(i);
    out.push_back(dnd::kPathKinds);
    return out;
}

void drawKinds(State& s) {
    const Palette& p = palette();
    const Texture& pictures = tilePictures(s);
    const float gap = Px(ds::kSpace2), w = std::floor((ImGui::GetContentRegionAvail().x - 2 * gap) / 3),
                h = std::floor(w * kTileH / kTileW), line = ImGui::GetFontSize() * ds::kTextCaption;
    const std::vector<int> kinds = kindsOf(s);
    for (std::size_t n = 0; n < kinds.size(); ++n) {
        const int kind = kinds[n];
        if (n % 3) ImGui::SameLine(0, gap);
        ImGui::PushID(kind);
        const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
        const bool clicked = ImGui::InvisibleButton("##kind", ImVec2(w, h + line * 2 + 2));
        const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused(), on = s.lineKind == kind;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddImageRounded(ImTextureRef(pictures.id), at, end, ImVec2(static_cast<float>(kind) / kTiles, 0),
                            ImVec2(static_cast<float>(kind + 1) / kTiles, 1), IM_COL32_WHITE, Px(ds::kRadiusSm));
        if (on || over)
            dl->AddRect(at, end, ImGui::GetColorU32(on ? p.accent : p.borderStrong), Px(ds::kRadiusSm), 0,
                        on ? 3.0f : 1.5f);
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * ds::kTextCaption);
        // On two lines when one is too short.
        std::string rest = tileName(s, kind), first;
        if (const auto space = rest.find(' ');
            space != std::string::npos && ImGui::CalcTextSize(tileName(s, kind)).x > w) {
            first = rest.substr(0, space);
            rest.erase(0, space + 1);
        }
        bool cut = false;
        float y = end.y + 1;
        for (const std::string& part : {first, rest}) {
            if (part.empty()) continue;
            const float wide = std::min(w, ImGui::CalcTextSize(part.c_str()).x);
            cut |= ui::DrawFittedText(dl, ImVec2(at.x + (w - wide) / 2, y), at.x + w,
                                      ImGui::GetColorU32(on ? p.text : p.textMuted), part.c_str());
            y += line;
        }
        ImGui::PopFont();
        if (cut) ui::Tooltip(tileName(s, kind));
        if (clicked) {
            letGoDraft(s.ed);
            chooseLine(s, -1);
            s.lineKind = on ? -1 : kind;
        }
        ImGui::PopID();
    }
}

template <class Set>
void change(Editor& e, const Set& set) {
    const bool within = e.changing;
    beginChange(e);
    set();
    if (!within) endChange(e);
}

void widthSlider(State& s, const char* label, const char* id, double& width) {
    Editor& e = s.ed;
    if (isCity(s)) { // in the map's own feet or meters
        const double per = e.map.scale.unitsPerPixel;
        asOneStep(e, [&] {
            auto shown = static_cast<float>(width * per);
            if (slider(label, id, &shown, static_cast<float>(dnd::kThinnestPath * per),
                       static_cast<float>(dnd::kWidestPath * per), ("%.1f " + e.map.scale.unit).c_str(),
                       ImGuiSliderFlags_Logarithmic)) {
                beginChange(e);
                width = std::clamp(static_cast<double>(shown) / per, dnd::kThinnestPath, dnd::kWidestPath);
            }
        });
        return;
    }
    asOneStep(e, [&] {
        auto shown = static_cast<float>(width);
        if (slider(label, id, &shown, static_cast<float>(dnd::kThinnestPath), static_cast<float>(dnd::kWidestPath),
                   "%.1f px", ImGuiSliderFlags_Logarithmic)) {
            beginChange(e);
            width = static_cast<double>(shown);
        }
    });
}

void drawPath(State& s) {
    Editor& e = s.ed;
    dnd::MapPath& p = e.map.paint.paths[static_cast<std::size_t>(e.line)];
    ImGui::PushID(e.line);
    // One kind can become another that's like it.
    const std::vector<Kind> like = isCity(s) && p.kind == Kind::Trail ? std::vector<Kind>{p.kind}
                                   : p.kind <= Kind::Trail && p.kind != Kind::River
                                       ? std::vector<Kind>{Kind::MainRoad, Kind::DirtRoad, Kind::Trail}
                                   : p.kind == Kind::DashedBorder || p.kind == Kind::DottedBorder
                                       ? std::vector<Kind>{Kind::DashedBorder, Kind::DottedBorder}
                                   : p.kind == Kind::PavedStreet || p.kind == Kind::DirtStreet || p.kind == Kind::Alley
                                       ? std::vector<Kind>{Kind::PavedStreet, Kind::DirtStreet, Kind::Alley}
                                   : dnd::isSquare(p.kind)
                                       ? std::vector<Kind>{Kind::CobbleSquare, Kind::FlagstoneSquare}
                                       : std::vector<Kind>{p.kind};
    if (like.size() > 1) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##kind", dnd::pathKind(p.kind).name)) {
            for (const Kind k : like)
                if (ui::Selectable(dnd::pathKind(k).name, k == p.kind))
                    change(e, [&] {
                        const auto usual = [&](Kind of) {
                            return isCity(s) ? dnd::townWidth(of, e.map.paint.townUnit) : dnd::pathKind(of).width;
                        };
                        const double by = p.width / usual(p.kind);
                        p.kind = k;
                        p.width = p.widthEnd = std::clamp(usual(k) * by, dnd::kThinnestPath, dnd::kWidestPath);
                    });
            ImGui::EndCombo();
        }
    } else
        ImGui::TextUnformatted(dnd::pathKind(p.kind).name);
    if (p.kind == Kind::River) {
        widthSlider(s, "Width at its source", "##width", p.width);
        widthSlider(s, "Width at its mouth", "##widthend", p.widthEnd);
        if (ui::Button(ICON_FA_RIGHT_LEFT "  Turn it around"))
            change(e, [&] { std::reverse(p.points.begin(), p.points.end()); });
        ui::Tooltip("Makes the other end the mouth");
    } else if (!dnd::isSquare(p.kind)) {
        widthSlider(s, "Width", "##width", p.width);
        p.widthEnd = p.width;
    }
    const bool colored = p.kind == Kind::DashedBorder || p.kind == Kind::DottedBorder || p.kind == Kind::SeaRoute;
    if (colored && !(p.kind == Kind::SeaRoute && e.map.paint.look == dnd::PaintLook::Ink))
        if (std::uint32_t color = p.color; colorChoice(s, "##color", color, dnd::pathKind(p.kind).color))
            change(e, [&] { p.color = color; });
    // Rivers and roads have one of their own only when it's chosen; an ink map draws them all in ink.
    if (const std::uint32_t usual = dnd::usualPathColor(p.kind);
        usual && !isCity(s) && e.map.paint.look == dnd::PaintLook::Painted)
        if (std::uint32_t color = p.color ? p.color : usual; colorChoice(s, "##color", color, usual))
            change(e, [&] { p.color = color == usual ? 0 : color; });
    if (p.kind == Kind::Wall) {
        if (ui::Button(ICON_FA_DUNGEON "  Add a gate")) s.addGate = !s.addGate;
        ui::Tooltip("A gate where you like, without a road");
        ui::WrapText(palette().textMuted, s.addGate   ? "Click on the wall where the gate goes."
                                          : isCity(s) ? "Streets get a gate by themselves where they go through."
                                                      : "Roads get a gate by themselves where they go through.");
    }
    // The next one drawn is like the last one changed.
    dnd::MapPath& next = s.nextPaths[static_cast<std::size_t>(p.kind)];
    next.width = p.width, next.widthEnd = p.widthEnd, next.color = p.color;

    ImGui::Spacing();
    const auto kind = static_cast<int>(p.kind);
    const bool more = ui::Button(ICON_FA_PLUS "  Draw another");
    ui::FlowSameLine(ImGui::GetFrameHeight(), Px(ds::kSpace1));
    const bool gone = ui::IconButton(ICON_FA_TRASH, "Delete it all");
    ui::FlowSameLine(ImGui::GetFontSize(), Px(ds::kSpace1));
    ui::HelpMarker(
        "Drag a round handle to bend it, a small pale one to add a point, or the line itself to move it all. "
        "Del removes the point you clicked last. The marks above its crossings switch bridges, fords and "
        "gates off and on.");
    ImGui::PopID();
    if (more) {
        chooseLine(s, -1);
        s.lineKind = kind;
    } else if (gone)
        deleteLine(s, true);
}

void addName(State& s) {
    Editor& e = s.ed;
    const dnd::MapRegion& g = e.map.paint.regions[static_cast<std::size_t>(e.region)];
    dnd::MapLabel l = dnd::newLabel("region");
    l.text = dnd::trim(g.name);
    l.note = g.note;
    std::tie(l.x, l.y) = dnd::regionMiddle(g.points);
    // No wider than the region.
    double x0 = 1e9, x1 = -1e9;
    for (const auto& p : g.points) x0 = std::min(x0, p.first), x1 = std::max(x1, p.first);
    const double wide = dnd::labelLine(l).long_, room = (x1 - x0) * 0.6;
    if (wide > room) l.size = std::max(dnd::kSmallestLabel, l.size * room / wide);
    change(e, [&] { e.map.labels.push_back(l); });
    chooseLine(s, -1);
    s.tool = Tool::Labels; // to bend it or move it
    chooseLabel(s, static_cast<int>(e.map.labels.size()) - 1);
}

void drawRegion(State& s) {
    Editor& e = s.ed;
    auto& all = e.map.paint.regions;
    dnd::MapRegion& g = all[static_cast<std::size_t>(e.region)];
    ImGui::PushID(1000 + e.region);
    const std::string was = g.name;
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool edited = ImGui::InputTextWithHint("##name", "Its name", &g.name);
    if (ImGui::IsItemActivated() || (edited && !e.changing)) { // the step begins with what was there
        const std::string now = std::exchange(g.name, was);
        beginChange(e);
        g.name = now;
    }
    if (ImGui::IsItemDeactivated()) endChange(e);
    ImGui::BeginDisabled(dnd::trim(g.name).empty());
    const bool name = ui::Button(ICON_FA_FONT "  Write it on the map");
    ImGui::EndDisabled();
    ui::Tooltip("Adds a label with its name in the middle of it");
    if (std::uint32_t color = g.color; colorChoice(s, "##color", color, dnd::MapRegion{}.color))
        change(e, [&] { g.color = color; });
    asOneStep(e, [&] {
        auto strength = static_cast<float>(g.strength * 100);
        if (slider("Strength", "##strength", &strength, 5, 100, "%.0f%%")) {
            beginChange(e);
            g.strength = static_cast<double>(strength) / 100;
        }
    });
    asOneStep(e, [&] {
        auto reach = static_cast<float>(g.reach);
        if (slider("How far in", "##reach", &reach, static_cast<float>(dnd::kLeastGlow),
                   static_cast<float>(dnd::kMostGlow), "%.0f px")) {
            beginChange(e);
            g.reach = static_cast<double>(reach);
        }
    });
    bool land = g.onLand;
    if (ui::CheckboxWrapped("Keep it to land", &land, ImGui::GetFrameHeight())) change(e, [&] { g.onLand = land; });
    ui::Tooltip("It stops at the coast and follows it, so a rough outline out at sea is enough");

    ui::SectionLabel("Its note");
    std::string note = g.note;
    NotePickerOptions fits;
    fits.types = isCity(s) ? std::vector<std::string>{"district"}
                           : std::vector<std::string>{"region", "nation", "landmass", "natural-feature"};
    fits.name = g.name;
    fits.in = [&s, &g] {
        double x = 0, y = 0;
        for (const auto& [px, py] : g.points) x += px, y += py;
        const double n = std::max<double>(1, static_cast<double>(g.points.size()));
        return noteAround(s, x / n, y / n, &g);
    };
    if (noteChoice(s, "##note", note, fits)) change(e, [&] { g.note = note; });
    ui::Tooltip("With a name and a note it becomes a place on the map when you publish it");
    s.nextRegion.strength = g.strength, s.nextRegion.reach = g.reach, s.nextRegion.onLand = g.onLand;

    ImGui::Spacing();
    const bool more = ui::Button(ICON_FA_PLUS "  Draw another");
    ui::FlowSameLine(ImGui::GetFrameHeight(), Px(ds::kSpace1));
    ImGui::BeginDisabled(e.region + 1 == static_cast<int>(all.size()));
    const bool front = ui::IconButton(ICON_FA_ARROW_UP, "Over the other regions, where they overlap");
    ImGui::EndDisabled();
    ui::FlowSameLine(ImGui::GetFrameHeight(), Px(ds::kSpace1));
    const bool gone = ui::IconButton(ICON_FA_TRASH, "Delete it all");
    ui::FlowSameLine(ImGui::GetFontSize(), Px(ds::kSpace1));
    ui::HelpMarker(
        "Drag a round handle to change its shape, a small pale one to add a point, or its edge to move it all. "
        "Del removes the point you clicked last.");
    ImGui::PopID();
    if (name)
        addName(s);
    else if (more) {
        chooseLine(s, -1);
        s.lineKind = dnd::kPathKinds;
    } else if (front) {
        change(e, [&] { std::rotate(all.begin() + e.region, all.begin() + e.region + 1, all.end()); });
        e.region = static_cast<int>(all.size()) - 1;
    } else if (gone)
        deleteLine(s, true);
}

} // namespace

const dnd::VaultNote* noteCalled(const State& s, const std::string& name) {
    const auto& map = s.ed.map;
    const auto id = map.noteIds.find(name);
    return vaultStore().index().follow(
        {dnd::LinkPlace::WorldMap, dnd::LinkKind::Note, name, id == map.noteIds.end() ? "" : id->second},
        map.note.empty() ? s.ed.rel : map.note);
}

// The town a city map is of, or what a place on a world map is in: the smallest region with a note around it, or else
// the landmass, when the map has a label for just one.
const dnd::VaultNote* noteAround(const State& s, double x, double y, const dnd::MapRegion* self) {
    const auto& map = s.ed.map;
    if (isCity(s)) return map.town.empty() ? nullptr : noteCalled(s, map.town);
    const dnd::VaultNote* found = nullptr;
    double least = 0;
    for (const auto& g : map.paint.regions) {
        if (&g == self || g.note.empty() || !dnd::insideRegion(g.points, x, y)) continue;
        double twice = 0; // its area
        for (std::size_t i = 0, last = g.points.size() - 1; i < g.points.size(); last = i++)
            twice += g.points[last].first * g.points[i].second - g.points[i].first * g.points[last].second;
        const dnd::VaultNote* note = noteCalled(s, g.note);
        if (note && (!found || std::abs(twice) < least)) found = note, least = std::abs(twice);
    }
    if (found) return found;
    for (const auto& l : map.labels) {
        const dnd::VaultNote* note = l.note.empty() ? nullptr : noteCalled(s, l.note);
        if (!note || dnd::FolderLayout::typeOf(*note) != "landmass" || note == found) continue;
        if (found) return nullptr;
        found = note;
    }
    return found;
}

bool noteChoice(State& s, const char* id, std::string& note, NotePickerOptions options) {
    options.placed = nullptr;
    return NotePicker(id, note, note.empty() ? nullptr : noteCalled(s, note), options);
}

void drawPathPanel(State& s) {
    Editor& e = s.ed;
    if (e.line >= static_cast<int>(e.map.paint.paths.size())) e.line = -1;
    if (e.region >= static_cast<int>(e.map.paint.regions.size())) e.region = -1;
    ui::SectionLabel(s.tool == Tool::Streets ? "Draw streets and squares"
                     : isCity(s)             ? "Draw a path or a district"
                                             : "Draw a path or a region");
    drawKinds(s);
    const Palette& p = palette();
    if (s.lineKind >= 0) {
        const bool region = s.lineKind == dnd::kPathKinds;
        const auto kind = region ? Kind::DashedBorder : static_cast<Kind>(s.lineKind);
        ui::WrapText(p.textMuted,
                     region || dnd::isSquare(kind)
                         ? "Click point by point around it, or hold the button and draw. It's done when you come back "
                           "to the start, or press Enter."
                     : kind == Kind::River
                         ? "Click point by point from its source to its mouth, or hold the button and draw. A double "
                           "click or Enter ends it."
                         : "Click point by point, or hold the button and draw. A double click or Enter ends it.");
        if (kind == Kind::River)
            ui::WrapText(p.textMuted, "Its ends join a coast or a river that's near. Hold Alt to stop that.");
        else if (kind == Kind::Wall)
            ui::WrapText(p.textMuted, "Click the first point again to close it around a town.");
        else if (kind == Kind::Canal)
            ui::WrapText(p.textMuted,
                         "Its ends join water that's near. Streets that cross it get a bridge. Hold Alt to "
                         "stop the joining.");
        else if (isCity(s) && dnd::isWay(kind))
            ui::WrapText(p.textMuted, "Its ends join streets and squares that are near. Hold Alt to stop that.");
        else if (dnd::isSquare(kind))
            ui::WrapText(p.textMuted, "Its corners stay sharp, and streets that touch it open into it.");
        ui::WrapText(p.textMuted, "Ctrl+Z takes back the last part, and Esc all of it.");
    } else if (e.line >= 0) {
        const Kind kind = e.map.paint.paths[static_cast<std::size_t>(e.line)].kind;
        ui::SectionLabel(dnd::isSquare(kind)             ? "Selected square"
                         : dnd::isWay(kind) && isCity(s) ? "Selected street"
                                                         : "Selected path");
        drawPath(s);
    } else if (e.region >= 0) {
        ui::SectionLabel(isCity(s) ? "Selected district" : "Selected region");
        drawRegion(s);
    } else
        ui::WrapText(p.textMuted, s.tool == Tool::Streets
                                      ? "Choose what to draw, or click a street or a square on the map to change it."
                                  : isCity(s)
                                      ? "Choose what to draw, or click a path or a district on the map to change it."
                                      : "Choose what to draw, or click a path or a region on the map to change it.");
}

} // namespace MyApp::mm
