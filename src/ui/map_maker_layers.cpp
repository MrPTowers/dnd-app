// The map maker's layers (#546): what shows while one works on a map, and what can't be changed.

#include "ui/app_state.h"
#include "ui/map_maker_internal.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace MyApp::mm {

namespace {
using dnd::MapLayer;

// What the tool at hand works on.
std::optional<MapLayer> layerOf(const State& s) {
    switch (s.tool) {
    case Tool::Land:
    case Tool::Outline: return MapLayer::Land;
    case Tool::Terrain: return MapLayer::Terrain;
    case Tool::Paths:
    case Tool::Streets: {
        const dnd::LayerView& v = s.ed.map.view;
        if (s.lineKind >= 0) return s.lineKind < dnd::kPathKinds ? MapLayer::Paths : MapLayer::Regions;
        return v.free(MapLayer::Paths) || !v.free(MapLayer::Regions) ? MapLayer::Paths : MapLayer::Regions;
    }
    case Tool::Buildings:
    case Tool::Lights:
    case Tool::Stamps: return MapLayer::Stamps;
    case Tool::Labels: return MapLayer::Labels;
    default: return std::nullopt;
    }
}

Tool toolOf(MapLayer l) {
    switch (l) {
    case MapLayer::Labels: return Tool::Labels;
    case MapLayer::Stamps: return Tool::Stamps;
    case MapLayer::Paths:
    case MapLayer::Regions: return Tool::Paths;
    case MapLayer::Terrain: return Tool::Terrain;
    case MapLayer::Land: return Tool::Land;
    default: return Tool::Settings;
    }
}

// What was selected on a layer that's hidden or locked now isn't any more.
void letGoOfLayers(State& s) {
    Editor& e = s.ed;
    const dnd::LayerView& v = e.map.view;
    keepChosen(e);
    if (!v.free(MapLayer::Stamps)) e.light = -1;
    if (!v.free(MapLayer::Labels)) chooseLabel(s, -1);
    if ((e.line >= 0 && !v.free(MapLayer::Paths)) || (e.region >= 0 && !v.free(MapLayer::Regions))) chooseLine(s, -1);
}

struct Row {
    bool name = false, eye = false, lock = false; // what was clicked
};
Row row(const char* icon, const std::string& name, int count, bool current, bool shown, bool locked, float indent,
        const char* tip) {
    Row out;
    const Palette& p = palette();
    const float h = ImGui::GetFrameHeight(), pad = Px(ds::kSpace2);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, right = at.x + w - h * 2;
    ImGui::PushID(name.c_str());
    out.name = ui::Selectable("##row", current, 0, ImVec2(w - h * 2, h));
    ui::Tooltip(tip);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 color = ImGui::GetColorU32(!shown ? ui::WithAlpha(p.textMuted, 0.6f) : current ? p.accent : p.text);
    const float y = at.y + (h - ImGui::GetTextLineHeight()) / 2;
    float x = at.x + pad + indent, end = right - pad;
    if (*icon) {
        dl->AddText(ImVec2(x, y), color, icon);
        x += ImGui::GetFontSize() * 1.6f;
    }
    if (count >= 0) {
        const std::string n = std::to_string(count);
        end -= ImGui::CalcTextSize(n.c_str()).x;
        dl->AddText(ImVec2(end, y), ImGui::GetColorU32(p.textMuted), n.c_str());
        end -= pad;
    }
    if (ui::DrawFittedText(dl, ImVec2(x, y), end, color, name.c_str())) ui::Tooltip(name.c_str());
    ImGui::SetCursorScreenPos(ImVec2(right, at.y));
    ImGui::PushID("eye");
    out.eye =
        ui::IconButton(shown ? ICON_FA_EYE : ICON_FA_EYE_SLASH, shown ? "Hide it while you work" : "Show it", !shown);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(right + h, at.y));
    ImGui::PushID("lock");
    out.lock = ui::IconButton(locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN,
                              locked ? "Unlock it" : "Lock it, so that nothing on it changes", locked);
    ImGui::PopID();
    ImGui::PopID();
    return out;
}
} // namespace

bool layerClosed(const State& s) {
    const auto layer = layerOf(s);
    const dnd::LayerView& v = s.ed.map.view;
    if (!layer || v.free(*layer)) return false;
    return !isLines(s.tool) || (!v.free(MapLayer::Paths) && !v.free(MapLayer::Regions)); // the other can be chosen
}

