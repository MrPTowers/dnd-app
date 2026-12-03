// "Route on a map" window for the travel calculator: pick a map image (a vault image, a
// Leaflet block's map or any file), set its scale by clicking two points a known distance
// apart, then click waypoints. The total in miles can be sent to the travel calculator.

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

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <portable-file-dialogs.h>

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

namespace {

struct MapChoice {
    std::string label;
    std::string path; // absolute
    std::string key;  // saved-scale key (vault-relative path, or the absolute path)
    dnd::MapScale leaflet;
    dnd::LeafletMap map; // the Leaflet block (markers), if it came from one
};

struct LoadedRoute {
    std::string path; // vault note
    dnd::SavedRoute route;
    bool shown = true;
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
    std::vector<dnd::RouteLeg> legs;                    // terrain and travel mode per leg (route.size() - 1)
    dnd::JourneyOptions journey;                        // pace, hours a day, ships at night
    int brush = static_cast<int>(dnd::Terrain::Forest); // terrain painting: Terrain::Count = erase
    int brushPixels = 0;                                // brush diameter in map pixels (0 = 3 cells)
    bool terrainDirty = false;                          // painted since the last save
    int terrainCell = 0;     // chosen cell size in image pixels for a map not painted yet (0 = automatic)
    int autoTerrainCell = 8; // the automatic cell size for the open map
    struct Journey {
        bool active = false;
        double miles = 0;    // distance covered so far
        float stopHours = 4; // "Stop early": hours travelled before camping
        std::string reason;  // why they stopped (encounter, detour...)
        int day = 1;         // journey day (1-based)
        std::vector<std::string> log;
    } trip;
    int pendingDays = 0; // days passed on the journey, for the World page clock
    struct Snapshot {
        std::vector<dnd::MapPoint> points;
        std::vector<dnd::RouteLeg> legs;
    };
    std::vector<Snapshot> undo, redo; // route edits
    int dragPoint = -1;               // waypoint being dragged
    bool panning = false;             // left-drag on empty map
    bool minimapDrag = false;         // dragging the view rectangle on the minimap
    bool fitRoute = false;            // fit the route (or the map) on the next frame
    int mode = 5;                     // 0 route, 1 set the scale, 2 ruler, 3 places, 4 terrain, 5 pan (no tool)
    std::vector<dnd::MapPoint> calibration;
    std::vector<dnd::MapPoint> ruler; // ruler mode: up to two points
    dnd::MapPlaces places;            // places marked on the current map
    std::string placesNote;           // their map note ("" = none yet)
    int placeEdit = -1;               // place being edited in the popup (-1 = a new one)
    dnd::MapPlace placeDraft;
    bool askPlace = false;
    std::vector<std::string> noteTitles; // for linking a place to a note
    std::vector<LoadedRoute> routes;     // saved routes on the current map
    int routesGeneration = -1;
    std::string routesKey;
    std::string editing;   // note of the saved route being edited ("" = a new route)
    std::string routeName; // name / colour for saving
    std::string routeColor;
    bool askSave = false;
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
                c.map = map;
                s.choices.push_back(std::move(c));
            }
        }
        const std::size_t leafletMaps = s.choices.size();
        for (const auto& rel : index.attachments()) {
            const bool listed =
                std::any_of(s.choices.begin(), s.choices.begin() + static_cast<std::ptrdiff_t>(leafletMaps),
                            [&rel](const MapChoice& c) { return c.key == rel; });
            if (isImage(rel) && !listed) s.choices.push_back({rel, index.absolutePath(rel), rel, {}, {}});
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
    s.undo.push_back({s.route, s.legs});
    if (s.undo.size() > 200) s.undo.erase(s.undo.begin());
    s.redo.clear();
}

void undoEdit(MapRouteState& s) {
    if (s.undo.empty()) return;
    s.redo.push_back({s.route, s.legs});
    s.route = s.undo.back().points;
    s.legs = s.undo.back().legs;
    s.undo.pop_back();
}

