// "Route on a map" window for the travel calculator: pick a map image (a vault image, a
// Leaflet block's map or any file), set its scale by clicking two points a known distance
// apart, then click waypoints. The total in miles can be sent to the travel calculator.

#include "ui/map_route_internal.h"

#include "core/calendar.h"
#include "core/campaign.h"  // safeNoteName
#include "core/fivetools.h" // readTextFile
#include "core/map_route.h"
#include "core/note.h"
#include "core/note_links.h"
#include "core/rng.h"
#include "core/routes_note.h"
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
#include "ui/world_view.h"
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

namespace MyApp {

namespace mr {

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
    const int generation = WorldViewGeneration();
    if (generation == s.generation) return;
    s.generation = generation;
    s.choices.clear();
    if (vault.ready()) {
        const dnd::VaultIndex& index = vault.index();
        for (const auto& note : index.notes()) {
            if (!InShownWorld(note.path)) continue;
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
                c.map = map;
                s.choices.push_back(std::move(c));
            }
        }
        const std::size_t leafletMaps = s.choices.size();
        for (const auto& rel : index.attachments()) {
            const bool listed =
                std::any_of(s.choices.begin(), s.choices.begin() + static_cast<std::ptrdiff_t>(leafletMaps),
                            [&rel](const MapChoice& c) { return c.key == rel; });
            if (isImage(rel) && !listed && InShownWorld(rel))
                s.choices.push_back({rel, index.absolutePath(rel), rel, {}, {}});
        }
        // The scale of maps made in the app is in their note (#260).
        for (const auto& note : index.notes()) {
            const auto text = index.text(note.path);
            if (!text || text->find("```dnd-map") == std::string::npos) continue;
            if (const auto places = dnd::findMapBlock(*text); places && places->scale.valid())
                for (auto& c : s.choices)
                    if (c.key == places->map && !c.leaflet.valid()) c.leaflet = places->scale;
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
            if (s.mode == 1 && currentScale(s).valid() && s.calibration.empty()) s.mode = 5;
        }
}

void selectMap(MapRouteState& s, const std::string& path, const std::string& key, const dnd::MapScale& leaflet) {
    s.path = path;
    s.key = key;
    s.leafletScale = leaflet;
    s.route.clear();
    s.legs.clear();
    s.undo.clear();
    s.redo.clear();
    s.dragPoint = -1;
    s.calibration.clear();
    s.ruler.clear();
    s.editing.clear();
    s.routeName.clear();
    s.routeColor.clear();
    s.zoom = 0.0f;
    s.terrainCell = 0;
    s.brushPixels = 0;
    // A map without a scale starts in "set the scale" mode, else just panning.
    const auto it = s.saved.find(key);
    s.mode = (it != s.saved.end() && it->second.valid()) || leaflet.valid() ? 5 : 1;
}

dnd::MapScale currentScale(const MapRouteState& s) {
    const auto it = s.saved.find(s.key);
    if (it != s.saved.end() && it->second.valid()) return it->second;
    return s.leafletScale;
}

// The terrain cell size in map pixels: the painted grid's, else the chosen or automatic one.
int currentTerrainCell(const MapRouteState& s) {
    if (s.places.terrain.cell > 0) return s.places.terrain.cell;
    return s.terrainCell > 0 ? s.terrainCell : s.autoTerrainCell;
}

ImVec4 terrainColor(dnd::Terrain t) {
    static const ImVec4 colors[] = {
        {0.80f, 0.70f, 0.50f, 1}, {0.70f, 0.55f, 0.35f, 1}, {0.60f, 0.85f, 0.45f, 1}, {0.15f, 0.55f, 0.20f, 1},
        {0.65f, 0.60f, 0.30f, 1}, {0.55f, 0.50f, 0.50f, 1}, {0.30f, 0.45f, 0.30f, 1}, {0.95f, 0.80f, 0.40f, 1},
        {0.90f, 0.95f, 1.00f, 1}, {0.35f, 0.65f, 0.95f, 1}, {0.15f, 0.35f, 0.80f, 1},
    };
    static_assert(sizeof(colors) / sizeof(colors[0]) == static_cast<std::size_t>(dnd::Terrain::Count));
    return colors[static_cast<int>(t)];
}

// Sets the terrain of leg i from the painted map, if the leg crosses painted cells.
void legTerrainFromMap(MapRouteState& s, std::size_t i) {
    if (i >= s.legs.size() || i + 1 >= s.route.size()) return;
    const auto& a = s.route[i];
    const auto& b = s.route[i + 1];
    if (const auto t = dnd::dominantTerrain(s.places.terrain, a.x, a.y, b.x, b.y)) s.legs[i].terrain = *t;
}

// Keeps one leg per pair of waypoints; new legs copy the last one (on foot, open ground at first).
void fitLegs(MapRouteState& s) {
    const std::size_t want = s.route.size() < 2 ? 0 : s.route.size() - 1;
    const dnd::RouteLeg last = s.legs.empty() ? dnd::RouteLeg{} : s.legs.back();
    s.legs.resize(want, last);
}

dnd::TravelSpeeds travelSpeeds() { return dnd::parseTravelSpeeds(settings().travelSpeeds); }

dnd::MapScale currentScale(const MapRouteState& s);

std::vector<double> legMilesOf(MapRouteState& s) {
    fitLegs(s);
    const dnd::MapScale scale = currentScale(s);
    std::vector<double> miles;
    for (std::size_t i = 0; i + 1 < s.route.size(); ++i)
        miles.push_back(scale.miles(dnd::routePixels({s.route[i], s.route[i + 1]})));
    return miles;
}

// The journey along the current route (needs a scale).
dnd::JourneyResult planCurrentJourney(MapRouteState& s) {
    return dnd::planJourney(legMilesOf(s), s.legs, travelSpeeds(), s.journey);
}

// The party's position on the route during a journey.
dnd::JourneyPosition partyPosition(MapRouteState& s, dnd::MapPoint* at) {
    const dnd::JourneyPosition pos = dnd::positionAtMiles(legMilesOf(s), s.trip.miles);
    if (at && !s.route.empty()) {
        if (pos.leg + 1 >= s.route.size()) {
            *at = s.route.back();
        } else {
            const auto& a = s.route[pos.leg];
            const auto& b = s.route[pos.leg + 1];
            *at = {a.x + (b.x - a.x) * pos.t, a.y + (b.y - a.y) * pos.t};
        }
    }
    return pos;
}

std::string formatDays(double hours, int days) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.1f hours, %d day%s", hours, days, days == 1 ? "" : "s");
    return text;
}

