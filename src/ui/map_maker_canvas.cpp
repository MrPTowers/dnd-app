// The map maker's canvas (#260): shows the map as the painter finishes it, and paints with the mouse.

#include "ui/application.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace MyApp::mm {

namespace {

constexpr float kCloses = 12; // screen pixels from the outline's start that close it

void takeTiles(Editor& e) {
    if (!e.live) return;
    if (IsScreenshotMode()) // the finished picture
        while (e.live->waiting() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const bool whole = !e.map.view.hidesPaint(); // the small picture has every layer
    for (const auto& t : e.live->take()) {
        for (int l = 0; l < dnd::LivePaint::kLevels; ++l)
            UpdateDrawnTexture(e.texture, l, t.rect.x >> l, t.rect.y >> l, std::max(1, t.rect.w >> l),
                               std::max(1, t.rect.h >> l), t.level[static_cast<std::size_t>(l)].data());
        if (!whole) continue;
        const auto& small = t.level[static_cast<std::size_t>(e.miniLevel)];
        const int w = t.rect.w >> e.miniLevel, h = t.rect.h >> e.miniLevel;
        const int x0 = t.rect.x >> e.miniLevel, y0 = t.rect.y >> e.miniLevel;
        for (int y = 0; y < h && y0 + y < e.mini.height; ++y)
            for (int x = 0; x < w && x0 + x < e.mini.width; ++x)
                std::copy_n(&small[static_cast<std::size_t>(y * w + x) * 4], 3,
                            &e.mini.rgb[static_cast<std::size_t>((y0 + y) * e.mini.width + x0 + x) * 3]);
    }
}

// Whether the terrain would show anywhere under the brush: land terrains on land, sea ones on the sea.
bool reaches(const State& s, double x, double y) {
    const dnd::WorldPaint& m = s.ed.map.paint;
    const bool sea = dnd::groundInfo(s.ground).sea;
    const auto shows = [&](double px, double py) {
        return px >= 0 && py >= 0 && px < m.width && py < m.height &&
               dnd::groundInfo(dnd::groundAt(m, px, py)).sea == sea;
    };
    if (shows(x, y)) return true;
    for (const double far : {0.35, 0.7, 0.95})
        for (int i = 0; i < 12; ++i) {
            const double a = i * 0.5235987756, r = far * static_cast<double>(s.groundSize);
            if (shows(x + r * std::cos(a), y + r * std::sin(a))) return true;
        }
    return false;
}

void dab(State& s, double x, double y, bool erase) {
    Editor& e = s.ed;
    dnd::WorldPaint& m = e.map.paint;
    if (s.tool == Tool::Land) {
        changed(e, dnd::paintLand(m, x, y, s.landSize, erase));
        return;
    }
    dnd::PaintBrush b;
    b.radius = s.groundSize;
    b.softness = s.softness;
    b.strength = s.strength;
    if (erase) { // the plain ground of both sides
        changed(e, dnd::paintGround(m, x, y, dnd::Ground::Grass, b)
                       .joined(dnd::paintGround(m, x, y, dnd::Ground::OpenSea, b)));
        return;
    }
    if (!reaches(s, x, y)) return;
    b.vary = s.vary;
    b.opacity = s.groundOpacity;
    changed(e, dnd::paintGround(m, x, y, s.ground, b));
}

void endStroke(Editor& e) {
    if (!e.stroke) return;
    e.stroke = false;
    if (e.undo.end(e.map.paint)) touch(e);
}

// What to tell when the terrain doesn't go where the mouse is, else null.
const char* paintWithMouse(State& s, const View& v, bool hovered, bool painting) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    const double size = s.tool == Tool::Land ? s.landSize : s.groundSize;
    if (painting && !e.stroke) {
        e.undo.begin(e.map.paint);
        e.stroke = true;
        dab(s, x, y, io.KeyShift);
        e.lastX = x;
        e.lastY = y;
    } else if (painting) { // close together, however fast the mouse went
        const double far = std::hypot(x - e.lastX, y - e.lastY), step = std::max(2.0, size * 0.25);
        const int n = static_cast<int>(far / step);
        const double fromX = e.lastX, fromY = e.lastY;
        for (int i = 1; i <= n; ++i) {
            e.lastX = fromX + (x - fromX) * i * step / far;
            e.lastY = fromY + (y - fromY) * i * step / far;
            dab(s, e.lastX, e.lastY, io.KeyShift);
        }
    } else {
        endStroke(e);
    }
    if (!hovered && !painting) return nullptr;
    // The brush: its edge, and how far in it's at full strength.
    const bool idle = s.tool == Tool::Terrain && !io.KeyShift && !reaches(s, x, y);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = static_cast<float>(size) * v.k;
    const ImU32 color = idle          ? IM_COL32(150, 150, 150, 200)
                        : io.KeyShift ? IM_COL32(255, 120, 100, 255)
                                      : IM_COL32(255, 255, 255, 255);
    dl->AddCircle(io.MousePos, r + 1, IM_COL32(0, 0, 0, 140), 0, 3.0f);
    dl->AddCircle(io.MousePos, r + 1, color, 0, 1.5f);
    if (s.tool == Tool::Terrain && !idle && s.softness > 0.05f)
        dl->AddCircle(io.MousePos, r * (1 - s.softness), (color & 0x00ffffff) | 0x50000000, 0, 1.0f);
    if (!idle || !hovered || painting) return nullptr;
    return dnd::groundInfo(s.ground).sea ? "This terrain goes on the sea"
                                         : "This terrain goes on land: paint land first";
}

void closeOutline(State& s, bool sea) {
    Editor& e = s.ed;
    if (e.outline.size() >= 3) {
        e.undo.begin(e.map.paint);
        changed(e, dnd::fillLand(e.map.paint, e.outline, sea));
        if (e.undo.end(e.map.paint)) touch(e);
    }
    e.outline.clear();
    e.outlineSteps.clear();
    e.outlineDrag = false;
}

void outlineWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    const ImGuiIO& io = ImGui::GetIO();
    const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
    const auto nearStart = [&] {
        if (e.outline.size() < 3) return false;
        const ImVec2 a = v.at(e.outline.front().first, e.outline.front().second);
        return std::hypot(a.x - io.MousePos.x, a.y - io.MousePos.y) < kCloses;
    };
    if (pressed) {
        if (nearStart()) {
            closeOutline(s, io.KeyShift);
            return;
        }
        e.outlineSteps.push_back(e.outline.size());
        e.outline.emplace_back(x, y);
        e.outlineDrag = true;
    } else if (e.outlineDrag && down) {
        const auto& last = e.outline.back();
        if (std::hypot(x - last.first, y - last.second) * v.k > 4) e.outline.emplace_back(x, y);
    } else if (e.outlineDrag) {
        e.outlineDrag = false;
        // Drawn round to its start in one go.
        if (e.outline.size() > e.outlineSteps.back() + 5 && nearStart()) closeOutline(s, io.KeyShift);
    }
    if (e.outline.empty()) return;
    if (!io.WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
        closeOutline(s, io.KeyShift);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::vector<ImVec2> line;
    line.reserve(e.outline.size() + 1);
    for (const auto& q : e.outline) line.push_back(v.at(q.first, q.second));
    if (line.empty()) return;
    if (hovered && !e.outlineDrag) line.push_back(nearStart() ? line.front() : io.MousePos);
    const int n = static_cast<int>(line.size());
    dl->AddPolyline(line.data(), n, IM_COL32(0, 0, 0, 160), ImDrawFlags_None, 4.0f);
    dl->AddPolyline(line.data(), n, io.KeyShift ? IM_COL32(255, 120, 100, 255) : IM_COL32(255, 255, 255, 255),
                    ImDrawFlags_None, 2.0f);
    const bool closes = hovered && nearStart();
    dl->AddCircleFilled(line.front(), closes ? 7.0f : 5.0f, ImGui::GetColorU32(palette().accent));
    dl->AddCircle(line.front(), closes ? 7.0f : 5.0f, IM_COL32(0, 0, 0, 200), 0, 1.5f);
}

// The guide over the map; with its tool, moved by its middle and resized by its corners.
void drawGuide(State& s, const View& v, bool hovered, bool pressed, bool down) {
    Editor& e = s.ed;
    dnd::MapGuide& g = e.map.guide;
    if (g.image.empty()) return;
    const Texture tex =
        LoadTexture(vaultStore().index().absolutePath(e.rel.substr(0, e.rel.rfind('/') + 1) + g.image)); // beside it
    if (!tex.valid()) return;
    const double shape = static_cast<double>(tex.height) / tex.width;
    const ImVec2 a = v.at(g.x, g.y), b = v.at(g.x + g.w, g.y + g.w * shape);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (g.visible || s.tool == Tool::Guide)
        dl->AddImage(ImTextureRef(tex.id), a, b, ImVec2(0, 0), ImVec2(1, 1),
                     IM_COL32(255, 255, 255, static_cast<int>(std::lround(std::max(g.opacity, 0.05) * 255))));
    if (s.tool != Tool::Guide) return;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const ImVec2 corners[4] = {a, {b.x, a.y}, b, {a.x, b.y}};
    int over = 0;
    if (hovered) {
        if (mouse.x > a.x && mouse.y > a.y && mouse.x < b.x && mouse.y < b.y) over = 1;
        for (int i = 0; i < 4; ++i)
            if (std::hypot(corners[i].x - mouse.x, corners[i].y - mouse.y) < 14) over = 2 + i;
    }
    const double x = v.x(mouse.x), y = v.y(mouse.y);
    if (pressed && over) {
        e.guideGrab = over;
        e.grabX = x;
        e.grabY = y;
        e.guideFrom = g;
    }
    if (e.guideGrab && !down) {
        e.guideGrab = 0;
        if (g.x != e.guideFrom.x || g.y != e.guideFrom.y || g.w != e.guideFrom.w) touch(e);
    }
    const dnd::MapGuide& from = e.guideFrom;
    if (e.guideGrab == 1) {
        g.x = from.x + x - e.grabX;
        g.y = from.y + y - e.grabY;
    } else if (e.guideGrab > 1) { // the opposite corner stays
        const bool right = e.guideGrab == 3 || e.guideGrab == 4, low = e.guideGrab >= 4;
        const double wide = (right ? x - e.grabX : e.grabX - x), high = (low ? y - e.grabY : e.grabY - y) / shape;
        g.w = std::max(40.0, from.w + (std::abs(wide) > std::abs(high) ? wide : high));
        g.x = right ? from.x : from.x + from.w - g.w;
        g.y = low ? from.y : from.y + (from.w - g.w) * shape;
    }
    const int cursor = e.guideGrab ? e.guideGrab : over;
    if (cursor == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (cursor > 1)
        ImGui::SetMouseCursor(cursor == 2 || cursor == 4 ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
    dl->AddRect(a, b, ImGui::GetColorU32(palette().accent), 0, 0, 1.5f);
    for (const ImVec2& c : corners) dl->AddCircleFilled(c, 5, ImGui::GetColorU32(palette().accent));
}

void pickGround(State& s, double x, double y) {
    chooseGround(s, dnd::groundAt(s.ed.map.paint, x, y));
    s.tool = Tool::Terrain;
}

} // namespace

void repaint(Editor& e) {
    const dnd::WorldPaint& m = e.map.paint;
    e.live = e.map.view.hidesPaint() ? std::make_unique<dnd::LivePaint>(dnd::shownPaint(m, e.map.view))
                                     : std::make_unique<dnd::LivePaint>(m);
    e.shownPaths = m.paths;
    e.shownRegions = m.regions;
}

void startPicture(Editor& e) {
    const dnd::WorldPaint& m = e.map.paint;
    if (e.texture.width != m.width || e.texture.height != m.height) {
        FreeDrawnTexture(e.texture);
        e.texture = CreateDrawnTexture(m.width, m.height, dnd::LivePaint::kLevels);
    }
    repaint(e);
    // About 256 pixels wide, whatever the map's size.
    e.miniLevel = previewLevel(m);
    const int w = m.width >> e.miniLevel, h = m.height >> e.miniLevel;
    e.mini = e.map.preview;
    if (e.mini.width != w || e.mini.height != h)
        e.mini = {w, h, std::vector<std::uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3, 96)};
}

void changed(Editor& e, const dnd::PaintRect& rect) {
    if (!e.live || rect.empty()) return;
    const dnd::LayerView& v = e.map.view;
    if (v.shows(dnd::MapLayer::Land) && v.shows(dnd::MapLayer::Terrain))
        e.live->changed(e.map.paint, rect);
    else
        e.live->changed(dnd::shownPaint(e.map.paint, v), rect);
}

void restyled(Editor& e) {
    if (e.live) e.live->restyle(e.map.paint);
    touch(e);
}

bool undoStep(State& s) {
    Editor& e = s.ed;
    if (e.stroke || e.changing) return true;
    if (!e.outline.empty()) { // the outline's last click or drag
        e.outline.resize(e.outlineSteps.back());
        e.outlineSteps.pop_back();
        return true;
    }
    if (!e.draft.empty()) { // the last part of a path being drawn
        if (e.draftDrag) return true;
        e.draft.resize(e.draftSteps.back());
        e.draftSteps.pop_back();
        return true;
    }
    if (!e.undo.canUndo()) return false;
    const std::size_t stamps = e.map.stamps.size(), labels = e.map.labels.size(), paths = e.map.paint.paths.size(),
                      regions = e.map.paint.regions.size();
    changed(e, e.undo.undo(e.map.paint, e.map.stamps, e.map.labels));
    if (e.map.stamps.size() != stamps) e.chosen.clear();
    if (e.map.labels.size() != labels) e.label = -1;
    if (e.map.paint.paths.size() != paths) e.line = -1;
    if (e.map.paint.regions.size() != regions) e.region = -1;
    e.point = e.gate = -1;
    touch(e);
    return true;
}

bool redoStep(State& s) {
    Editor& e = s.ed;
    if (e.stroke || e.changing || !e.outline.empty() || !e.draft.empty() || !e.undo.canRedo()) return false;
    const std::size_t stamps = e.map.stamps.size(), labels = e.map.labels.size(), paths = e.map.paint.paths.size(),
                      regions = e.map.paint.regions.size();
    changed(e, e.undo.redo(e.map.paint, e.map.stamps, e.map.labels));
    if (e.map.stamps.size() != stamps) e.chosen.clear();
    if (e.map.labels.size() != labels) e.label = -1;
    if (e.map.paint.paths.size() != paths) e.line = -1;
    if (e.map.paint.regions.size() != regions) e.region = -1;
    e.point = e.gate = -1;
    touch(e);
    return true;
}

void drawCanvas(State& s, const ImVec2& size) {
    Editor& e = s.ed;
    const Palette& p = palette();
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 origin = ImGui::GetCursorScreenPos(), end(origin.x + size.x, origin.y + size.y);
    ImGui::InvisibleButton("##mapmaker", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    ImGui::SetItemKeyOwner(ImGuiKey_Space);
    sendPaths(e);
    takeTiles(e);

    const auto width = static_cast<float>(e.map.paint.width), height = static_cast<float>(e.map.paint.height);
    const float fit = std::min(size.x / width, size.y / height) * 0.98f;
    const ImVec2 centre(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    if (hovered && io.MouseWheel != 0) {
        const float old = e.zoom;
        e.zoom = std::clamp(old * std::pow(1.15f, io.MouseWheel), 0.5f, std::max(2.0f, 4.0f / fit));
        e.pan.x = (e.pan.x - (io.MousePos.x - centre.x)) * (e.zoom / old) + (io.MousePos.x - centre.x);
        e.pan.y = (e.pan.y - (io.MousePos.y - centre.y)) * (e.zoom / old) + (io.MousePos.y - centre.y);
    }
    const bool space = ImGui::IsKeyDown(ImGuiKey_Space) && !io.WantTextInput;
    const bool left = active && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                      !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle);
    static bool panning = false; // Space let go mid-drag doesn't start painting
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) panning = space;
    if (active && (!left || panning)) {
        e.pan.x += io.MouseDelta.x;
        e.pan.y += io.MouseDelta.y;
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }
    if (e.goTo) { // near enough to see it well
        e.zoom = std::clamp(std::max(e.zoom, 1 / fit), 0.5f, std::max(2.0f, 4.0f / fit));
        e.pan = {(width / 2 - static_cast<float>(e.goTo->first)) * fit * e.zoom,
                 (height / 2 - static_cast<float>(e.goTo->second)) * fit * e.zoom};
        e.goTo.reset();
    }
    const float k = fit * e.zoom;
    // Some of the map always stays in view.
    const float reachX = std::max(0.0f, (width * k + size.x) / 2 - 80),
                reachY = std::max(0.0f, (height * k + size.y) / 2 - 80);
    e.pan.x = std::clamp(e.pan.x, -reachX, reachX);
    e.pan.y = std::clamp(e.pan.y, -reachY, reachY);
    const View v{{std::round(centre.x - width * k / 2 + e.pan.x), std::round(centre.y - height * k / 2 + e.pan.y)}, k};
    if (e.live) {
        const ImVec2 look = hovered || active ? io.MousePos : centre;
        e.live->lookAt(v.x(look.x), v.y(look.y));
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, end, ImGui::GetColorU32(p.surfaceSunken), Px(ds::kRadiusMd));
    dl->PushClipRect(origin, end, true);
    dl->AddImage(ImTextureRef(e.texture.id), v.min, v.at(width, height));
    drawStamps(s, v, origin, end);

    const std::string why = lockedWhy(s);
    const bool can = why.empty(), over = hovered && can;
    const bool pressed = ImGui::IsItemClicked(ImGuiMouseButton_Left) && !space && can;
    const bool working = left && !panning && can;
    const char* hint = can || !hovered ? nullptr : why.c_str();
    if (io.KeyAlt && (s.tool == Tool::Land || s.tool == Tool::Terrain) && !e.stroke) { // pick what's under the mouse
        if (hovered) {
            const double x = v.x(io.MousePos.x), y = v.y(io.MousePos.y);
            ui::ShowTooltip(dnd::groundInfo(dnd::groundAt(e.map.paint, x, y)).name);
            if (pressed) {
                pickGround(s, x, y);
                panning = true; // the rest of this click does nothing
            }
        }
        drawGuide(s, v, false, false, false);
    } else {
        const char* paintHint = nullptr;
        drawGuide(s, v, over, pressed, working);
        if (s.tool == Tool::Land || s.tool == Tool::Terrain)
            paintHint = paintWithMouse(s, v, over && !(active && panning), working);
        else
            endStroke(e);
        if (s.tool == Tool::Outline) outlineWithMouse(s, v, over, pressed, working);
        if (s.tool == Tool::Stamps)
            stampsWithMouse(s, v, over && !(active && panning), pressed, working);
        else if (s.tool == Tool::Buildings)
            buildingsWithMouse(s, v, over && !(active && panning), pressed, working);
        else if (s.tool == Tool::Lights)
            lightsWithMouse(s, v, over && !(active && panning), pressed, working);
        else
            letGo(e);
        if (s.tool != Tool::Lights) e.lightGrab = false, e.light = -1;
        if (s.tool != Tool::Buildings) e.rowPath = -1;
        if (s.tool == Tool::Parts)
            partsWithMouse(s, v, over && !(active && panning), pressed, working);
        else
            e.partGrab = 0;
        if (s.tool == Tool::Labels)
            labelsWithMouse(s, v, over && !(active && panning), pressed, working);
        else
            letGoLabel(e);
        if (isLines(s.tool))
            linesWithMouse(s, v, over && !(active && panning), pressed, working);
        else {
            letGoLine(e);
            if (s.tool != Tool::Buildings) letGoDraft(e);
        }
        if (can && paintHint) hint = paintHint;
    }
    if (hint) { // at the top of the map, out of the way of what's under the mouse (#543)
        const ImVec2 text = ImGui::CalcTextSize(hint);
        const float pad = Px(ds::kSpace2), w = std::min(text.x + pad * 2, size.x - pad * 2);
        const ImVec2 a(std::round(centre.x - w / 2), origin.y + pad), b(a.x + w, a.y + text.y + pad);
        dl->AddRectFilled(a, b, ImGui::GetColorU32(p.surfaceRaised), Px(ds::kRadiusMd));
        dl->AddRect(a, b, ImGui::GetColorU32(p.borderStrong), Px(ds::kRadiusMd));
        ui::DrawFittedText(dl, ImVec2(a.x + pad, a.y + pad / 2), b.x - pad + 1, ImGui::GetColorU32(p.text), hint);
    }
    dl->PopClipRect();
}

} // namespace MyApp::mm
