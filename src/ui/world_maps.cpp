// Maps tab of the World page: the vault's Leaflet maps (and maps with places marked in the route
// window) shown in the app, with markers and places that open their notes, saved routes drawn on
// top, and buttons to plan a route or a journey on the map or show it to the players.

#include "core/map_route.h"
#include "core/text.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct MapPin {
    std::string name;
    std::string notePath;      // "" = no note
    dnd::LeafletMap::Marker m; // Leaflet marker (converted to pixels once the image size is known)
    bool leaflet = false;
    dnd::MapPoint at; // place pixel (route window places)
};

struct WorldMap {
    std::string rel;      // vault-relative image
    std::string label;    // "Atlas: Sagar.png"
    std::string notePath; // note with the leaflet block or the dnd-map block
    dnd::LeafletMap leaflet;
    bool hasLeaflet = false;
    std::vector<MapPin> pins;
    std::vector<dnd::SavedRoute> routes;
};

struct MapsState {
    int generation = -1;
    std::vector<WorldMap> maps;
    std::vector<std::string> labels;
    int choice = 0;
    bool showPins = true, showRoutes = true;
    float zoom = 1.0f;
    ImVec2 pan{0, 0};
};

MapsState& state() {
    static MapsState s;
    return s;
}

std::string fileName(const std::string& rel) { return std::filesystem::u8path(rel).filename().u8string(); }

void load(MapsState& s) {
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == index.generation()) return;
    s.generation = index.generation();
    const std::string previous = s.maps.empty() ? "" : s.maps[static_cast<std::size_t>(s.choice)].rel;
    s.maps.clear();
    std::map<std::string, std::size_t> byImage;
    auto mapFor = [&](const std::string& rel, const std::string& label, const std::string& notePath) -> WorldMap& {
        const auto it = byImage.find(rel);
        if (it != byImage.end()) return s.maps[it->second];
        byImage[rel] = s.maps.size();
        WorldMap m;
        m.rel = rel;
        m.label = label;
        m.notePath = notePath;
        s.maps.push_back(std::move(m));
        return s.maps.back();
    };
    for (const auto& note : index.notes()) {
        const auto text = index.text(note.path);
        if (!text) continue;
        if (text->find("leaflet") != std::string::npos)
            for (const auto& lm : dnd::findLeafletMaps(*text)) {
                const std::string rel = index.resolveAttachment(lm.image, note.path);
                if (rel.empty()) continue;
                WorldMap& m = mapFor(rel, note.title + ": " + fileName(rel), note.path);
                if (m.hasLeaflet) continue;
                m.leaflet = lm;
                m.hasLeaflet = true;
                for (const auto& marker : lm.markers) {
                    MapPin pin;
                    pin.leaflet = true;
                    pin.m = marker;
                    const dnd::VaultNote* target =
                        marker.link.empty() ? nullptr : index.resolve(marker.link, note.path);
                    pin.name = marker.link.empty() ? marker.type : marker.link;
                    pin.notePath = target ? target->path : "";
                    m.pins.push_back(pin);
                }
            }
        if (text->find("dnd-map") != std::string::npos)
            if (const auto places = dnd::findMapBlock(*text)) {
                WorldMap& m = mapFor(places->map, note.title + ": " + fileName(places->map), note.path);
                for (const auto& place : places->places) {
                    MapPin pin;
                    pin.name = place.name;
                    pin.at = place.at;
                    const dnd::VaultNote* target = place.note.empty() ? nullptr : index.resolve(place.note, note.path);
                    pin.notePath = target ? target->path : "";
                    m.pins.push_back(pin);
                }
            }
    }
    // Saved routes, drawn on their map.
    for (const auto& note : index.notes()) {
        const auto text = index.text(note.path);
        if (!text || text->find("dnd-route") == std::string::npos) continue;
        if (const auto route = dnd::findRouteBlock(*text)) {
            const auto it = byImage.find(route->map);
            if (it != byImage.end()) s.maps[it->second].routes.push_back(*route);
        }
    }
    std::sort(s.maps.begin(), s.maps.end(),
              [](const WorldMap& a, const WorldMap& b) { return dnd::toLower(a.label) < dnd::toLower(b.label); });
    s.labels.clear();
    s.choice = 0;
    for (std::size_t i = 0; i < s.maps.size(); ++i) {
        s.labels.push_back(s.maps[i].label);
        if (s.maps[i].rel == previous) s.choice = static_cast<int>(i);
    }
}