// Call before changing the route, so the change can be undone.
void beginEdit(MapRouteState& s) {
    s.undo.push_back({s.route, s.legs, std::nullopt});
    if (s.undo.size() > 200) s.undo.erase(s.undo.begin());
    s.redo.clear();
}

void beginTerrainEdit(MapRouteState& s) {
    s.undo.push_back({s.route, s.legs, s.places.terrain});
    // Terrain copies can be big: only the last 30 terrain steps are kept.
    int terrainSteps = 0;
    for (auto it = s.undo.rbegin(); it != s.undo.rend(); ++it)
        if (it->terrain && ++terrainSteps > 30) {
            s.undo.erase(std::next(it).base());
            break;
        }
    if (s.undo.size() > 200) s.undo.erase(s.undo.begin());
    s.redo.clear();
}

namespace {
// Undo or redo one step: what's there now goes to the other list, the step comes back.
void stepBack(MapRouteState& s, std::vector<MapRouteState::Snapshot>& from, std::vector<MapRouteState::Snapshot>& to) {
    if (from.empty()) return;
    MapRouteState::Snapshot step = std::move(from.back());
    from.pop_back();
    to.push_back({s.route, s.legs, step.terrain ? std::optional<dnd::TerrainGrid>(s.places.terrain) : std::nullopt});
    s.route = std::move(step.points);
    s.legs = std::move(step.legs);
    if (step.terrain) {
        s.places.terrain = std::move(*step.terrain);
        withMapInVault(s, "Painted terrain is kept in the map's note", [](MapRouteState& st) { savePlaces(st); });
    }
}
} // namespace

void undoEdit(MapRouteState& s) { stepBack(s, s.undo, s.redo); }

void redoEdit(MapRouteState& s) { stepBack(s, s.redo, s.undo); }