void redoEdit(MapRouteState& s) {
    if (s.redo.empty()) return;
    s.undo.push_back({s.route, s.legs});
    s.route = s.redo.back().points;
    s.legs = s.redo.back().legs;
    s.redo.pop_back();
}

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
    s.places = {s.key, {}, {}};
    s.placesNote.clear();
    for (const auto& note : index.notes()) {
        const auto text = index.text(note.path);
        if (!text) continue;
        if (text->find("```dnd-map") != std::string::npos)
            if (auto places = dnd::findMapBlock(*text); places && places->map == s.key) {
                s.places = std::move(*places);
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

// Spots waypoints snap to: marked places, Leaflet markers and (optionally) other routes' points.
struct SnapPoint {
    dnd::MapPoint at;
    std::string name; // "" for route points
};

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
    std::string error;
    if (!dnd::writeFileAtomic(index.absolutePath(rel), dnd::mapNoteText(s.places), &error)) {
        Toast("Couldn't save the places: " + error, ToastKind::Error);
        return;
    }
    if (s.placesNote.empty()) Toast("Places and terrain are kept in " + rel, ToastKind::Success);
    s.placesNote = rel;
    vaultStore().refreshSoon();
}

void saveRoute(MapRouteState& s, bool quiet = false) {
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
    std::string error;
    if (!dnd::writeFileAtomic(index.absolutePath(rel), dnd::routeNoteText(route, currentScale(s), travelSpeeds()),
                              &error)) {
        Toast("Couldn't save the route: " + error, ToastKind::Error);
        return;
    }
    if (!quiet) Toast((s.editing.empty() ? "Created " : "Saved ") + rel, ToastKind::Success);
    s.editing = rel;
    s.routeColor = route.color;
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

// Name a place and optionally link it to a note.
void DrawPlacePopup(MapRouteState& s) {
    if (s.askPlace) {
        ImGui::OpenPopup("Map place");
        s.askPlace = false;
        s.noteTitles.clear();
        if (vaultStore().ready())
            for (const auto& note : vaultStore().index().notes()) s.noteTitles.push_back(note.title);
        std::sort(s.noteTitles.begin(), s.noteTitles.end());
    }
    if (!ImGui::BeginPopup("Map place")) return;
    ImGui::TextUnformatted(s.placeEdit >= 0 ? "Edit the place" : "Mark a place");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    const bool enter = ImGui::InputTextWithHint("##place_name", "Name (e.g. Ravenmoor)", &s.placeDraft.name,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    int note = -1;
    for (std::size_t i = 0; i < s.noteTitles.size(); ++i)
        if (s.noteTitles[i] == s.placeDraft.note) note = static_cast<int>(i);
    if (ui::SearchCombo("##place_note", s.noteTitles, &note, "No linked note", ImGui::GetFontSize() * 16)) {
        s.placeDraft.note = note >= 0 ? s.noteTitles[static_cast<std::size_t>(note)] : "";
        if (dnd::trim(s.placeDraft.name).empty()) s.placeDraft.name = s.placeDraft.note;
    }
    ui::Tooltip("Link the place to its note: saved routes then link to it");
    ImGui::BeginDisabled(dnd::trim(s.placeDraft.name).empty());
    if (ui::PrimaryButton("Save") || (enter && !dnd::trim(s.placeDraft.name).empty())) {
        s.placeDraft.name = dnd::trim(s.placeDraft.name);
        const int edit = s.placeEdit;
        const dnd::MapPlace draft = s.placeDraft;
        withMapInVault(s, "Places are kept in a note for the map", [edit, draft](MapRouteState& st) {
            if (edit >= 0 && edit < static_cast<int>(st.places.places.size()))
                st.places.places[static_cast<std::size_t>(edit)] = draft;
            else
                st.places.places.push_back(draft);
            savePlaces(st);
        });
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (s.placeEdit >= 0 && ImGui::Button(ICON_FA_TRASH "  Remove")) {
        s.places.places.erase(s.places.places.begin() + s.placeEdit);
        savePlaces(s);
        ImGui::CloseCurrentPopup();
    }
    if (s.placeEdit >= 0) ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

bool TerrainCombo(const char* id, dnd::Terrain* terrain, float width) {
    int index = static_cast<int>(*terrain);
    ImGui::SetNextItemWidth(width);
    const bool changed = ImGui::Combo(
        id, &index, [](void*, int i) { return dnd::terrainName(static_cast<dnd::Terrain>(i)); }, nullptr,
        static_cast<int>(dnd::Terrain::Count));
    if (changed) *terrain = static_cast<dnd::Terrain>(index);
    return changed;
}

bool ModeCombo(const char* id, dnd::TravelMode* mode, float width) {
    int index = static_cast<int>(*mode);
    ImGui::SetNextItemWidth(width);
    const bool changed = ImGui::Combo(
        id, &index, [](void*, int i) { return dnd::travelModeName(static_cast<dnd::TravelMode>(i)); }, nullptr,
        static_cast<int>(dnd::TravelMode::Count));
    if (changed) *mode = static_cast<dnd::TravelMode>(index);
    return changed;
}

// The Legs popup: terrain and travel mode of each leg, and the speed of each mode.
void DrawLegsPopup(MapRouteState& s) {
    if (!ImGui::BeginPopup("##route_legs")) return;
    fitLegs(s);
    const dnd::MapScale scale = currentScale(s);
    dnd::TravelSpeeds speeds = travelSpeeds();
    const float combo = ImGui::GetFontSize() * 9.0f;
    const std::vector<std::string> stops = routeStops(s);
    auto stopName = [&](std::size_t i) {
        if (i < stops.size() && !stops[i].empty()) return stops[i];
        return i == 0                    ? std::string("Start")
               : i + 1 == s.route.size() ? std::string("End")
                                         : "Waypoint " + std::to_string(i + 1);
    };

    ui::SectionLabel("All legs");
    dnd::RouteLeg all = s.legs.empty() ? dnd::RouteLeg{} : s.legs.front();
    if (TerrainCombo("##all_terrain", &all.terrain, combo)) {
        beginEdit(s);
        for (auto& leg : s.legs) leg.terrain = all.terrain;
    }
    ImGui::SameLine();
    if (ModeCombo("##all_mode", &all.mode, combo)) {
        beginEdit(s);
        for (auto& leg : s.legs) leg.mode = all.mode;
    }
    ui::Tooltip("Set every leg at once");

    ImGui::Spacing();
    const int columns = scale.valid() ? 5 : 3;
    if (ImGui::BeginTable("##legs", columns, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Leg");
        ImGui::TableSetupColumn("Terrain");
        ImGui::TableSetupColumn("Travel");
        if (scale.valid()) {
            ImGui::TableSetupColumn("Miles");
            ImGui::TableSetupColumn("Hours");
        }
        ImGui::TableHeadersRow();
        double totalHours = 0;
        for (std::size_t i = 0; i < s.legs.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%d. %s - %s", static_cast<int>(i) + 1, stopName(i).c_str(), stopName(i + 1).c_str());
            ImGui::TableNextColumn();
            dnd::RouteLeg leg = s.legs[i];
            if (TerrainCombo("##terrain", &leg.terrain, combo)) {
                beginEdit(s);
                s.legs[i] = leg;
            }
            ImGui::TableNextColumn();
            if (ModeCombo("##mode", &leg.mode, combo)) {
                beginEdit(s);
                s.legs[i] = leg;
            }
            if (scale.valid()) {
                const double miles = scale.miles(dnd::routePixels({s.route[i], s.route[i + 1]}));
                const double hours = dnd::legHours(miles, s.legs[i], speeds, dnd::paceFactor(s.journey.pace));
                totalHours += hours;
                ImGui::TableNextColumn();
                ImGui::Text("%.1f", miles);
                ImGui::TableNextColumn();
                ImGui::Text("%.1f", hours);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
        if (scale.valid())
            ImGui::TextDisabled("%.1f hours of travel at this pace. Forest, hills, mountains, swamp and arctic "
                                "halve land speed.",
                                totalHours);
    }

    if (scale.valid()) {
        ImGui::Spacing();
        ui::SectionLabel("Journey");
        int pace = static_cast<int>(s.journey.pace);
        const char* paces[] = {"Slow", "Normal", "Fast"};
        if (ui::SegmentedControl("##pace", paces, 3, &pace)) s.journey.pace = static_cast<dnd::JourneyPace>(pace);
        ImGui::SameLine();
        float perDay = static_cast<float>(s.journey.hoursPerDay);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        if (ImGui::SliderFloat("##hours", &perDay, 1.0f, 16.0f, "%.0f hours a day")) s.journey.hoursPerDay = perDay;
        ui::Tooltip("Travel hours each day. Past 8 hours is a forced march.");
        const bool ships = std::any_of(s.legs.begin(), s.legs.end(),
                                       [](const auto& leg) { return leg.mode == dnd::TravelMode::Ship; });
        if (ships) {
            ImGui::SameLine();
            ImGui::Checkbox("Ships sail day and night", &s.journey.shipsAllDay);
            ui::Tooltip("A sailing ship with a full crew keeps going around the clock.");
        }
        const dnd::JourneyResult journey = planCurrentJourney(s);
        ImGui::Text("%s", formatDays(journey.hours, journey.wholeDays).c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", journey.paceEffect.c_str());
        std::string arrivals;
        for (std::size_t i = 1; i < journey.arrivalDay.size() && i < s.route.size(); ++i) {
            const bool named = i < stops.size() && !stops[i].empty();
            if (!named && i + 1 != s.route.size()) continue;
            arrivals +=
                (arrivals.empty() ? "" : ", ") + stopName(i) + " on day " + std::to_string(journey.arrivalDay[i]);
        }
        if (!arrivals.empty()) ImGui::TextWrapped("Arrive: %s", arrivals.c_str());
        if (!journey.navigation.empty()) {
            std::string nav;
            for (const auto& [terrain, dc] : journey.navigation)
                nav += (nav.empty() ? "" : ", ") + std::string(dnd::terrainName(terrain)) + " DC " + std::to_string(dc);
            ImGui::TextWrapped("Navigation (Wisdom (Survival) to avoid getting lost): %s", nav.c_str());
        }
        if (!journey.forcedMarchDcs.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, palette().warning);
            ImGui::TextWrapped("%s", dnd::forcedMarchText(journey.forcedMarchDcs).c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();
    }

    if (ImGui::TreeNode("Speeds (miles per hour at a normal pace)")) {
        bool changed = false;
        for (int m = 0; m < static_cast<int>(dnd::TravelMode::Count); ++m) {
            if (static_cast<dnd::TravelMode>(m) == dnd::TravelMode::Portal) continue;
            // Wide enough for "100.0" beside the - and + buttons, with the number centred in its box.
            const ImGuiStyle& style = ImGui::GetStyle();
            const float width = ImGui::GetFontSize() * 9.0f;
            const float box = width - 2 * (ImGui::GetFrameHeight() + style.ItemInnerSpacing.x);
            char text[16];
            std::snprintf(text, sizeof(text), "%.1f", speeds.mph[m]);
            const float pad = std::max(style.FramePadding.x, (box - ImGui::CalcTextSize(text).x) / 2);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, style.FramePadding.y));
            ImGui::SetNextItemWidth(width);
            changed |= ImGui::InputDouble(dnd::travelModeName(static_cast<dnd::TravelMode>(m)), &speeds.mph[m], 0.5,
                                          1.0, "%.1f");
            ImGui::PopStyleVar();
            speeds.mph[m] = std::clamp(speeds.mph[m], 0.1, 100.0);
        }
        if (ImGui::SmallButton("Reset to the rules")) {
            speeds = dnd::TravelSpeeds{};
            changed = true;
        }
        if (changed) {
            settings().travelSpeeds = serializeTravelSpeeds(speeds);
            saveSettings();
        }
        ImGui::TextDisabled("Rules: walking 3 mph (also mounts and wagons over a day), rowboat 1.5,\n"
                            "sailing ship 2, airship 8. Portals take no time.");
        ImGui::TreePop();
    }
    ImGui::EndPopup();
}

void journeyLog(MapRouteState& s, const std::string& line) {
    s.trip.log.push_back("Day " + std::to_string(s.trip.day) + ": " + line);
}

// A journey on a saved route is kept in its note, so it carries over to the next session.
void saveJourney(MapRouteState& s) {
    if (!s.editing.empty() && vaultStore().ready()) saveRoute(s, true);
}

// Arriving at a stop linked to a note offers to open it.
void arrivedAt(const std::string& stop) {
    const dnd::VaultNote* note = vaultStore().ready() ? vaultStore().index().resolve(stop) : nullptr;
    if (!note) {
        Toast("Arrived at " + stop, ToastKind::Success);
        return;
    }
    const std::string path = note->path;
    if (const dnd::Slab* slab = FindSlabForNote(path)) {
        const std::string code = slab->code, name = slab->name;
        Toast(
            "TaleSpire slab for " + stop + ": " + name, ToastKind::Info,
            [code, name] {
                ImGui::SetClipboardText(code.c_str());
                Toast("Copied " + name + ": paste it in TaleSpire (Ctrl+V)", ToastKind::Success);
            },
            "Copy slab");
    }
    Toast(
        "Arrived at " + stop, ToastKind::Success,
        [path] {
            ShowNotePath(path);
            RequestPage("notes");
        },
        "Open note");
}

// Travels `dayFraction` of a travel day from where the party is, logs it and ends the day (the
// World calendar moves on a day). Pace and terrain changes apply from here on.
void travelDay(MapRouteState& s, double dayFraction, const std::string& note) {
    const std::vector<double> legMiles = legMilesOf(s);
    const dnd::JourneyPosition before = dnd::positionAtMiles(legMiles, s.trip.miles);
    const double days = dnd::milesToDays(legMiles, s.legs, travelSpeeds(), s.journey, s.trip.miles) + dayFraction;
    const dnd::JourneyPosition now = dnd::journeyPosition(legMiles, s.legs, travelSpeeds(), s.journey, days);
    s.trip.miles = now.miles;
    char text[96];
    std::snprintf(text, sizeof(text), "travelled %.1f miles%s", now.miles - before.miles,
                  now.arrived ? ", arrived" : "");
    journeyLog(s, text + (note.empty() ? std::string() : " (" + note + ")"));
    const std::vector<std::string> stops = routeStops(s);
    for (std::size_t i = before.leg + 1; i < stops.size() && i <= now.leg; ++i)
        if (!stops[i].empty()) {
            journeyLog(s, "reached " + stops[i]);
            arrivedAt(stops[i]);
        }
    ++s.trip.day;
    ++s.pendingDays;
    saveJourney(s);
}

// What the players see of the journey: the map, the path so far and the party (no stops ahead).
dnd::PlayerJourney playerJourney(MapRouteState& s) {
    dnd::PlayerJourney j;
    j.imagePath = s.path;
    j.title = (s.routeName.empty() ? std::string("The journey") : s.routeName) + " - day " + std::to_string(s.trip.day);
    const Texture tex = LoadTexture(s.path);
    if (!tex.valid() || s.route.empty()) return j;
    const double w = tex.width, h = tex.height;
    dnd::MapPoint party;
    const dnd::JourneyPosition pos = partyPosition(s, &party);
    for (std::size_t i = 0; i <= pos.leg && i < s.route.size(); ++i)
        j.path.emplace_back(s.route[i].x / w, s.route[i].y / h);
    j.path.emplace_back(party.x / w, party.y / h);
    j.partyX = party.x / w;
    j.partyY = party.y / h;
    return j;
}

// Start journey / Day N, Next day, encounter check and the day's log.
void DrawJourneyControls(MapRouteState& s) {
    const Palette& p = palette();
    if (!s.trip.active) {
        if (ImGui::Button(ICON_FA_PERSON_HIKING "  Start journey")) {
            s.trip = {};
            s.trip.active = true;
            if (s.editing.empty()) Toast("Save the route to keep this journey between sessions", ToastKind::Info);
            journeyLog(s,
                       "Set out from " + (routeStops(s).empty() || routeStops(s)[0].empty() ? std::string("the start")
                                                                                            : routeStops(s)[0]));
        }
        ui::Tooltip("Travel this route day by day: a party marker, Next day (calendar and weather), checks and a log");
        return;
    }
    dnd::MapPoint at;
    const dnd::JourneyPosition pos = partyPosition(s, &at);
    if (JourneyMapShown()) UpdateJourneyMap(playerJourney(s));
    if (ImGui::Button((std::string(ICON_FA_PERSON_HIKING "  Day ") + std::to_string(s.trip.day)).c_str()))
        ImGui::OpenPopup("##journey");
    ui::Tooltip("The journey: log, checks and end");
    ImGui::SameLine();
    ImGui::BeginDisabled(pos.arrived);
    if (ui::PrimaryButton(ICON_FA_FORWARD "  Next day")) travelDay(s, 1.0, "");
    ImGui::EndDisabled();
    ui::Tooltip(pos.arrived ? "Arrived"
                            : "Travel one day: moves the marker and advances the World calendar and weather");
    if (ImGui::BeginPopup("##journey")) {
        ImGui::TextColored(p.textMuted, "%.1f miles travelled%s", pos.miles, pos.arrived ? " (arrived)" : "");
        if (!pos.arrived && pos.leg < s.legs.size()) {
            const dnd::Terrain terrain = s.legs[pos.leg].terrain;
            const int nav = dnd::navigationDc(terrain);
            ImGui::TextColored(p.textMuted, "%s: %s; foraging DC 10 / 15 / 20 (abundant / limited / scarce)",
                               dnd::terrainName(terrain),
                               nav > 0 ? ("navigation DC " + std::to_string(nav)).c_str() : "no navigation check");
        }
        if (ImGui::Button(ICON_FA_DICE_D20 "  Encounter check")) {
            static dnd::Rng rng;
            const int roll = rng.uniform(1, 20);
            journeyLog(s, "encounter check d20 = " + std::to_string(roll));
            saveJourney(s);
        }
        ui::Tooltip("Roll a d20 for a random encounter; you decide what it means");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_CAMPGROUND "  Rest a day")) {
            journeyLog(s, "rested");
            ++s.trip.day;
            ++s.pendingDays;
            saveJourney(s);
        }
        ui::Tooltip("Stay put for a day (the calendar and weather still move on)");

        // Interruptions: stop part-way through the day, or change the route ahead.
        ImGui::BeginDisabled(pos.arrived);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
        const float perDay = static_cast<float>(std::clamp(s.journey.hoursPerDay, 1.0, 24.0));
        s.trip.stopHours = std::clamp(s.trip.stopHours, 0.0f, perDay);
        ImGui::SliderFloat("##stop_hours", &s.trip.stopHours, 0.0f, perDay, "%.1f hours");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
        ImGui::InputTextWithHint("##reason", "Why (encounter, detour...)", &s.trip.reason);
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_HAND "  Stop and camp")) {
            travelDay(s, s.trip.stopHours / perDay,
                      dnd::trim(s.trip.reason).empty() ? "stopped early" : dnd::trim(s.trip.reason));
            s.trip.reason.clear();
        }
        ui::Tooltip("Travel only this many hours today, then make camp");
        if (ImGui::Button(ICON_FA_ROUTE "  Change the plan")) {
            dnd::MapPoint party;
            const dnd::JourneyPosition here = partyPosition(s, &party);
            if (here.t > 1e-6 && here.leg + 1 < s.route.size()) { // pin the party's spot so the route ahead can change
                beginEdit(s);
                fitLegs(s);
                s.legs.insert(s.legs.begin() + static_cast<std::ptrdiff_t>(here.leg), s.legs[here.leg]);
                s.route.insert(s.route.begin() + static_cast<std::ptrdiff_t>(here.leg) + 1, party);
            }
            journeyLog(s, "changed the plan");
            s.mode = 0;
            Toast("Edit the waypoints ahead of the party; the distance already travelled stays", ToastKind::Info);
            ImGui::CloseCurrentPopup();
        }
        ui::Tooltip("Add a waypoint where the party is, so you can move, add or remove the ones ahead");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(s.trip.log.empty());
        if (ImGui::Button(ICON_FA_BOOK "  Log to session")) {
            AppendToSession("Journey: " + (s.routeName.empty() ? std::string("route") : s.routeName), s.trip.log);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Add the journey log to today's session note");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_COPY "  Copy log")) {
            std::string text;
            for (const auto& line : s.trip.log) text += "- " + line + "\n";
            ImGui::SetClipboardText(text.c_str());
            Toast("Journey log copied", ToastKind::Success);
        }
        ImGui::SameLine();
        if (ImGui::Button(JourneyMapShown() ? ICON_FA_TV "  Hide from players" : ICON_FA_TV "  Show players")) {
            if (JourneyMapShown())
                ClearHandout();
            else
                ShowJourneyMap(playerJourney(s));
        }
        ui::Tooltip("Show the map on the Player View with the path travelled and the party; stops ahead stay hidden");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_FLAG_CHECKERED "  End journey")) {
            if (JourneyMapShown()) ClearHandout();
            s.trip = {};
            saveJourney(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::Separator();
        for (auto it = s.trip.log.rbegin(); it != s.trip.log.rend(); ++it) ImGui::BulletText("%s", it->c_str());
        ImGui::EndPopup();
    }
}

// Save button, the map's saved routes (show / edit / open) and the save popup.
void DrawSavedRoutes(MapRouteState& s) {
    const Palette& p = palette();
    ImGui::BeginDisabled(s.route.size() < 2 || !vaultStore().ready());
    if (ImGui::Button(s.editing.empty() ? ICON_FA_FLOPPY_DISK "  Save route" : ICON_FA_FLOPPY_DISK "  Save")) {
        withMapInVault(s, "Routes are saved as notes next to their map", [](MapRouteState& st) { st.askSave = true; });
    }
    ImGui::EndDisabled();
    ui::Tooltip(vaultStore().ready() ? "Save this route as a note in your vault (with a table of legs)"
                                     : "Connect your vault to save routes");
    ImGui::SameLine();
    const std::string label = std::string(ICON_FA_LAYER_GROUP "  Routes (") + std::to_string(s.routes.size()) + ")";
    ImGui::BeginDisabled(s.routes.empty() && s.editing.empty());
    if (ImGui::Button(label.c_str())) ImGui::OpenPopup("##saved_routes");
    ImGui::EndDisabled();
    ui::Tooltip("Saved routes on this map: show, edit or open them");
    ImGui::SameLine();
    ImGui::BeginDisabled(s.route.size() < 2);
    if (ImGui::Button(ICON_FA_MOUNTAIN_SUN "  Legs")) ImGui::OpenPopup("##route_legs");
    ImGui::EndDisabled();
    ui::Tooltip("Terrain and travel mode of each leg, and travel speeds");
    DrawLegsPopup(s);
    if (s.mode == 4) {
        ImGui::SameLine(0, 16);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Brush");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        ImGui::Combo(
            "##brush", &s.brush,
            [](void*, int i) {
                return i >= static_cast<int>(dnd::Terrain::Count) ? "Erase"
                                                                  : dnd::terrainName(static_cast<dnd::Terrain>(i));
            },
            nullptr, static_cast<int>(dnd::Terrain::Count) + 1);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
        if (s.brushPixels <= 0) s.brushPixels = 3 * currentTerrainCell(s);
        ImGui::SliderInt("##brush_size", &s.brushPixels, 2, 1000, "Brush %d px", ImGuiSliderFlags_Logarithmic);
        ui::Tooltip("Brush width in map pixels. A brush smaller than a cell makes the cells smaller to match.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
        const int shown = currentTerrainCell(s);
        static int cellEdit = 0;
        if (!ImGui::IsAnyItemActive()) cellEdit = shown;
        ImGui::SliderInt("##terrain_cell", &cellEdit, 2, 64, "Cell %d px", ImGuiSliderFlags_Logarithmic);
        if (ImGui::IsItemDeactivatedAfterEdit() && cellEdit != shown) {
            s.brushPixels = std::max(s.brushPixels, cellEdit); // else the next stroke refines the cells again
            if (s.places.terrain.cell > 0) {
                s.places.terrain.resample(cellEdit);
                s.terrainDirty = true; // saved on the next frame (the mouse is up)
            } else {
                s.terrainCell = cellEdit;
            }
        }
        ui::Tooltip("Size of a terrain cell in map pixels: smaller paints finer detail.\nChanging it on a painted "
                    "map keeps the paint.");
        ImGui::SameLine();
        ImGui::BeginDisabled(s.places.terrain.empty() || s.route.size() < 2);
        if (ImGui::Button("Apply to legs")) {
            beginEdit(s);
            fitLegs(s);
            for (std::size_t i = 0; i < s.legs.size(); ++i) legTerrainFromMap(s, i);
            Toast("Leg terrain set from the painted map", ToastKind::Success);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Set every leg's terrain from the paint it crosses (legs over unpainted map keep theirs)");
    }
    if (ImGui::BeginPopup("##saved_routes")) {
        for (std::size_t i = 0; i < s.routes.size(); ++i) {
            LoadedRoute& r = s.routes[i];
            ImGui::PushID(static_cast<int>(i));
            const bool editingThis = r.path == s.editing;
            ImGui::BeginDisabled(editingThis);
            ImGui::Checkbox("##shown", &r.shown);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::ColorButton("##color", colorFromHex(r.route.color, p.accent), ImGuiColorEditFlags_NoTooltip,
                               ImVec2(ImGui::GetFrameHeight() * 0.6f, ImGui::GetFrameHeight() * 0.6f));
            ImGui::SameLine();
            ImGui::TextUnformatted((r.route.name + (editingThis ? "  (editing)" : "")).c_str());
            ImGui::SameLine();
            if (ui::IconButton(ICON_FA_PEN, "Edit this route")) {
                beginEdit(s);
                s.route = r.route.points;
                s.legs = r.route.legs;
                s.trip = {};
                s.trip.active = r.route.journey;
                s.trip.day = r.route.journeyDay;
                s.trip.miles = r.route.journeyMiles;
                s.trip.log = r.route.journeyLog;
                if (r.route.journey) s.journey = r.route.journeyOptions;
                s.editing = r.path;
                s.mode = 0; // editing it: the Route tool
                s.routeName = r.route.name;
                s.routeColor = r.route.color;
                s.fitRoute = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ui::IconButton(ICON_FA_BOOK_OPEN, "Open the note")) {
                ShowNotePath(r.path);
                RequestPage("notes");
            }
            ImGui::PopID();
        }
        ImGui::Separator();
        if (ImGui::Selectable(ICON_FA_PLUS "  New route")) {
            beginEdit(s);
            s.route.clear();
            s.legs.clear();
            s.editing.clear();
            s.routeName.clear();
            s.routeColor.clear();
        }
        ImGui::EndPopup();
    }
    if (!s.editing.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(colorFromHex(s.routeColor, p.accent), ICON_FA_PEN "  %s", s.routeName.c_str());
    }

    if (s.askSave) {
        ImGui::OpenPopup("Save route");
        s.askSave = false;
        if (s.routeName.empty()) s.routeName = "Route " + std::to_string(s.routes.size() + 1);
    }
    if (ImGui::BeginPopup("Save route")) {
        ImGui::TextUnformatted(s.editing.empty() ? "Name the route" : "Save the changes");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        const bool enter = ImGui::InputText("##route_name", &s.routeName, ImGuiInputTextFlags_EnterReturnsTrue);
        if (s.editing.empty())
            ImGui::TextColored(p.textMuted, "Saved in %s",
                               LayoutFolder("route").empty() ? "the vault" : LayoutFolder("route").c_str());
        if (ui::PrimaryButton("Save") || enter) {
            saveRoute(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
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
    // No EnterReturnsTrue: with it, a typed value is only kept when Enter is pressed, so clicking
    // "Set scale" used the old distance.
    ImGui::InputFloat("##distance", &s.calibrationDistance, 0, 0, "%.2f");
    const bool enter = ImGui::IsItemDeactivatedAfterEdit() && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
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
        s.mode = 5;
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
        drawPin(s.places.places[i].at, s.places.places[i].name, p.warning, static_cast<int>(i) == hoverPlace);
    if (s.choice >= 0 && s.choice < static_cast<int>(s.choices.size())) {
        const dnd::LeafletMap& map = s.choices[static_cast<std::size_t>(s.choice)].map;
        for (const auto& m : map.markers) drawPin(dnd::leafletMarkerPixel(map, m, texW, texH), m.link, p.info, false);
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
        return scale.valid() ? formatMiles(scale.miles(pixels)) : std::to_string(static_cast<int>(pixels)) + " px";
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
        std::string text = "Leg " + std::to_string(hoverLeg + 1) + ": " + distance(px) + "\n" +
                           dnd::terrainName(leg.terrain) + ", " + dnd::travelModeName(leg.mode);
        if (scale.valid()) {
            char hours[48];
            std::snprintf(hours, sizeof(hours), ", %.1f h", dnd::legHours(scale.miles(px), leg, travelSpeeds()));
            text += hours;
        }
        ui::ShowTooltip((text + "\nClick to add a waypoint here (terrain and travel: Legs button)").c_str());
    } else if (hoverPoint >= 0 || s.dragPoint >= 0) {
        ui::ShowTooltip(snap && !snap->name.empty() ? ("Snaps to " + snap->name).c_str()
                                                    : "Drag to move, right-click to remove (hold Alt: no snapping)");
    } else if (snap) {
        ui::ShowTooltip(snap->name.empty() ? "Snaps to another route's waypoint (hold Alt: no snapping)"
                                           : ("Snaps to " + snap->name + " (hold Alt: no snapping)").c_str());
    } else if (!s.route.empty() && onImage && !s.panning) {
        std::vector<dnd::MapPoint> withCursor = s.route;
        withCursor.push_back(at);
        ui::ShowTooltip(("Total with this leg: " + distance(dnd::routePixels(withCursor))).c_str());
    } else if (s.route.empty()) {
        ui::Tooltip("Click to add waypoints. Drag to pan, scroll to zoom.\nKeys: arrows / WASD pan, +/- zoom, F fits.");
    }
}

} // namespace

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
    // Pan comes first on screen; the others keep their numbers (s.mode 5 is shown at 0).
    const char* modes[] = {ICON_FA_HAND "  Pan",
                           ICON_FA_ROUTE "  Route",
                           ICON_FA_RULER "  Set scale",
                           ICON_FA_RULER_HORIZONTAL "  Ruler",
                           ICON_FA_LOCATION_DOT "  Places",
                           ICON_FA_PAINTBRUSH "  Terrain"};
    int shownMode = s.mode == 5 ? 0 : s.mode + 1;
    if (ui::SegmentedControl("mode", modes, 6, &shownMode)) {
        s.mode = shownMode == 0 ? 5 : shownMode - 1;
        s.calibration.clear();
        s.ruler.clear();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(s.undo.empty());
    if (ui::IconButton(ICON_FA_ROTATE_LEFT, "Undo (Ctrl+Z)")) undoEdit(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(s.redo.empty());
    if (ui::IconButton(ICON_FA_ROTATE_RIGHT, "Redo (Ctrl+Y)")) redoEdit(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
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
    ImGui::SameLine();
    if (ui::IconButton(ICON_FA_EXPAND, "Fit the map to the window")) s.zoom = 0.0f;
    ImGui::SameLine();
    ImGui::BeginDisabled(s.route.size() < 2);
    if (ui::IconButton(ICON_FA_MAGNIFYING_GLASS_LOCATION, "Fit the route (F)")) s.fitRoute = true;
    ImGui::EndDisabled();

    loadRoutes(s);
    DrawSavedRoutes(s);
    ImGui::SameLine(0, 16);
    const dnd::MapScale scale = currentScale(s);
    const bool fromLeaflet = !(s.saved.count(s.key) && s.saved.at(s.key).valid()) && s.leafletScale.valid();
    if (scale.valid()) {
        char text[128];
        std::snprintf(text, sizeof(text), "Scale: 100 px = %.3g %s%s", scale.unitsPerPixel * 100, scale.unit.c_str(),
                      fromLeaflet ? " (from the Leaflet block)" : "");
        ImGui::TextColored(p.textMuted, "%s", text);
        if (s.mode == 2 && s.ruler.size() == 2) {
            ImGui::SameLine(0, 16);
            ImGui::TextColored(p.success, ICON_FA_RULER_HORIZONTAL "  Ruler: %s",
                               formatMiles(scale.miles(dnd::routePixels(s.ruler))).c_str());
        }
    } else {
        ImGui::TextColored(p.warning, ICON_FA_RULER "  Set the scale first: click two points a known distance apart.");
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
