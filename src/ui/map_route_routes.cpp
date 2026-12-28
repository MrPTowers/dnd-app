// Route on a map: travelling a route day by day (the journey controls) and the saved routes list.

#include "ui/map_route_internal.h"

#include "core/calendar.h"
#include "core/campaign.h"  // safeNoteName
#include "core/fivetools.h" // readTextFile
#include "core/map_route.h"
#include "core/note.h"
#include "core/rng.h"
#include "core/settlements.h"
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
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace MyApp::mr {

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
        if (ui::Button(ICON_FA_PERSON_HIKING "  Start journey")) {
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
    if (ui::Button((std::string(ICON_FA_PERSON_HIKING "  Day ") + std::to_string(s.trip.day)).c_str()))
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
        if (ui::Button(ICON_FA_DICE_D20 "  Encounter check")) {
            static dnd::Rng rng;
            const int roll = rng.uniform(1, 20);
            journeyLog(s, "encounter check d20 = " + std::to_string(roll));
            saveJourney(s);
        }
        ui::Tooltip("Roll a d20 for a random encounter; you decide what it means");
        ImGui::SameLine();
        if (ui::Button(ICON_FA_CAMPGROUND "  Rest a day")) {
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
        if (ui::Button(ICON_FA_HAND "  Stop and camp")) {
            travelDay(s, s.trip.stopHours / perDay,
                      dnd::trim(s.trip.reason).empty() ? "stopped early" : dnd::trim(s.trip.reason));
            s.trip.reason.clear();
        }
        ui::Tooltip("Travel only this many hours today, then make camp");
        if (ui::Button(ICON_FA_ROUTE "  Change the plan")) {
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
        if (ui::Button(ICON_FA_BOOK "  Log to session")) {
            AppendToSession("Journey: " + (s.routeName.empty() ? std::string("route") : s.routeName), s.trip.log);
        }
        ImGui::EndDisabled();
        ui::Tooltip("Add the journey log to today's session note");
        ImGui::SameLine();
        if (ui::Button(ICON_FA_COPY "  Copy log")) {
            std::string text;
            for (const auto& line : s.trip.log) text += "- " + line + "\n";
            ImGui::SetClipboardText(text.c_str());
            Toast("Journey log copied", ToastKind::Success);
        }
        ImGui::SameLine();
        if (ui::Button(JourneyMapShown() ? ICON_FA_TV "  Hide from players" : ICON_FA_TV "  Show players")) {
            if (JourneyMapShown())
                ClearHandout();
            else
                ShowJourneyMap(playerJourney(s));
        }
        ui::Tooltip("Show the map on the Player View with the path travelled and the party; stops ahead stay hidden");
        ImGui::SameLine();
        if (ui::Button(ICON_FA_FLAG_CHECKERED "  End journey")) {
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

// "Travel to" (#452): adds a stop at a named place or marker on this map, settlements first.
void DrawTravelTo(MapRouteState& s) {
    const auto points = snapPoints(s, false);
    struct Stop {
        std::string label;
        dnd::MapPoint at;
        bool settlement;
    };
    std::vector<Stop> stops;
    std::vector<dnd::SettlementInfo> settlements;
    if (vaultStore().ready()) {
        static std::vector<dnd::SettlementInfo> cache;
        static int cacheFor = -1;
        if (cacheFor != vaultStore().index().generation()) {
            cache = dnd::vaultSettlements(vaultStore().index());
            cacheFor = vaultStore().index().generation();
        }
        settlements = cache;
    }
    std::set<std::string> seen;
    for (const auto& pt : points) {
        if (dnd::trim(pt.name).empty() || !seen.insert(dnd::toLower(pt.name)).second) continue;
        const dnd::VaultNote* note = vaultStore().ready() ? vaultStore().index().resolve(pt.name) : nullptr;
        const dnd::SettlementInfo* st = note ? dnd::findSettlement(settlements, note->path) : nullptr;
        std::string label = pt.name;
        if (st && !st->type.empty()) label += " (" + dnd::toLower(st->type) + ")";
        stops.push_back({label, pt.at, st != nullptr});
    }
    if (stops.empty()) return;
    std::stable_sort(stops.begin(), stops.end(), [](const Stop& a, const Stop& b) {
        return a.settlement != b.settlement ? a.settlement : dnd::toLower(a.label) < dnd::toLower(b.label);
    });
    std::vector<std::string> labels;
    labels.reserve(stops.size());
    for (const auto& st : stops)
        labels.push_back((st.settlement ? ICON_FA_CITY "  " : ICON_FA_LOCATION_DOT "  ") + st.label);
    int pick = -1;
    const float w = ImGui::GetFontSize() * 10;
    if (ui::SearchCombo("##travel_to", labels, &pick, ICON_FA_ROUTE "  Travel to...", w) && pick >= 0) {
        beginEdit(s);
        s.route.push_back(stops[static_cast<std::size_t>(pick)].at);
        fitLegs(s);
        if (!s.legs.empty()) legTerrainFromMap(s, s.legs.size() - 1);
    }
    ui::Tooltip("Add a stop at a settlement or marked place on this map (the route's next point)");
    ImGui::SameLine();
}

// Save button, the map's saved routes (show / edit / open) and the save popup.
void DrawSavedRoutes(MapRouteState& s) {
    const Palette& p = palette();
    ImGui::BeginDisabled(s.route.size() < 2 || !vaultStore().ready());
    if (ui::Button(s.editing.empty() ? ICON_FA_FLOPPY_DISK "  Save route" : ICON_FA_FLOPPY_DISK "  Save")) {
        withMapInVault(s, "Routes are saved as notes next to their map", [](MapRouteState& st) { st.askSave = true; });
    }
    ImGui::EndDisabled();
    ui::Tooltip(vaultStore().ready() ? "Save this route as a note in your vault (with a table of legs)"
                                     : "Connect your vault to save routes");
    ImGui::SameLine();
    const std::string label = std::string(ICON_FA_LAYER_GROUP "  Routes (") + std::to_string(s.routes.size()) + ")";
    ImGui::BeginDisabled(s.routes.empty() && s.editing.empty());
    if (ui::Button(label.c_str())) ImGui::OpenPopup("##saved_routes");
    ImGui::EndDisabled();
    ui::Tooltip("Saved routes on this map: show, edit or open them");
    if (!dnd::isTownScale(currentScale(s))) { // in a town everyone walks (#264)
        ImGui::SameLine();
        ImGui::BeginDisabled(s.route.size() < 2);
        if (ui::Button(ICON_FA_MOUNTAIN_SUN "  Legs")) ImGui::OpenPopup("##route_legs");
        ImGui::EndDisabled();
        ui::Tooltip("Terrain and travel mode of each leg, and travel speeds");
        DrawLegsPopup(s);
    }
    // Maps with names printed on them: hide the places' names, keep the dots (#484). Kept in the map's note.
    const bool markers = s.choice >= 0 && s.choice < static_cast<int>(s.choices.size()) &&
                         !s.choices[static_cast<std::size_t>(s.choice)].map.markers.empty();
    if (!s.places.places.empty() || markers) {
        ImGui::SameLine();
        bool names = !s.places.hideNames;
        if (ImGui::Checkbox("Place names", &names))
            withMapInVault(s, "Whether names show is kept in the map's note", [names](MapRouteState& st) {
                st.places.hideNames = !names;
                savePlaces(st);
            });
        ui::Tooltip("Show the names beside the place dots. Turn it off for maps with the names printed on "
                    "them: hover a dot to see its name.");
    }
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
                beginTerrainEdit(s);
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
        if (ui::Button("Apply to legs")) {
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
        if (ui::Selectable(ICON_FA_PLUS "  New route")) {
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
        if (ui::DialogButtons("Save", true, enter)) {
            saveRoute(s);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace MyApp::mr