constexpr const char* kRouteColors[] = {"#d4a24c", "#5fa8d3", "#e07a5f", "#81b29a", "#b388eb", "#f2cc8f"};

ImVec4 colorFromHex(const std::string& hex, const ImVec4& fallback) {
    unsigned int r = 0, g = 0, b = 0;
    if (hex.size() != 7 || hex[0] != '#' || std::sscanf(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) != 3)
        return fallback;
    return ImVec4(static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, 1.0f);
}

bool inVault(const MapRouteState& s) {
    return vaultStore().ready() && !s.key.empty() && !std::filesystem::u8path(s.key).is_absolute();
}

// Saved routes (notes with a dnd-route block) for the current map, rescanned when the vault changes.
void loadRoutes(MapRouteState& s) {
    if (!vaultStore().ready()) {
        s.routes.clear();
        return;
    }
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.routesGeneration == index.generation() && s.routesKey == s.key) return;
    if (s.terrainDirty && s.routesKey == s.key) return; // mid-stroke: reload once the paint is saved
    std::vector<LoadedRoute> found;
    s.places = {s.key, {}, {}, false};
    s.placesNote.clear();
    for (const auto& note : index.notes()) {
        const auto text = index.text(note.path);
        if (!text) continue;
        if (text->find("```dnd-map") != std::string::npos)
            if (auto places = dnd::findMapBlock(*text); places && places->map == s.key) {
                s.places = std::move(*places);
                dnd::followNotes(index, s.places, note.path);
                s.placesNote = note.path;
            }
        if (text->find("```dnd-route") == std::string::npos) continue;
        const auto route = dnd::findRouteBlock(*text);
        if (!route || route->map != s.key) continue;
        LoadedRoute loaded{note.path, *route, true};
        for (const auto& old : s.routes)
            if (old.path == note.path) loaded.shown = old.shown;
        found.push_back(std::move(loaded));
    }
    s.routes = std::move(found);
    s.routesGeneration = index.generation();
    s.routesKey = s.key;
}

// A colour the map's other routes don't use yet.
std::string freeColor(const MapRouteState& s) {
    for (const char* c : kRouteColors)
        if (std::none_of(s.routes.begin(), s.routes.end(), [c](const LoadedRoute& r) { return r.route.color == c; }))
            return c;
    return kRouteColors[s.routes.size() % std::size(kRouteColors)];
}

std::vector<SnapPoint> snapPoints(const MapRouteState& s, bool withRoutes) {
    std::vector<SnapPoint> out;
    out.reserve(s.places.places.size());
    for (const auto& p : s.places.places) out.push_back({p.at, p.note.empty() ? p.name : p.note});
    if (s.choice >= 0 && s.choice < static_cast<int>(s.choices.size())) {
        const dnd::LeafletMap& map = s.choices[static_cast<std::size_t>(s.choice)].map;
        const Texture tex = map.markers.empty() ? Texture{} : LoadTexture(s.path);
        if (tex.valid())
            for (const auto& m : map.markers)
                out.push_back({dnd::leafletMarkerPixel(map, m, tex.width, tex.height), m.link});
    }
    if (withRoutes)
        for (const auto& r : s.routes)
            if (r.shown && r.path != s.editing)
                for (const auto& pt : r.route.points) out.push_back({pt, ""});
    return out;
}

// The snap spot within `radius` of `at`, or nullptr.
const SnapPoint* snapAt(const std::vector<SnapPoint>& points, const dnd::MapPoint& at, double radius) {
    std::vector<dnd::MapPoint> spots;
    spots.reserve(points.size());
    for (const auto& p : points) spots.push_back(p.at);
    const int i = dnd::nearestPoint(spots, at, radius);
    return i < 0 ? nullptr : &points[static_cast<std::size_t>(i)];
}

// A stop name for each waypoint sitting on a place or marker ("" otherwise).
std::vector<std::string> routeStops(const MapRouteState& s) {
    const auto points = snapPoints(s, false);
    std::vector<std::string> stops;
    for (const auto& pt : s.route) {
        const SnapPoint* hit = snapAt(points, pt, 0.75);
        stops.push_back(hit ? hit->name : "");
    }
    return stops;
}

