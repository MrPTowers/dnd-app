// Route on a map: its popups (naming a place, the legs' terrain and travel modes, the map's distance).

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
#include "ui/note_picker.h"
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

// Name a place and optionally link it to a note.
void DrawPlacePopup(MapRouteState& s) {
    if (s.askPlace) {
        ImGui::OpenPopup("Map place");
        s.askPlace = false;
    }
    if (!ImGui::BeginPopup("Map place")) return;
    ImGui::TextUnformatted(s.placeEdit >= 0 ? "Edit the place" : "Mark a place");
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
    const bool enter = ImGui::InputTextWithHint("##place_name", "Name (e.g. Ravenmoor)", &s.placeDraft.name,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    NotePickerOptions fits;
    fits.types = {"settlement", "landmark", "natural-feature", "region", "building"};
    fits.name = s.placeDraft.name;
    fits.width = ImGui::GetFontSize() * 16;
    const std::string& link = s.placeDraft.note;
    const auto id = s.places.noteIds.find(link);
    const dnd::VaultNote* now = link.empty() || !vaultStore().ready()
                                    ? nullptr
                                    : vaultStore().index().follow({dnd::LinkPlace::Map, dnd::LinkKind::Note, link,
                                                                   id == s.places.noteIds.end() ? "" : id->second});
    if (NotePicker("##place_note", s.placeDraft.note, now, fits) && dnd::trim(s.placeDraft.name).empty())
        s.placeDraft.name = link.substr(link.rfind('/') + 1);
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
    if (s.placeEdit >= 0 && ui::Button(ICON_FA_TRASH "  Remove")) {
        s.places.places.erase(s.places.places.begin() + s.placeEdit);
        savePlaces(s);
        ImGui::CloseCurrentPopup();
    }
    if (s.placeEdit >= 0) ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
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

std::string formatMiles(double miles) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), miles < 10 ? "%.1f mi" : "%.0f mi", miles);
    return buffer;
}

std::string formatDistance(const dnd::MapScale& scale, double pixels) {
    return dnd::isTownScale(scale) ? dnd::townDistance(scale, pixels) : formatMiles(scale.miles(pixels));
}

std::string walkingTime(const MapRouteState& s, const dnd::MapScale& scale, double pixels) {
    return dnd::walkTime(dnd::walkMinutes(scale.miles(pixels), s.walkPace, travelSpeeds()));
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
    ui::InputFloat("##distance", &s.calibrationDistance, 0, 0, "%.2f");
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
    if (ui::Button("Cancel")) {
        s.calibration.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace MyApp::mr
