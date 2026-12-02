// "Route on a map" window for the travel calculator: pick a map image (a vault image, a
// Leaflet block's map or any file), set its scale by clicking two points a known distance
// apart, then click waypoints. The total in miles can be sent to the travel calculator.

#include "core/fivetools.h" // readTextFile
#include "core/map_route.h"
#include "core/note.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/user_paths.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <portable-file-dialogs.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp {

namespace {

struct MapChoice {
    std::string label;
    std::string path; // absolute
    std::string key;  // saved-scale key (vault-relative path, or the absolute path)
    dnd::MapScale leaflet;
};

struct MapRouteState {
    bool open = false;
    int generation = -1; // vault generation the choices were built for
    std::vector<MapChoice> choices;
    std::vector<std::string> labels;
    int choice = -1;
    std::string path, key; // current map
    dnd::MapScale leafletScale;
    std::map<std::string, dnd::MapScale> saved;
    bool savedLoaded = false;
    std::vector<dnd::MapPoint> route;
    int mode = 0; // 0 route, 1 set the scale
    std::vector<dnd::MapPoint> calibration;
    float calibrationDistance = 10.0f;
    int calibrationUnit = 0;
    bool askDistance = false;
    float zoom = 0.0f; // screen pixels per image pixel; 0 = fit on the next frame
    ImVec2 offset;     // image origin relative to the canvas
    std::unique_ptr<pfd::open_file> picker;
    std::string pendingImage; // set by OpenMapRoute(image)
};

constexpr const char* kUnits[] = {"mi", "km", "leagues", "ft"};

MapRouteState& state() {
    static MapRouteState s;
    return s;
}

std::string scalesPath() { return dnd::userFile("map_scales.txt"); }

void loadSaved(MapRouteState& s) {
    if (s.savedLoaded) return;
    s.savedLoaded = true;
    if (const auto text = dnd::readTextFile(scalesPath())) {
        std::istringstream in(*text);
        s.saved = dnd::parseMapScales(in);
    }
}

dnd::MapScale currentScale(const MapRouteState& s);

bool isImage(const std::string& path) {
    const std::string ext = dnd::toLower(std::filesystem::u8path(path).extension().u8string());
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".gif" || ext == ".bmp" || ext == ".webp";
}

// Leaflet maps first (with their scale), then every image in the vault.
void buildChoices(MapRouteState& s) {
    VaultStore& vault = vaultStore();
    const int generation = vault.ready() ? vault.index().generation() : -2;
    if (generation == s.generation) return;
    s.generation = generation;
    s.choices.clear();
    if (vault.ready()) {
        const dnd::VaultIndex& index = vault.index();
        for (const auto& note : index.notes()) {
            const auto text = index.text(note.path);
            if (!text || text->find("leaflet") == std::string::npos) continue;
            for (const auto& map : dnd::findLeafletMaps(*text)) {
                const std::string rel = index.resolveAttachment(map.image, note.path);
                if (rel.empty()) continue;
                MapChoice c;
                c.label = ICON_FA_MAP "  " + note.title + ": " + std::filesystem::u8path(rel).filename().u8string();
                c.path = index.absolutePath(rel);
                c.key = rel;
                if (map.scale > 0) c.leaflet = {map.scale, map.unit.empty() ? "mi" : map.unit};
                s.choices.push_back(std::move(c));
            }
        }
        const std::size_t leafletMaps = s.choices.size();
        for (const auto& rel : index.attachments()) {
            const bool listed =
                std::any_of(s.choices.begin(), s.choices.begin() + static_cast<std::ptrdiff_t>(leafletMaps),
                            [&rel](const MapChoice& c) { return c.key == rel; });
            if (isImage(rel) && !listed) s.choices.push_back({rel, index.absolutePath(rel), rel, {}});
        }
    }
    s.labels.clear();
    s.labels.reserve(s.choices.size());
    for (const auto& c : s.choices) s.labels.push_back(c.label);
    s.choice = -1;
    // The open map may have been chosen before the vault was ready: pick up its key and Leaflet scale.
    for (std::size_t i = 0; i < s.choices.size() && s.choice < 0; ++i)
        if (s.choices[i].path == s.path) {
            s.choice = static_cast<int>(i);
            s.key = s.choices[i].key;
            s.leafletScale = s.choices[i].leaflet;
            if (s.mode == 1 && currentScale(s).valid() && s.calibration.empty()) s.mode = 0;
        }
}

void selectMap(MapRouteState& s, const std::string& path, const std::string& key, const dnd::MapScale& leaflet) {
    s.path = path;
    s.key = key;
    s.leafletScale = leaflet;
    s.route.clear();
    s.calibration.clear();
    s.zoom = 0.0f;
    // A map without a scale starts in "set the scale" mode.
    const auto it = s.saved.find(key);
    s.mode = (it != s.saved.end() && it->second.valid()) || leaflet.valid() ? 0 : 1;
}

dnd::MapScale currentScale(const MapRouteState& s) {
    const auto it = s.saved.find(s.key);
    if (it != s.saved.end() && it->second.valid()) return it->second;
    return s.leafletScale;
}

std::string formatMiles(double miles) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), miles < 10 ? "%.1f mi" : "%.0f mi", miles);
    return buffer;
}