void savePlaces(MapRouteState& s) {
    const dnd::VaultIndex& index = vaultStore().index();
    std::string rel = s.placesNote;
    if (rel.empty()) {
        const std::string folder = LayoutFolder("map");
        rel = (folder.empty() ? "" : folder + "/") + "Map - " +
              dnd::safeNoteName(std::filesystem::u8path(s.key).stem().u8string()) + ".md";
    }
    s.places.map = s.key;
    dnd::followNotes(index, s.places, rel);
    // In the note there is, what the user wrote stays.
    const auto now = s.placesNote.empty() ? std::nullopt : dnd::readFile(index.absolutePath(rel));
    const bool update = now && dnd::findMapBlock(*now);
    if (!SaveOrToast(index.absolutePath(rel), update ? dnd::updateMapNote(*now, s.places) : dnd::mapNoteText(s.places),
                     "the places")) {
        return;
    }
    if (s.placesNote.empty()) Toast("Places and terrain are kept in " + rel, ToastKind::Success);
    s.placesNote = rel;
    WantRoutesNote();
    vaultStore().refreshSoon();
}

void saveRoute(MapRouteState& s, bool quiet) {
    const dnd::VaultIndex& index = vaultStore().index();
    fitLegs(s);
    dnd::SavedRoute route;
    route.name = dnd::trim(s.routeName);
    route.map = s.key;
    route.color = s.routeColor.empty() ? freeColor(s) : s.routeColor;
    route.points = s.route;
    route.stops = routeStops(s);
    route.legs = s.legs;
    route.journey = s.trip.active;
    route.journeyDay = s.trip.day;
    route.journeyMiles = s.trip.miles;
    route.journeyOptions = s.journey;
    route.journeyLog = s.trip.log;
    if (route.name.empty()) route.name = "Route";
    std::string rel = s.editing;
    if (rel.empty()) {
        const std::string folder = LayoutFolder("route");
        rel = (folder.empty() ? "" : folder + "/") + dnd::safeNoteName(route.name) + ".md";
        if (dnd::fileStamp(index.absolutePath(rel)).exists) {
            Toast("A note called " + rel + " already exists: pick another name", ToastKind::Warning);
            return;
        }
    }
    if (!SaveOrToast(index.absolutePath(rel), dnd::routeNoteText(route, currentScale(s), travelSpeeds()),
                     "the route")) {
        return;
    }
    if (!quiet) Toast((s.editing.empty() ? "Created " : "Saved ") + rel, ToastKind::Success);
    s.editing = rel;
    s.routeColor = route.color;
    WantRoutesNote();
    vaultStore().refreshSoon();
}

// Maps from outside the vault are copied into its maps folder before a route can be saved.
void copyMapIntoVault(MapRouteState& s, const std::function<void(MapRouteState&)>& then) {
    const dnd::VaultIndex& index = vaultStore().index();
    const std::string folder = LayoutFolder("map");
    const std::string name = std::filesystem::u8path(s.path).filename().u8string();
    const std::string rel = (folder.empty() ? "" : folder + "/") + name;
    std::error_code ec;
    const auto target = std::filesystem::u8path(index.absolutePath(rel));
    std::filesystem::create_directories(target.parent_path(), ec);
    if (!std::filesystem::exists(target, ec)) std::filesystem::copy_file(std::filesystem::u8path(s.path), target, ec);
    if (ec) {
        Toast("Couldn't copy the map: " + ec.message(), ToastKind::Error);
        return;
    }
    if (const auto it = s.saved.find(s.key); it != s.saved.end()) { // keep its scale
        s.saved[rel] = it->second;
        dnd::writeFileAtomic(scalesPath(), dnd::serializeMapScales(s.saved));
    }
    s.path = target.u8string();
    s.key = rel;
    vaultStore().refreshSoon();
    Toast("Copied the map to " + rel, ToastKind::Success);
    if (then) then(s);
}

// Runs `action` once the map is in the vault (asking to copy it in first).
void withMapInVault(MapRouteState& s, const std::string& why, const std::function<void(MapRouteState&)>& action) {
    if (inVault(s)) {
        action(s);
        return;
    }
    const std::string folder = LayoutFolder("map");
    ui::RequestConfirm("Copy the map into your vault?",
                       why + ", so this image will be copied to " +
                           (folder.empty() ? std::string("the vault") : folder) + " first.",
                       "Copy and continue", [action] { copyMapIntoVault(state(), action); });
}

} // namespace mr