ImU32 routeColor(const std::string& hex, float alpha) {
    unsigned long v = 0xd4a24c;
    if (hex.size() == 7 && hex[0] == '#' && hex.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos)
        v = std::strtoul(hex.c_str() + 1, nullptr, 16);
    return IM_COL32((v >> 16) & 0xff, (v >> 8) & 0xff, v & 0xff, static_cast<int>(alpha * 255));
}

} // namespace

void DrawWorldMaps(ToolContext& ctx) {
    MapsState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_MAP, "Connect your vault to see its maps here.");
        return;
    }
    load(s);
    if (s.maps.empty()) {
        if (ui::EmptyState(ICON_FA_MAP,
                           "No maps yet. Add a Leaflet map to a note (```leaflet with image: [[Map.png]] and markers), "
                           "or mark places on a map in the route window.",
                           "Open the route window"))
            OpenMapRoute();
        return;
    }
    s.choice = std::clamp(s.choice, 0, static_cast<int>(s.maps.size()) - 1);
    // Toolbar.
    int choice = s.choice;
    if (ui::SearchCombo("##map", s.labels, &choice, nullptr, ImGui::GetFontSize() * 18) && choice >= 0) {
        s.choice = choice;
        s.zoom = 1.0f;
        s.pan = {0, 0};
    }
    const WorldMap& m = s.maps[static_cast<std::size_t>(s.choice)];
    const std::string absolute = vaultStore().index().absolutePath(m.rel);
    ImGui::SameLine();
    if (ui::PrimaryButton(ICON_FA_ROUTE "  Plan a route")) OpenMapRoute(absolute);
    ui::Tooltip("Open this map in the route window: measure, save routes and run journeys day by day");
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_TV "  Show players")) ShowHandout(absolute);
    ui::Tooltip("Show the whole map in the Player View");
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_BOOK_OPEN, "Open the map's note")) OpenNoteInBrowser(ctx, m.notePath);
    ImGui::SameLine();
    ImGui::Checkbox("Markers", &s.showPins);
    ImGui::SameLine();
    ImGui::Checkbox("Routes", &s.showRoutes);
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_EXPAND, "Fit the map")) {
        s.zoom = 1.0f;
        s.pan = {0, 0};
    }

    const Texture tex = LoadTexture(absolute);
    if (!tex.valid()) {
        ImGui::TextColored(p.danger, "Couldn't load %s", m.rel.c_str());
        return;
    }
    // Journeys in progress on this map.
    for (const auto& r : m.routes)
        if (r.journey) {
            ui::Chip((ICON_FA_PERSON_WALKING "  " + r.name + ", day " + std::to_string(r.journeyDay)).c_str(),
                     p.accent);
            ImGui::SameLine();
        }
    ImGui::NewLine();

    // Canvas: the image fitted, then pan and zoom.
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, std::max(ImGui::GetContentRegionAvail().y, 240.0f));
    ImGui::InvisibleButton("##mapcanvas", size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    dl->AddRectFilled(origin, end, ImGui::GetColorU32(p.surfaceRaised), 6.0f);
    dl->PushClipRect(origin, end, true);
    const float fit = std::min(size.x / static_cast<float>(tex.width), size.y / static_cast<float>(tex.height));
    const ImVec2 centre(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    if (hovered && ImGui::GetIO().MouseWheel != 0) {
        const float old = s.zoom;
        s.zoom = std::clamp(s.zoom * std::pow(1.15f, ImGui::GetIO().MouseWheel), 1.0f, 12.0f);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        s.pan.x = (s.pan.x - (mouse.x - centre.x)) * (s.zoom / old) + (mouse.x - centre.x);
        s.pan.y = (s.pan.y - (mouse.y - centre.y)) * (s.zoom / old) + (mouse.y - centre.y);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        s.pan.x += ImGui::GetIO().MouseDelta.x;
        s.pan.y += ImGui::GetIO().MouseDelta.y;
    }
    const float k = fit * s.zoom;
    const ImVec2 imageMin(centre.x - static_cast<float>(tex.width) * k * 0.5f + s.pan.x,
                          centre.y - static_cast<float>(tex.height) * k * 0.5f + s.pan.y);
    auto toScreen = [&](const dnd::MapPoint& q) {
        return ImVec2(imageMin.x + static_cast<float>(q.x) * k, imageMin.y + static_cast<float>(q.y) * k);
    };
    dl->AddImage(
        ImTextureRef(tex.id), imageMin,
        ImVec2(imageMin.x + static_cast<float>(tex.width) * k, imageMin.y + static_cast<float>(tex.height) * k));
    if (s.showRoutes)
        for (const auto& r : m.routes) {
            std::vector<ImVec2> pts;
            pts.reserve(r.points.size());
            for (const auto& q : r.points) pts.push_back(toScreen(q));
            if (pts.size() >= 2) {
                dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), IM_COL32(0, 0, 0, 140), ImDrawFlags_None,
                                5.0f);
                dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), routeColor(r.color, 1.0f), ImDrawFlags_None,
                                3.0f);
                dl->AddText(ImVec2(pts.front().x + 6, pts.front().y - ImGui::GetFontSize() - 2),
                            routeColor(r.color, 1.0f), r.name.c_str());
            }
        }
    int hover = -1;
    if (s.showPins) {
        const float radius = ImGui::GetFontSize() * 0.4f;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        for (std::size_t i = 0; i < m.pins.size(); ++i) {
            const MapPin& pin = m.pins[i];
            const dnd::MapPoint at =
                pin.leaflet ? dnd::leafletMarkerPixel(m.leaflet, pin.m, tex.width, tex.height) : pin.at;
            const ImVec2 c = toScreen(at);
            const bool over = hovered && (c.x - mouse.x) * (c.x - mouse.x) + (c.y - mouse.y) * (c.y - mouse.y) <=
                                             radius * radius * 3.0f;
            if (over) hover = static_cast<int>(i);
            const ImVec4 fill = pin.notePath.empty() ? p.textMuted : (pin.leaflet ? p.danger : p.accent);
            dl->AddCircleFilled(c, over ? radius * 1.3f : radius, ImGui::GetColorU32(fill));
            dl->AddCircle(c, over ? radius * 1.3f : radius, IM_COL32(0, 0, 0, 200), 0, 1.5f);
            const ImVec2 ts = ImGui::CalcTextSize(pin.name.c_str());
            const ImVec2 at2(c.x - ts.x * 0.5f, c.y + radius + 3);
            dl->AddRectFilled(ImVec2(at2.x - 3, at2.y - 1), ImVec2(at2.x + ts.x + 3, at2.y + ts.y + 1),
                              IM_COL32(0, 0, 0, 150), 3.0f);
            dl->AddText(at2, IM_COL32(255, 255, 255, 235), pin.name.c_str());
        }
    }
    dl->PopClipRect();
    if (hover >= 0) {
        const MapPin& pin = m.pins[static_cast<std::size_t>(hover)];
        ImGui::SetMouseCursor(pin.notePath.empty() ? ImGuiMouseCursor_Arrow : ImGuiMouseCursor_Hand);
        ui::ShowTooltip(pin.notePath.empty() ? pin.name.c_str() : (pin.name + "\nClick to open the note").c_str());
        if (!pin.notePath.empty() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
            ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x == 0 &&
            ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).y == 0)
            OpenNoteInBrowser(ctx, pin.notePath);
    }
}

} // namespace MyApp