void DrawDistancePopup(MapRouteState& s) {
    if (s.askDistance) {
        ImGui::OpenPopup("Map distance");
        s.askDistance = false;
    }
    if (!ImGui::BeginPopup("Map distance")) return;
    ImGui::TextUnformatted("How far apart are the two points?");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    const bool enter =
        ImGui::InputFloat("##distance", &s.calibrationDistance, 0, 0, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
    s.calibrationDistance = std::max(0.0f, s.calibrationDistance);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
    ImGui::Combo("##unit", &s.calibrationUnit, kUnits, static_cast<int>(std::size(kUnits)));
    ImGui::BeginDisabled(s.calibrationDistance <= 0 || s.calibration.size() < 2);
    if (ui::PrimaryButton("Set scale") || (enter && s.calibrationDistance > 0 && s.calibration.size() == 2)) {
        s.saved[s.key] =
            dnd::calibrateScale(s.calibration[0], s.calibration[1], s.calibrationDistance, kUnits[s.calibrationUnit]);
        std::string error;
        if (dnd::writeFileAtomic(scalesPath(), dnd::serializeMapScales(s.saved), &error))
            Toast("Scale saved for this map", ToastKind::Success);
        else
            Toast("Couldn't save the scale: " + error, ToastKind::Error);
        s.calibration.clear();
        s.mode = 0;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        s.calibration.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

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
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();
    const float texW = static_cast<float>(tex.width), texH = static_cast<float>(tex.height);
    if (s.zoom <= 0.0f) {
        s.zoom = std::min(size.x / texW, size.y / texH);
        s.offset = ImVec2((size.x - texW * s.zoom) * 0.5f, (size.y - texH * s.zoom) * 0.5f);
    }
    const ImVec2 mouse(io.MousePos.x - origin.x, io.MousePos.y - origin.y);
    if (hovered && io.MouseWheel != 0.0f) { // zoom around the cursor
        const ImVec2 at((mouse.x - s.offset.x) / s.zoom, (mouse.y - s.offset.y) / s.zoom);
        s.zoom = std::clamp(s.zoom * std::pow(1.15f, io.MouseWheel), 0.02f, 20.0f);
        s.offset = ImVec2(mouse.x - at.x * s.zoom, mouse.y - at.y * s.zoom);
    }
    if (ImGui::IsItemActive() &&
        (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle))) {
        s.offset.x += io.MouseDelta.x;
        s.offset.y += io.MouseDelta.y;
    }
    const dnd::MapPoint at{(mouse.x - s.offset.x) / s.zoom, (mouse.y - s.offset.y) / s.zoom};
    const bool onImage = at.x >= 0 && at.y >= 0 && at.x <= texW && at.y <= texH;
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && onImage) {
        if (s.mode == 0) {
            s.route.push_back(at);
        } else {
            if (s.calibration.size() >= 2) s.calibration.clear();
            s.calibration.push_back(at);
            if (s.calibration.size() == 2) s.askDistance = true;
        }
    }
    // A right click without dragging removes the last point.
    if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && io.MouseDragMaxDistanceSqr[1] < 16.0f) {
        if (s.mode == 0 && !s.route.empty()) s.route.pop_back();
        if (s.mode == 1 && !s.calibration.empty()) s.calibration.pop_back();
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
    drawPath(s.route, p.accent);
    drawPath(s.calibration, p.info);
    // Preview of the next segment under the cursor.
    if (hovered && onImage) {
        const auto& points = s.mode == 0 ? s.route : s.calibration;
        if (!points.empty() && (s.mode == 0 || points.size() < 2))
            dl->AddLine(screen(points.back()), io.MousePos,
                        ImGui::GetColorU32(ui::WithAlpha(s.mode == 0 ? p.accent : p.info, 0.5f)), 2.0f);
    }
    dl->PopClipRect();
    if (hovered)
        ui::Tooltip(s.mode == 0 ? "Click to add a waypoint, right-click to remove the last one.\n"
                                  "Scroll to zoom, drag with the right or middle button to pan."
                                : "Click two points a known distance apart\n(e.g. the ends of the map's scale bar).");
}

} // namespace

void OpenMapRoute(const std::string& image) {
    MapRouteState& s = state();
    s.open = true;
    s.pendingImage = image;
}