namespace {
bool routesNoteWanted = false;
}

void WantRoutesNote() { routesNoteWanted = true; }

void KeepRoutesNote() {
    static int seen = -1;
    VaultStore& store = vaultStore();
    if (!store.ready() || store.busy()) return;
    const dnd::VaultIndex& vault = store.index();
    if (vault.generation() == seen) return; // what was just saved is in the next one
    seen = vault.generation();
    std::string rel = dnd::findRoutesNote(vault), existing;
    if (!rel.empty()) {
        const auto text = dnd::readFile(vault.absolutePath(rel));
        if (!text || text->empty()) return;
        existing = *text;
    } else if (!routesNoteWanted) {
        return;
    } else {
        const std::string folder = LayoutFolder("route"), at = folder.empty() ? "" : folder + "/";
        rel = at + "Routes.md";
        if (dnd::fileStamp(vault.absolutePath(rel)).exists) rel = at + "Routes and maps.md"; // a note of the user's own
        if (dnd::fileStamp(vault.absolutePath(rel)).exists) return;
    }
    const std::string text = dnd::routesNoteText(existing, vault, rel);
    if (text.empty()) return; // the saved note isn't read yet
    routesNoteWanted = false;
    if (text == existing) return;
    if (SaveOrToast(vault.absolutePath(rel), text, "the note of all routes")) store.refreshSoon();
}

using namespace mr;

void OpenMapRoute(const std::string& image) {
    MapRouteState& s = state();
    s.open = true;
    s.pendingImage = image;
}

int TakeJourneyDays() {
    const int days = state().pendingDays;
    state().pendingDays = 0;
    return days;
}

