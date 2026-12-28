// Route on a map: the map canvas (zoom, pan, clicks for scale points, waypoints and places, the drawn routes).

#include "ui/map_route_internal.h"

#include "core/calendar.h"
#include "core/campaign.h"  // safeNoteName
#include "core/fivetools.h" // readTextFile
#include "core/map_route.h"
#include "core/note.h"
#include "core/rng.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/app_state.h"
#include "ui/campaign_store.h"
#include "ui/shortcuts.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp::mr {

// The map with zoom (wheel), pan (right/middle drag) and clicks for points.
void DrawCanvas(MapRouteState& s, const ImVec2& size) {
    const Palette& p = palette();
    const Texture tex = LoadTexture(s.path);
    if (!tex.valid()) {
        ImGui::TextColored(p.warning, ICON_FA_TRIANGLE_EXCLAMATION "  Couldn't open this image.");
        return;
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##canvas", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool canvasHovered = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();
    const float texW = static_cast<float>(tex.width), texH = static_cast<float>(tex.height);
    s.autoTerrainCell = std::max(8, static_cast<int>(std::lround(std::min(texW, texH) / 60.0)));
    // Shows the image area x0..x1, y0..y1 (image pixels) as large as fits, centered.
    auto fit = [&](double x0, double y0, double x1, double y1) {
        const double w = std::max(x1 - x0, 1.0), h = std::max(y1 - y0, 1.0);
        s.zoom = std::clamp(static_cast<float>(std::min(size.x / w, size.y / h)), 0.02f, 20.0f);
        s.offset = ImVec2(size.x * 0.5f - static_cast<float>((x0 + x1) * 0.5) * s.zoom,
                          size.y * 0.5f - static_cast<float>((y0 + y1) * 0.5) * s.zoom);
    };
    if (s.fitRoute && s.route.size() >= 2) {
        double x0 = s.route[0].x, y0 = s.route[0].y, x1 = x0, y1 = y0;
        for (const auto& pt : s.route) {
            x0 = std::min(x0, pt.x);
            y0 = std::min(y0, pt.y);
            x1 = std::max(x1, pt.x);
            y1 = std::max(y1, pt.y);
        }
        const double margin = std::max(x1 - x0, y1 - y0) * 0.1 + 20.0;
        fit(x0 - margin, y0 - margin, x1 + margin, y1 + margin);
    } else if (s.fitRoute || s.zoom <= 0.0f) {
        fit(0, 0, texW, texH);
    }
    s.fitRoute = false;

    // Keyboard (while this window is focused): arrows / WASD pan, +/- zoom, F fits the route.
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput && !io.KeyCtrl) {
        const float step = 700.0f * io.DeltaTime;
        if (ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_A)) s.offset.x += step;
        if (ImGui::IsKeyDown(ImGuiKey_RightArrow) || ImGui::IsKeyDown(ImGuiKey_D)) s.offset.x -= step;
        if (ImGui::IsKeyDown(ImGuiKey_UpArrow) || ImGui::IsKeyDown(ImGuiKey_W)) s.offset.y += step;
        if (ImGui::IsKeyDown(ImGuiKey_DownArrow) || ImGui::IsKeyDown(ImGuiKey_S)) s.offset.y -= step;
        float zoomBy = 1.0f;
        if (ShortcutKeyPressed("route.zoomIn", true) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) zoomBy = 1.25f;
        if (ShortcutKeyPressed("route.zoomOut", true) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)) zoomBy = 0.8f;
        if (zoomBy != 1.0f) { // around the middle of the canvas
            const ImVec2 mid(size.x * 0.5f, size.y * 0.5f);
            const ImVec2 at((mid.x - s.offset.x) / s.zoom, (mid.y - s.offset.y) / s.zoom);
            s.zoom = std::clamp(s.zoom * zoomBy, 0.02f, 20.0f);
            s.offset = ImVec2(mid.x - at.x * s.zoom, mid.y - at.y * s.zoom);
        }
        if (ShortcutKeyPressed("route.fit")) s.fitRoute = true;
    }

    // Minimap (bottom-right) when the map is bigger than the canvas: click or drag to move there.
    const bool showMinimap = texW * s.zoom > size.x + 1.0f || texH * s.zoom > size.y + 1.0f;
    float mmW = std::min(180.0f, size.x * 0.25f), mmH = mmW * texH / texW;
    if (mmH > size.y * 0.3f) {
        mmH = size.y * 0.3f;
        mmW = mmH * texW / texH;
    }
    const ImVec2 mmMin(origin.x + size.x - mmW - 8.0f, origin.y + size.y - mmH - 8.0f);
    const ImVec2 mmMax(mmMin.x + mmW, mmMin.y + mmH);
    const bool inMinimap = showMinimap && canvasHovered && io.MousePos.x >= mmMin.x && io.MousePos.x <= mmMax.x &&
                           io.MousePos.y >= mmMin.y && io.MousePos.y <= mmMax.y;
    if (inMinimap && ImGui::IsItemClicked(ImGuiMouseButton_Left)) s.minimapDrag = true;
    if (s.minimapDrag) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const float ix = std::clamp((io.MousePos.x - mmMin.x) / mmW, 0.0f, 1.0f) * texW;
            const float iy = std::clamp((io.MousePos.y - mmMin.y) / mmH, 0.0f, 1.0f) * texH;
            s.offset = ImVec2(size.x * 0.5f - ix * s.zoom, size.y * 0.5f - iy * s.zoom);
        } else {
            s.minimapDrag = false;
        }
    }
    const bool hovered = canvasHovered && !inMinimap && !s.minimapDrag;
    const ImVec2 mouse(io.MousePos.x - origin.x, io.MousePos.y - origin.y);
    if (hovered && io.MouseWheel != 0.0f) { // zoom around the cursor
        const ImVec2 at((mouse.x - s.offset.x) / s.zoom, (mouse.y - s.offset.y) / s.zoom);
        s.zoom = std::clamp(s.zoom * std::pow(1.15f, io.MouseWheel), 0.02f, 20.0f);
        s.offset = ImVec2(mouse.x - at.x * s.zoom, mouse.y - at.y * s.zoom);
    }
    const bool canvasActive = ImGui::IsItemActive();
    if (canvasActive &&
        (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle) ||
         (s.mode == 5 && ImGui::IsMouseDragging(ImGuiMouseButton_Left)))) {
        s.offset.x += io.MouseDelta.x;
        s.offset.y += io.MouseDelta.y;
    }
    const dnd::MapPoint at{(mouse.x - s.offset.x) / s.zoom, (mouse.y - s.offset.y) / s.zoom};
    const bool onImage = at.x >= 0 && at.y >= 0 && at.x <= texW && at.y <= texH;
    const double grab = 8.0 / s.zoom; // pick radius: 8 screen pixels, in image pixels
    const bool routing = s.mode == 0;
    const int hoverPoint = routing && hovered && s.dragPoint < 0 ? dnd::nearestPoint(s.route, at, grab) : -1;
    dnd::MapPoint onLeg;
    const int hoverLeg =
        routing && hovered && s.dragPoint < 0 && hoverPoint < 0 ? dnd::nearestLeg(s.route, at, grab, &onLeg) : -1;
    const bool clickRelease = ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < 16.0f;
    // Snapping (route mode; hold Alt to place freely): places, Leaflet markers, other routes' points.
    const std::vector<SnapPoint> snaps = routing && !io.KeyAlt ? snapPoints(s, true) : std::vector<SnapPoint>{};
    const SnapPoint* snap = hovered || s.dragPoint >= 0 ? snapAt(snaps, at, 10.0 / s.zoom) : nullptr;
    const dnd::MapPoint target = snap ? snap->at : at;
    const double pinGrab = 9.0 / s.zoom;
    std::vector<dnd::MapPoint> placeSpots;
    placeSpots.reserve(s.places.places.size());
    for (const auto& pl : s.places.places) placeSpots.push_back(pl.at);
    const int hoverPlace = s.mode == 3 && hovered ? dnd::nearestPoint(placeSpots, at, pinGrab) : -1;
    // Names hidden (#484): the dot under the mouse tells its name, in any mode.
    if (s.places.hideNames && hovered && s.dragPoint < 0)
        if (const int near = dnd::nearestPoint(placeSpots, at, pinGrab); near >= 0)
            ImGui::SetTooltip("%s", s.places.places[static_cast<std::size_t>(near)].name.c_str());

    if (routing) {
        // Press on a waypoint starts dragging it; press elsewhere may become a pan.
        if (hovered && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            if (hoverPoint >= 0) {
                beginEdit(s);
                s.dragPoint = hoverPoint;
            } else {
                s.panning = true;
            }
        }
        if (s.dragPoint >= 0) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                s.route[static_cast<std::size_t>(s.dragPoint)] = {std::clamp(target.x, 0.0, static_cast<double>(texW)),
                                                                  std::clamp(target.y, 0.0, static_cast<double>(texH))};
            } else {
                if (io.MouseDragMaxDistanceSqr[0] < 16.0f) { // a click, not a move: drop the undo step
                    s.route = s.undo.back().points;
                    s.legs = s.undo.back().legs;
                    s.undo.pop_back();
                }
                s.dragPoint = -1;
            }
        } else if (s.panning) {
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                s.offset.x += io.MouseDelta.x;
                s.offset.y += io.MouseDelta.y;
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                s.panning = false;
                if (clickRelease && hovered && onImage) { // a click: insert on a leg, or add at the end
                    beginEdit(s);
                    if (hoverLeg >= 0) {
                        fitLegs(s);
                        s.legs.insert(s.legs.begin() + hoverLeg, s.legs[static_cast<std::size_t>(hoverLeg)]);
                        s.route.insert(s.route.begin() + hoverLeg + 1, snap ? target : onLeg);
                        legTerrainFromMap(s, static_cast<std::size_t>(hoverLeg));
                        legTerrainFromMap(s, static_cast<std::size_t>(hoverLeg) + 1);
                    } else {
                        s.route.push_back(target);
                        fitLegs(s);
                        if (!s.legs.empty()) legTerrainFromMap(s, s.legs.size() - 1);
                    }
                }
            }
        }
    } else if (s.mode == 4) { // paint terrain while the left button is down; save when it's let go
        if (canvasActive && ImGui::IsMouseDown(ImGuiMouseButton_Left) && onImage) {
            if (!s.stroke) { // the stroke's undo step, before its first dab
                beginTerrainEdit(s);
                s.stroke = true;
            }
            if (s.places.terrain.cell <= 0) s.places.terrain.cell = currentTerrainCell(s);
            // A brush narrower than a cell: make the grid finer to match (keeps the paint).
            if (s.brushPixels > 0 && s.brushPixels < s.places.terrain.cell)
                s.places.terrain.resample(std::max(2, s.brushPixels));
            const bool erase = s.brush >= static_cast<int>(dnd::Terrain::Count);
            s.places.terrain.paintCircle(at.x, at.y, s.brushPixels / 2.0,
                                         erase ? std::nullopt
                                               : std::optional<dnd::Terrain>(static_cast<dnd::Terrain>(s.brush)));
            s.terrainDirty = true;
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) s.stroke = false;
        if (s.terrainDirty && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            s.terrainDirty = false;
            withMapInVault(s, "Painted terrain is kept in the map's note", [](MapRouteState& st) { savePlaces(st); });
        }
    } else if (s.mode == 3) {
        if (hovered && ImGui::IsItemClicked(ImGuiMouseButton_Left) && onImage) { // edit a place, or add one
            s.placeEdit = hoverPlace;
            s.placeDraft =
                hoverPlace >= 0 ? s.places.places[static_cast<std::size_t>(hoverPlace)] : dnd::MapPlace{"", at, ""};
            s.askPlace = true;
        }
    } else if (s.mode == 5) {
        // Pan: dragging moves the map (above), clicks do nothing.
    } else if (hovered && ImGui::IsItemClicked(ImGuiMouseButton_Left) && onImage) {
        auto& points = s.mode == 1 ? s.calibration : s.ruler; // a third click starts over
        if (points.size() >= 2) points.clear();
        points.push_back(at);
        if (s.mode == 1 && points.size() == 2) s.askDistance = true;
    }
    // A right click without dragging removes the waypoint under the cursor, else the last one.
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[1] < 16.0f) {
        if (routing && !s.route.empty()) {
            const int under = dnd::nearestPoint(s.route, at, grab);
            beginEdit(s);
            const int gone = under >= 0 ? under : static_cast<int>(s.route.size()) - 1;
            fitLegs(s);
            if (!s.legs.empty()) s.legs.erase(s.legs.begin() + std::min(gone, static_cast<int>(s.legs.size()) - 1));
            s.route.erase(s.route.begin() + gone);
        }
        if (s.mode == 1 && !s.calibration.empty()) s.calibration.pop_back();
        if (s.mode == 2) s.ruler.clear();
        if (s.mode == 3 && hoverPlace >= 0) {
            s.places.places.erase(s.places.places.begin() + hoverPlace);
            savePlaces(s);
        }
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(origin.x + size.x, origin.y + size.y);
    dl->PushClipRect(origin, max, true);
    dl->AddRectFilled(origin, max, ImGui::GetColorU32(p.background));
    auto screen = [&](const dnd::MapPoint& pt) {
        return ImVec2(origin.x + s.offset.x + static_cast<float>(pt.x) * s.zoom,
                      origin.y + s.offset.y + static_cast<float>(pt.y) * s.zoom);
    };
    dl->AddImage(tex.id, screen({0, 0}), screen({texW, texH}));
    if (s.mode == 4 && s.places.terrain.cell > 0) { // painted terrain
        const double cell = s.places.terrain.cell;
        for (std::size_t y = 0; y < s.places.terrain.rows.size(); ++y) {
            const std::string& row = s.places.terrain.rows[y];
            for (std::size_t x = 0; x < row.size(); ++x) {
                const auto t = dnd::terrainFromCode(row[x]);
                if (!t) continue;
                const dnd::MapPoint a{static_cast<double>(x) * cell, static_cast<double>(y) * cell};
                dl->AddRectFilled(screen(a), screen({a.x + cell, a.y + cell}),
                                  ImGui::GetColorU32(ui::WithAlpha(terrainColor(*t), 0.45f)));
            }
        }
    }
    if (s.mode == 4 && hovered && onImage) // brush outline
        dl->AddCircle(screen(at), std::max(2.0f, static_cast<float>(s.brushPixels) * 0.5f * s.zoom),
                      ImGui::GetColorU32(p.text), 0, 1.5f);
    auto drawPath = [&](const std::vector<dnd::MapPoint>& points, const ImVec4& color) {
        const ImU32 col = ImGui::GetColorU32(color);
        const ImU32 outline = ImGui::GetColorU32(ImVec4(0, 0, 0, 0.7f));
        for (std::size_t i = 1; i < points.size(); ++i) {
            dl->AddLine(screen(points[i - 1]), screen(points[i]), outline, 5.0f);
            dl->AddLine(screen(points[i - 1]), screen(points[i]), col, 3.0f);
        }
        for (const auto& pt : points) {
            dl->AddCircleFilled(screen(pt), 5.5f, outline);
            dl->AddCircleFilled(screen(pt), 4.0f, col);
        }
    };
    for (const auto& r : s.routes) { // other saved routes on this map, in their colours
        if (!r.shown || r.path == s.editing) continue;
        const ImU32 col = ImGui::GetColorU32(ui::WithAlpha(colorFromHex(r.route.color, p.info), 0.85f));
        for (std::size_t i = 1; i < r.route.points.size(); ++i)
            dl->AddLine(screen(r.route.points[i - 1]), screen(r.route.points[i]), col, 2.0f);
        for (const auto& pt : r.route.points) dl->AddCircleFilled(screen(pt), 3.0f, col);
    }
    drawPath(s.route, colorFromHex(s.routeColor.empty() ? freeColor(s) : s.routeColor, p.accent));
    if (s.trip.active && s.route.size() >= 2) { // traveled part of the route and the party marker
        dnd::MapPoint party;
        const dnd::JourneyPosition pos = partyPosition(s, &party);
        const ImU32 done = ImGui::GetColorU32(p.success);
        for (std::size_t i = 0; i < pos.leg && i + 1 < s.route.size(); ++i)
            dl->AddLine(screen(s.route[i]), screen(s.route[i + 1]), done, 4.0f);
        if (pos.leg < s.route.size()) dl->AddLine(screen(s.route[pos.leg]), screen(party), done, 4.0f);
        const ImVec2 c = screen(party);
        dl->AddCircleFilled(c, 9.0f, ImGui::GetColorU32(ImVec4(0, 0, 0, 0.8f)));
        dl->AddCircleFilled(c, 7.0f, done);
        dl->AddText(
            ImVec2(c.x - ImGui::CalcTextSize(ICON_FA_PERSON_HIKING).x * 0.5f, c.y - ImGui::GetFontSize() * 1.9f),
            ImGui::GetColorU32(p.text), ICON_FA_PERSON_HIKING);
    }
    drawPath(s.calibration, p.info);
    drawPath(s.ruler, p.success);
    // Places (pins with names) and the Leaflet block's markers.
    auto drawPin = [&](const dnd::MapPoint& pt, const std::string& name, const ImVec4& color, bool ring) {
        const ImVec2 c = screen(pt);
        dl->AddCircleFilled(c, 6.0f, ImGui::GetColorU32(ImVec4(0, 0, 0, 0.75f)));
        dl->AddCircleFilled(c, 4.5f, ImGui::GetColorU32(color));
        if (ring) dl->AddCircle(c, 9.0f, ImGui::GetColorU32(p.text), 0, 2.0f);
        if (name.empty()) return;
        const ImVec2 at(c.x + 8.0f, c.y - ImGui::GetFontSize() * 0.5f);
        dl->AddText(ImVec2(at.x + 1, at.y + 1), ImGui::GetColorU32(ImVec4(0, 0, 0, 0.85f)), name.c_str());
        dl->AddText(at, ImGui::GetColorU32(p.text), name.c_str());
    };
    for (std::size_t i = 0; i < s.places.places.size(); ++i)
        drawPin(s.places.places[i].at, s.places.hideNames ? std::string() : s.places.places[i].name, p.warning,
                static_cast<int>(i) == hoverPlace);
    if (s.choice >= 0 && s.choice < static_cast<int>(s.choices.size())) {
        const dnd::LeafletMap& map = s.choices[static_cast<std::size_t>(s.choice)].map;
        for (const auto& m : map.markers)
            drawPin(dnd::leafletMarkerPixel(map, m, texW, texH), s.places.hideNames ? std::string() : m.link, p.info,
                    false);
    }
    if (snap) dl->AddCircle(screen(snap->at), 11.0f, ImGui::GetColorU32(p.success), 0, 2.0f);
    const ImU32 highlight = ImGui::GetColorU32(p.text);
    if (hoverLeg >= 0)
        dl->AddLine(screen(s.route[static_cast<std::size_t>(hoverLeg)]),
                    screen(s.route[static_cast<std::size_t>(hoverLeg) + 1]), highlight, 3.0f);
    const int ringed = s.dragPoint >= 0 ? s.dragPoint : hoverPoint;
    if (ringed >= 0) dl->AddCircle(screen(s.route[static_cast<std::size_t>(ringed)]), 8.0f, highlight, 0, 2.0f);
    // Preview of the next segment under the cursor (not while pointing at the route itself).
    const bool overRoute = hoverPoint >= 0 || hoverLeg >= 0 || s.dragPoint >= 0;
    if (hovered && onImage && !overRoute && !s.panning) {
        const auto& points = routing ? s.route : s.mode == 1 ? s.calibration : s.ruler;
        const ImVec4& color = routing ? p.accent : s.mode == 1 ? p.info : p.success;
        if (!points.empty() && (routing || points.size() < 2))
            dl->AddLine(screen(points.back()), io.MousePos, ImGui::GetColorU32(ui::WithAlpha(color, 0.5f)), 2.0f);
    }
    if (showMinimap) {
        dl->AddRectFilled(ImVec2(mmMin.x - 2, mmMin.y - 2), ImVec2(mmMax.x + 2, mmMax.y + 2),
                          ImGui::GetColorU32(ImVec4(0, 0, 0, 0.75f)), 3.0f);
        dl->AddImage(tex.id, mmMin, mmMax);
        auto mini = [&](const dnd::MapPoint& pt) {
            return ImVec2(mmMin.x + static_cast<float>(pt.x) / texW * mmW,
                          mmMin.y + static_cast<float>(pt.y) / texH * mmH);
        };
        for (std::size_t i = 1; i < s.route.size(); ++i)
            dl->AddLine(mini(s.route[i - 1]), mini(s.route[i]), ImGui::GetColorU32(p.accent), 1.5f);
        // The visible part of the map.
        const dnd::MapPoint v0{-s.offset.x / s.zoom, -s.offset.y / s.zoom};
        const dnd::MapPoint v1{(size.x - s.offset.x) / s.zoom, (size.y - s.offset.y) / s.zoom};
        ImVec2 r0 = mini(v0), r1 = mini(v1);
        r0 = ImVec2(std::max(r0.x, mmMin.x), std::max(r0.y, mmMin.y));
        r1 = ImVec2(std::min(r1.x, mmMax.x), std::min(r1.y, mmMax.y));
        dl->AddRect(r0, r1, ImGui::GetColorU32(p.text), 0.0f, 0, 1.5f);
    }
    dl->PopClipRect();
    if (inMinimap) ui::ShowTooltip("Click or drag to move the view");
    if (!hovered) return;

    // Tooltips: the hovered leg's distance, the total so far, or how to use the canvas.
    const dnd::MapScale scale = currentScale(s);
    auto distance = [&](double pixels) {
        return scale.valid() ? formatDistance(scale, pixels) : std::to_string(static_cast<int>(pixels)) + " px";
    };
    if (s.mode == 5) {
        if (canvasActive) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll); // no tool, no messages
    } else if (s.mode == 4) {
        if (hovered && onImage && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const auto t = s.places.terrain.at(at.x, at.y);
            ui::ShowTooltip((std::string(t ? dnd::terrainName(*t) : "Not painted") +
                             "\nDrag to paint, right-drag to pan. New legs take their terrain from the paint.")
                                .c_str());
        }
    } else if (s.mode == 3) {
        ui::ShowTooltip(hoverPlace >= 0 ? "Click to rename or link, right-click to remove"
                                        : "Click to mark a place (towns, landmarks). Routes snap to places.");
    } else if (s.mode == 2) {
        if (s.ruler.size() == 1 && onImage)
            ui::ShowTooltip(distance(dnd::routePixels({s.ruler[0], at})).c_str());
        else if (s.ruler.size() == 2)
            ui::ShowTooltip(
                ("Ruler: " + distance(dnd::routePixels(s.ruler)) + "\nClick to measure again, right-click to clear")
                    .c_str());
        else
            ui::Tooltip("Click two points to measure between them (the route isn't changed).");
    } else if (!routing) {
        ui::Tooltip("Click two points a known distance apart\n(e.g. the ends of the map's scale bar).");
    } else if (hoverLeg >= 0) {
        const auto i = static_cast<std::size_t>(hoverLeg);
        fitLegs(s);
        const dnd::RouteLeg& leg = s.legs[i];
        const double px = dnd::routePixels({s.route[i], s.route[i + 1]});
        const bool town = dnd::isTownScale(scale);
        std::string text = "Leg " + std::to_string(hoverLeg + 1) + ": " + distance(px) + "\n" +
                           (town ? walkingTime(s, scale, px) + " on foot"
                                 : std::string(dnd::terrainName(leg.terrain)) + ", " + dnd::travelModeName(leg.mode));
        if (scale.valid() && !town) {
            char hours[48];
            std::snprintf(hours, sizeof(hours), ", %.1f h", dnd::legHours(scale.miles(px), leg, travelSpeeds()));
            text += hours;
        }
        ui::ShowTooltip(
            (text + "\nClick to add a waypoint here" + (town ? "" : " (terrain and travel: Legs button)")).c_str());
    } else if (hoverPoint >= 0 || s.dragPoint >= 0) {
        ui::ShowTooltip(snap && !snap->name.empty() ? ("Snaps to " + snap->name).c_str()
                                                    : "Drag to move, right-click to remove (hold Alt: no snapping)");
    } else if (snap) {
        ui::ShowTooltip(snap->name.empty() ? "Snaps to another route's waypoint (hold Alt: no snapping)"
                                           : ("Snaps to " + snap->name + " (hold Alt: no snapping)").c_str());
    } else if (!s.route.empty() && onImage && !s.panning) {
        std::vector<dnd::MapPoint> withCursor = s.route;
        withCursor.push_back(at);
        const double px = dnd::routePixels(withCursor);
        const std::string time = dnd::isTownScale(scale) ? ", " + walkingTime(s, scale, px) : std::string();
        ui::ShowTooltip(("Total with this leg: " + distance(px) + time).c_str());
    } else if (s.route.empty()) {
        ui::Tooltip("Click to add waypoints. Drag to pan, scroll to zoom.\nKeys: arrows / WASD pan, +/- zoom, F fits.");
    }
}

} // namespace MyApp::mr
