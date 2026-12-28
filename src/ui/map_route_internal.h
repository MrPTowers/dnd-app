#pragma once

// The "Route on a map" window's shared pieces (namespace MyApp::mr): its state and the functions its files call
// across. map_route_window.cpp draws the window and loads and saves maps, places and routes; map_route_canvas.cpp
// draws the map, map_route_routes.cpp the journey controls and saved routes, map_route_popups.cpp the popups.

#include "core/calendar.h"
#include "core/map_route.h"
#include "core/note.h"
#include "ui/file_picker.h"

#include <imgui.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace MyApp::mr {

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
    std::vector<dnd::RouteLeg> legs;                      // terrain and travel mode per leg (route.size() - 1)
    dnd::JourneyPace walkPace = dnd::JourneyPace::Normal; // on a map in feet or meters (#264)
    dnd::JourneyOptions journey;                          // pace, hours a day, ships at night
    int brush = static_cast<int>(dnd::Terrain::Forest);   // terrain painting: Terrain::Count = erase
    int brushPixels = 0;                                  // brush diameter in map pixels (0 = 3 cells)
    bool terrainDirty = false;                            // painted since the last save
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
        std::optional<dnd::TerrainGrid> terrain; // a terrain step (#485): the paint before it
    };
    std::vector<Snapshot> undo, redo; // route edits and terrain strokes, in one history
    bool stroke = false;              // a terrain stroke is under way (its undo step is pushed)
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
    std::vector<LoadedRoute> routes; // saved routes on the current map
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
    FilePicker picker;
    std::string pendingImage; // set by OpenMapRoute(image)
};

inline constexpr const char* kUnits[] = {"mi", "km", "leagues", "ft", "m"};

// Spots waypoints snap to: marked places, Leaflet markers and (optionally) other routes' points.
struct SnapPoint {
    dnd::MapPoint at;
    std::string name; // "" for route points
};

MapRouteState& state();
std::string scalesPath();
dnd::MapScale currentScale(const MapRouteState& s);
int currentTerrainCell(const MapRouteState& s);
ImVec4 terrainColor(dnd::Terrain t);
void legTerrainFromMap(MapRouteState& s, std::size_t i);
void fitLegs(MapRouteState& s);
dnd::TravelSpeeds travelSpeeds();
std::vector<double> legMilesOf(MapRouteState& s);
dnd::JourneyResult planCurrentJourney(MapRouteState& s);
dnd::JourneyPosition partyPosition(MapRouteState& s, dnd::MapPoint* at);
std::string formatDays(double hours, int days);
void beginEdit(MapRouteState& s);
// Call before changing the painted terrain (a stroke, a new cell size): one undo step (#485).
void beginTerrainEdit(MapRouteState& s);
ImVec4 colorFromHex(const std::string& hex, const ImVec4& fallback);
std::string freeColor(const MapRouteState& s);
std::vector<SnapPoint> snapPoints(const MapRouteState& s, bool withRoutes);
const SnapPoint* snapAt(const std::vector<SnapPoint>& points, const dnd::MapPoint& at, double radius);
std::vector<std::string> routeStops(const MapRouteState& s);
void savePlaces(MapRouteState& s);
void saveRoute(MapRouteState& s, bool quiet = false);
void withMapInVault(MapRouteState& s, const std::string& why, const std::function<void(MapRouteState&)>& action);
void DrawCanvas(MapRouteState& s, const ImVec2& size);
void DrawJourneyControls(MapRouteState& s);
void DrawTravelTo(MapRouteState& s);
void DrawSavedRoutes(MapRouteState& s);
void DrawPlacePopup(MapRouteState& s);
void DrawLegsPopup(MapRouteState& s);
std::string formatMiles(double miles);
// "12 mi", or "850 ft" on a map in feet (#264).
std::string formatDistance(const dnd::MapScale& scale, double pixels);
std::string walkingTime(const MapRouteState& s, const dnd::MapScale& scale, double pixels);
void DrawDistancePopup(MapRouteState& s);

} // namespace MyApp::mr