bool DrawMapRouteWindow(float* miles) {
    MapRouteState& s = state();
    if (std::string file; s.picker.done(file)) {
        if (!file.empty()) {
            loadSaved(s);
            selectMap(s, file, file, {});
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
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 70, ImGui::GetFontSize() * 40), ImGuiCond_FirstUseEver);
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
    DrawAllWorldsSwitch();
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FOLDER_OPEN "  File..."));
    ImGui::BeginDisabled(s.picker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FOLDER_OPEN "  File...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.picker.openFile("Choose a map image", start,
                          std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp"});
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
    // Pan comes first on screen; the others keep their numbers (s.mode 5 is shown at 0).
    const char* modes[] = {ICON_FA_HAND "  Pan",
                           ICON_FA_ROUTE "  Route",
                           ICON_FA_RULER "  Set scale",
                           ICON_FA_RULER_HORIZONTAL "  Ruler",
                           ICON_FA_LOCATION_DOT "  Places",
                           ICON_FA_PAINTBRUSH "  Terrain"};
    const bool town = dnd::isTownScale(currentScale(s)); // no terrain, days or ships there (#264)
    if (town && s.mode == 4) s.mode = 5;
    int shownMode = s.mode == 5 ? 0 : s.mode + 1;
    if (ui::SegmentedControl("mode", modes, town ? 5 : 6, &shownMode)) {
        s.mode = shownMode == 0 ? 5 : shownMode - 1;
        s.calibration.clear();
        s.ruler.clear();
    }
    ui::FlowSameLine(ImGui::GetFrameHeight());
    ImGui::BeginDisabled(s.undo.empty());
    if (ui::IconButton(ICON_FA_ROTATE_LEFT, "Undo (Ctrl+Z)")) undoEdit(s);
    ImGui::EndDisabled();
    ui::FlowSameLine(ImGui::GetFrameHeight());
    ImGui::BeginDisabled(s.redo.empty());
    if (ui::IconButton(ICON_FA_ROTATE_RIGHT, "Redo (Ctrl+Y)")) redoEdit(s);
    ImGui::EndDisabled();
    ui::FlowSameLine(ImGui::GetFrameHeight());
    ImGui::BeginDisabled(s.route.empty());
    if (ui::IconButton(ICON_FA_TRASH, "Clear the route")) {
        beginEdit(s);
        s.route.clear();
        s.legs.clear();
    }
    ImGui::EndDisabled();
    if (ShortcutPressed("route.undo", ImGuiInputFlags_None)) undoEdit(s);
    if (ShortcutPressed("route.redo", ImGuiInputFlags_None) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z))
        redoEdit(s);
    ui::FlowSameLine(ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_EXPAND, "Fit the map to the window")) s.zoom = 0.0f;
    ui::FlowSameLine(ImGui::GetFrameHeight());
    ImGui::BeginDisabled(s.route.size() < 2);
    if (ui::IconButton(ICON_FA_MAGNIFYING_GLASS_LOCATION, "Fit the route (F)")) s.fitRoute = true;
    ImGui::EndDisabled();

    loadRoutes(s);
    DrawTravelTo(s);
    DrawSavedRoutes(s);
    ImGui::SameLine(0, 16);
    const dnd::MapScale scale = currentScale(s);
    const bool fromLeaflet = !(s.saved.count(s.key) && s.saved.at(s.key).valid()) && s.leafletScale.valid();
    if (scale.valid()) {
        char text[128];
        std::snprintf(text, sizeof(text), "Scale: 100 px = %.3g %s%s", scale.unitsPerPixel * 100, scale.unit.c_str(),
                      fromLeaflet ? " (from the map's note)" : "");
        ImGui::TextColored(p.textMuted, "%s", text);
        if (s.mode == 2 && s.ruler.size() == 2) {
            ImGui::SameLine(0, 16);
            ImGui::TextColored(p.success, ICON_FA_RULER_HORIZONTAL "  Ruler: %s",
                               formatDistance(scale, dnd::routePixels(s.ruler)).c_str());
        }
    } else {
        ui::WrapText(p.warning, ICON_FA_RULER "  Set the scale first: click two points a known distance apart.");
    }

    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    DrawCanvas(s, ImVec2(avail.x, std::max(ImGui::GetFontSize() * 8, avail.y - footer)));
    DrawDistancePopup(s);
    DrawPlacePopup(s);

    // Total and "send to the travel calculator".
    const double pixels = dnd::routePixels(s.route);
    ImGui::AlignTextToFramePadding();
    if (s.route.size() < 2) {
        ImGui::TextColored(p.textMuted, "%s",
                           s.mode == 5 ? "Drag to move, scroll to zoom. Pick Route to place waypoints."
                                       : "Click the map to place waypoints.");
    } else if (!scale.valid()) {
        ImGui::Text("%d waypoints, %.0f px (set the scale to get the distance)", static_cast<int>(s.route.size()),
                    pixels);
    } else if (dnd::isTownScale(scale)) {
        ImGui::Text("Route: %s", formatDistance(scale, pixels).c_str());
        ImGui::SameLine();
        ImGui::TextColored(p.textMuted, "%s on foot", walkingTime(s, scale, pixels).c_str());
        const char* paces[] = {"Slow", "Normal", "Fast"};
        int pace = static_cast<int>(s.walkPace);
        ImGui::SameLine(0, 16);
        if (ui::SegmentedControl("##walk_pace", paces, 3, &pace)) s.walkPace = static_cast<dnd::JourneyPace>(pace);
        ui::Tooltip("200, 300 or 400 feet a minute");
        if (s.trip.active) { // begun before the map was in feet: it can still be ended
            ImGui::SameLine();
            DrawJourneyControls(s);
        }
    } else {
        const double total = scale.miles(pixels);
        char text[128];
        std::snprintf(text, sizeof(text), "Route: %s", formatMiles(total).c_str());
        ImGui::TextUnformatted(text);
        if (scale.unit != "mi") {
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "(%.1f %s)", pixels * scale.unitsPerPixel, scale.unit.c_str());
        }
        if (s.route.size() >= 2) {
            const dnd::JourneyResult journey = planCurrentJourney(s);
            ImGui::SameLine();
            ImGui::TextColored(p.textMuted, "%s", formatDays(journey.hours, journey.wholeDays).c_str());
            ui::Tooltip("At the pace and terrain set under Legs");
        }
        ImGui::SameLine();
        DrawJourneyControls(s);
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