bool DrawMapRouteWindow(float* miles) {
    MapRouteState& s = state();
    if (s.picker && s.picker->ready(0)) {
        const auto files = s.picker->result();
        s.picker.reset();
        if (!files.empty()) {
            loadSaved(s);
            selectMap(s, files.front(), files.front(), {});
            s.choice = -1;
        }
    }
    if (!s.open) return false;
    loadSaved(s);
    buildChoices(s);
    if (!s.pendingImage.empty()) {
        const std::string path = std::filesystem::absolute(std::filesystem::u8path(s.pendingImage)).u8string();
        s.pendingImage.clear();
        selectMap(s, path, path, {});
        for (std::size_t i = 0; i < s.choices.size(); ++i)
            if (s.choices[i].path == path) {
                s.choice = static_cast<int>(i);
                selectMap(s, path, s.choices[i].key, s.choices[i].leaflet);
                break;
            }
    }

    bool sent = false;
    const Palette& p = palette();
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 52, ImGui::GetFontSize() * 38), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_ROUTE "  Route on a map###map_route", &s.open)) {
        ImGui::End();
        return false;
    }

    // Map picker.
    if (ui::SearchCombo("##map", s.labels, &s.choice, "Choose a map...", ImGui::GetFontSize() * 20)) {
        const MapChoice& c = s.choices[static_cast<std::size_t>(s.choice)];
        selectMap(s, c.path, c.key, c.leaflet);
    }
    ui::Tooltip("Maps from Leaflet blocks in your notes, then every image in the vault");
    ImGui::SameLine();
    ImGui::BeginDisabled(s.picker != nullptr || !pfd::settings::available());
    if (ImGui::Button(ICON_FA_FOLDER_OPEN "  File...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.picker = std::make_unique<pfd::open_file>(
            "Choose a map image", start, std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp"});
    }
    ImGui::EndDisabled();

    if (s.path.empty()) {
        ui::EmptyState(ICON_FA_MAP, vaultStore().ready()
                                        ? "Choose a map from your vault, or open an image file."
                                        : "Open a map image (or connect your vault to list its maps).");
        ImGui::End();
        return false;
    }

    ImGui::SameLine(0, 16);
    const char* modes[] = {ICON_FA_ROUTE "  Route", ICON_FA_RULER "  Set scale"};
    if (ui::SegmentedControl("mode", modes, 2, &s.mode)) s.calibration.clear();
    ImGui::SameLine();
    ImGui::BeginDisabled(s.route.empty());
    if (ui::IconButton(ICON_FA_ROTATE_LEFT, "Remove the last waypoint (or right-click the map)")) s.route.pop_back();
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_TRASH, "Clear the route")) s.route.clear();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_EXPAND, "Fit the map to the window")) s.zoom = 0.0f;

    const dnd::MapScale scale = currentScale(s);
    const bool fromLeaflet = !(s.saved.count(s.key) && s.saved.at(s.key).valid()) && s.leafletScale.valid();
    if (scale.valid()) {
        char text[128];
        std::snprintf(text, sizeof(text), "Scale: 100 px = %.3g %s%s", scale.unitsPerPixel * 100, scale.unit.c_str(),
                      fromLeaflet ? " (from the Leaflet block)" : "");
        ImGui::TextColored(p.textMuted, "%s", text);
    } else {
        ImGui::TextColored(p.warning, ICON_FA_RULER "  Set the scale first: click two points a known distance apart.");
    }

    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    DrawCanvas(s, ImVec2(avail.x, std::max(ImGui::GetFontSize() * 8, avail.y - footer)));
    DrawDistancePopup(s);

    // Total and "send to the travel calculator".
    const double pixels = dnd::routePixels(s.route);
    ImGui::AlignTextToFramePadding();
    if (s.route.size() < 2) {
        ImGui::TextColored(p.textMuted, "Click the map to place waypoints.");
    } else if (!scale.valid()) {
        ImGui::Text("%d waypoints, %.0f px (set the scale to get miles)", static_cast<int>(s.route.size()), pixels);
    } else {
        const double total = scale.miles(pixels);
        char text[128];
        std::snprintf(text, sizeof(text), "Route: %s", formatMiles(total).c_str());
        ImGui::TextUnformatted(text);
        if (scale.unit != "mi") {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "(%.1f %s)", pixels * scale.unitsPerPixel, scale.unit.c_str());
        }
        ImGui::SameLine();
        const std::string label = ICON_FA_ARROW_RIGHT "  Use " + formatMiles(total) + " for travel";
        if (ui::PrimaryButton(label.c_str())) {
            *miles = static_cast<float>(std::round(total * 10.0) / 10.0);
            Toast("Travel distance set to " + formatMiles(total), ToastKind::Success);
            sent = true;
        }
    }
    ImGui::End();
    return sent;
}

} // namespace MyApp