std::string lockedWhy(State& s) {
    if (s.ed.map.newer) return kNewerMap;
    const auto layer = layerOf(s);
    if (!layer) return "";
    const dnd::LayerView& v = s.ed.map.view;
    const auto why = [](const std::string& what, bool shown, const char* are) {
        return what + are + (shown ? "locked: unlock" : "hidden: show") + " them in the layers";
    };
    if (!v.free(*layer)) {
        const bool shown = v.shows(*layer), one = *layer == MapLayer::Terrain || *layer == MapLayer::Land;
        const std::string name = dnd::mapLayer(*layer).name;
        if (one) return name + " is " + (shown ? "locked: unlock" : "hidden: show") + " it in the layers";
        return why(name, shown, " are ");
    }
    if (*layer != MapLayer::Stamps) return "";
    // The number that what's placed next gets.
    const bool rows = s.tool == Tool::Buildings && s.build != State::Build::Single && s.build != State::Build::List;
    dnd::MapStamp next;
    if (rows)
        next.layer = dnd::usualLayer("citytownhouse");
    else if (s.tool == Tool::Stamps && s.scatter)
        next.layer = s.stampLayer;
    else if (!s.stampId.empty())
        next = newStamp(s, s.stampId, 0);
    else
        return "";
    if (v.free(next)) return "";
    return "Layer " + std::to_string(next.layer) + " is " + (v.shows(next) ? "locked: unlock" : "hidden: show") +
           " it in the layers";
}

void drawLayers(State& s) {
    Editor& e = s.ed;
    dnd::LayerView& v = e.map.view;
    const Palette& p = palette();
    static constexpr const char* kIcons[] = {ICON_FA_BORDER_TOP_LEFT, ICON_FA_FONT,          ICON_FA_STAMP,
                                             ICON_FA_ROUTE,           ICON_FA_VECTOR_SQUARE, ICON_FA_PAINTBRUSH,
                                             ICON_FA_EARTH_AMERICAS};
    const auto current = layerOf(s);
    const auto numbers = dnd::stampNumbers(e.map.stamps);
    const bool hidPaint = v.hidesPaint();
    const dnd::LayerView was = v;
    ui::SectionLabel("Layers");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, Px(2)));
    for (int i = 0; i < dnd::kMapLayers; ++i) {
        const auto l = static_cast<MapLayer>(i);
        int count = -1;
        if (l == MapLayer::Labels) count = static_cast<int>(e.map.labels.size());
        if (l == MapLayer::Stamps) count = static_cast<int>(e.map.stamps.size());
        if (l == MapLayer::Paths) count = static_cast<int>(e.map.paint.paths.size());
        if (l == MapLayer::Regions) count = static_cast<int>(e.map.paint.regions.size());
        const char* tip = l == MapLayer::Border    ? "To the border, in the map's settings"
                          : l == MapLayer::Regions ? "To the Paths tool, which draws them"
                          : l == MapLayer::Stamps && isCity(s)
                              ? "To the Stamps tool. Buildings and lights are on this layer too"
                              : "To its tool";
        const Row r = row(kIcons[i], dnd::mapLayer(l).name, count, current == l, v.shows(l), v.locked.has(l), 0, tip);
        if (r.name) {
            const Tool to = toolOf(l);
            if (to == Tool::Settings && s.tool != Tool::Settings) s.before = s.tool;
            chooseTool(s, to);
        }
        if (r.eye) v.hidden.flip(l);
        if (r.lock) v.locked.flip(l);
        if (l != MapLayer::Stamps) continue;
        for (int n = dnd::kHighestLayer; n >= dnd::kLowestLayer; --n) { // those in use
            if (!numbers[static_cast<std::size_t>(n)] && !v.hidden.has(n) && !v.locked.has(n)) continue;
            const Row one = row("", "Layer " + std::to_string(n), numbers[static_cast<std::size_t>(n)], false,
                                v.shows(l) && !v.hidden.has(n), v.locked.has(n), ImGui::GetFontSize() * 1.6f,
                                "Select what's on it");
            if (one.eye) v.hidden.flip(n);
            if (one.lock) v.locked.flip(n);
            if (!one.name) continue;
            chooseTool(s, Tool::Stamps);
            s.stampId.clear();
            s.scatter = false;
            e.chosen.clear();
            for (std::size_t k = 0; k < e.map.stamps.size(); ++k)
                if (e.map.stamps[k].layer == n && v.free(e.map.stamps[k])) e.chosen.push_back(k);
        }
    }
    ImGui::PopStyleVar();
    ImGui::Spacing();
    if (v.hidden.any()) {
        if (ui::FitButton(ICON_FA_EYE "  Show everything", ImGui::GetContentRegionAvail().x)) v.hidden = {};
        ui::WrapText(p.textMuted, "Publish draws everything, also what's hidden here.");
    }
    if (v.hidden == was.hidden && v.locked == was.locked) return;
    letGoOfLayers(s);
    if (hidPaint || v.hidesPaint())
        if ((v.hidden.layers ^ was.hidden.layers) >> static_cast<int>(MapLayer::Paths)) repaint(e);
    touch(e);
}

} // namespace MyApp::mm
