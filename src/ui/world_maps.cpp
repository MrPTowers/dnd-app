// Maps tab of the World page: the vault's Leaflet maps (and maps with places marked in the route
// window) shown in the app, with markers and places that open their notes, saved routes drawn on
// top, and buttons to plan a route or a journey on the map or show it to the players.

#include "core/map_names.h"
#include "core/map_route.h"
#include "core/note_links.h"
#include "core/settlements.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/world_map_file.h"
#include "ui/note_picker.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/undo.h"
#include "ui/vault_file.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h"
#include "ui/world_view.h"

#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MyApp {

namespace {

struct MapPin {
    std::string name;
    std::string notePath;      // "" = no note
    dnd::LeafletMap::Marker m; // Leaflet marker (converted to pixels once the image size is known)
    bool leaflet = false;
    dnd::MapPoint at; // place pixel (route window places)
    int index = -1;   // its marker in the leaflet block, or its place in the dnd-map block
    int number = 0;   // of a building of a city map (#263)
    bool hidden = false;
    std::string picked;               // its city map, chosen by hand: as MapPlace::city
    std::string city;                 // the one it opens: that map's image, "" for none
    std::vector<std::string> battles; // as MapPlace::battles (#264)
};

struct WorldMap {
    std::string rel;                     // vault-relative image
    std::string label;                   // "Atlas: Sagar.png"
    std::string title;                   // its note's: "Atlas"
    std::string town;                    // the note of the town it's the city map of (#263), "" for none
    bool city = false;                   // it's in feet or meters: what opens from it is a part of it
    double disc = 0;                     // half as wide as the numbers on its picture, in its pixels
    std::string players;                 // the picture for players, when it's another one
    std::vector<dnd::LookPicture> looks; // the same map by night, in winter... (#264)
    // What's shown of it in that look, or the plain one.
    const dnd::LookPicture* in(const std::string& look) const {
        for (const auto& l : looks)
            if (l.look == look) return &l;
        return nullptr;
    }
    std::string forPlayers(const std::string& look) const { return dnd::playersPicture(rel, players, in(look)); }
    std::string notePath;                // note with the leaflet block or the dnd-map block
    std::string leafletNote, placesNote; // where each kind of marker is written (#448)
    dnd::LeafletMap leaflet;
    bool hasLeaflet = false;
    std::vector<MapPin> pins;
    std::vector<dnd::SavedRoute> routes;
};

// A map to go back to, as it was.
struct CameFrom {
    std::string rel;
    float zoom = 1.0f;
    ImVec2 pan{0, 0};
};

struct MapsState {
    int generation = -1;
    std::vector<WorldMap> maps;
    std::vector<std::string> labels;
    int choice = 0;
    std::string look; // key of the one to show, where a map has it; "" for the plain one
    bool showPins = true, showRoutes = true;
    bool tabRequested = false;
    int centerOn = -1; // the marker to show in the middle, once the picture is there
    int marked = -1;   // the numbered building chosen in the list
    float zoom = 1.0f;
    ImVec2 pan{0, 0};
    std::vector<CameFrom> back; // the maps a click on a town led here from
    int menuPin = -1;           // the town or building whose menu is open
    bool openMenu = false;      // it's asked for from the list
    // Edit mode (#448): drag markers to move them, click one to change it, click the map to add one.
    bool editing = false;
    int drag = -1;        // the marker being dragged
    dnd::MapPoint dragAt; // where it is now (image pixels)
    int editPin = -1;     // the marker in the popup (-1: a new one)
    dnd::MapPoint newAt;  // where a new one goes
    bool openEditor = false;
    std::string editName, editNote, editCity;
    std::vector<std::string> editBattles;
    std::vector<dnd::SettlementInfo> settlements; // the vault's settlement notes (#452)
    std::map<std::string, int> peopleCount;       // by settlement path
    int settlementsFor = -1;
};

void loadSettlements(MapsState& s) {
    const dnd::VaultIndex& vault = vaultStore().index();
    if (s.settlementsFor == WorldViewGeneration()) return;
    s.settlementsFor = WorldViewGeneration();
    s.settlements = dnd::vaultSettlements(vault);
    s.settlements.erase(std::remove_if(s.settlements.begin(), s.settlements.end(),
                                       [](const dnd::SettlementInfo& i) { return !InShownWorld(i.path); }),
                        s.settlements.end());
    s.peopleCount.clear();
    for (const auto& st : s.settlements)
        s.peopleCount[st.path] = static_cast<int>(dnd::settlementPeople(vault, st.path).size());
}

MapsState& state() {
    static MapsState s = [] {
        MapsState m;
        if (const char* edit = std::getenv("DND_MAP_EDIT")) { // screenshots: edit mode, "pin" with a marker's popup
            m.editing = true;
            if (std::string(edit) == "pin") m.editPin = 0, m.openEditor = true;
        }
        return m;
    }();
    return s;
}

std::string fileName(const std::string& rel) { return std::filesystem::u8path(rel).filename().u8string(); }

// The map with this picture, or -1. A city map that had no picture yet when it was picked is named by its own file.
int findMap(const std::vector<WorldMap>& maps, std::string ref) {
    const auto ends = std::string(dnd::kWorldMapExtension);
    if (ref.size() > ends.size() && ref.compare(ref.size() - ends.size(), ends.size(), ends) == 0) {
        const auto bytes = dnd::readFile(vaultStore().index().absolutePath(ref));
        const auto map = bytes ? dnd::parseWorldMap(*bytes, true) : std::nullopt;
        ref = map ? map->image : "";
    }
    if (!ref.empty() && ref.find('/') == std::string::npos) // typed by hand, as Obsidian writes them
        if (const std::string found = vaultStore().index().resolveAttachment(ref, ""); !found.empty()) ref = found;
    const auto it =
        ref.empty() ? maps.end() : std::find_if(maps.begin(), maps.end(), [&](const auto& m) { return m.rel == ref; });
    return it == maps.end() ? -1 : static_cast<int>(it - maps.begin());
}

// The first city map of the town with this note (its path), or -1.
int cityNaming(const std::vector<WorldMap>& maps, const std::string& notePath, const std::string& self) {
    for (std::size_t i = 0; i < maps.size(); ++i)
        if (maps[i].town == notePath && maps[i].rel != self) return static_cast<int>(i);
    return -1;
}

// The city map a place's note leads to: the one chosen in the note, or the first that names it. -1 for none.
int cityByNote(const std::vector<WorldMap>& maps, const std::string& notePath, const std::string& self) {
    if (notePath.empty()) return -1;
    if (const auto text = vaultStore().index().text(notePath); text && text->find("city-map") != std::string::npos)
        if (const int i = findMap(maps, dnd::pickedCityMap(*text)); i >= 0) return i;
    return cityNaming(maps, notePath, self);
}

const dnd::VaultNote* noteOf(const dnd::MapPlaces& places, const std::string& name, const std::string& from) {
    const auto id = places.noteIds.find(name);
    return vaultStore().index().follow(
        {dnd::LinkPlace::Map, dnd::LinkKind::Note, name, id == places.noteIds.end() ? "" : id->second}, from);
}

void load(MapsState& s) {
    const dnd::VaultIndex& index = vaultStore().index();
    if (s.generation == WorldViewGeneration()) return;
    s.generation = WorldViewGeneration();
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
        m.title = label.substr(0, label.size() - std::min(label.size(), fileName(rel).size() + 2));
        m.notePath = notePath;
        s.maps.push_back(std::move(m));
        return s.maps.back();
    };
    for (const auto& note : index.notes()) {
        if (!InShownWorld(note.path)) continue;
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
                m.leafletNote = note.path;
                for (const auto& marker : lm.markers) {
                    MapPin pin;
                    pin.leaflet = true;
                    pin.m = marker;
                    pin.index = static_cast<int>(&marker - lm.markers.data());
                    const dnd::VaultNote* target =
                        marker.link.empty() ? nullptr : index.resolve(marker.link, note.path);
                    pin.name = marker.link.empty() ? marker.type : marker.link;
                    pin.notePath = target ? target->path : "";
                    m.pins.push_back(pin);
                }
            }
        if (text->find("dnd-map") != std::string::npos)
            if (auto places = dnd::findMapBlock(*text)) {
                dnd::followNotes(index, *places, note.path);
                WorldMap& m = mapFor(places->map, note.title + ": " + fileName(places->map), note.path);
                if (!m.placesNote.empty()) continue;
                m.placesNote = note.path;
                m.players = places->players;
                m.looks = places->looks;
                m.looks.erase(std::remove_if(m.looks.begin(), m.looks.end(),
                                             [&](const auto& l) {
                                                 std::error_code ec;
                                                 return !std::filesystem::exists(
                                                     std::filesystem::u8path(index.absolutePath(l.image)), ec);
                                             }),
                              m.looks.end());
                m.city = dnd::isTownScale(places->scale);
                if (m.city) m.disc = dnd::numberDisc(dnd::townUnit(places->scale));
                const dnd::VaultNote* town = places->town.empty() ? nullptr : noteOf(*places, places->town, note.path);
                m.town = town ? town->path : "";
                for (const auto& place : places->places) {
                    MapPin pin;
                    pin.name = place.name;
                    pin.at = place.at;
                    pin.index = static_cast<int>(&place - places->places.data());
                    pin.m.link = place.note;
                    pin.number = place.number;
                    pin.hidden = place.hidden;
                    pin.picked = place.city;
                    pin.battles = place.battles;
                    const dnd::VaultNote* target =
                        place.note.empty() ? nullptr : noteOf(*places, place.note, note.path);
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
    for (WorldMap& m : s.maps)
        for (MapPin& pin : m.pins) {
            int city = pin.picked.empty() ? -1 : findMap(s.maps, pin.picked);
            if (city < 0) city = cityByNote(s.maps, pin.notePath, m.rel);
            if (city >= 0 && s.maps[static_cast<std::size_t>(city)].rel != m.rel)
                pin.city = s.maps[static_cast<std::size_t>(city)].rel;
        }
    s.labels.clear();
    s.choice = 0;
    s.menuPin = -1;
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

// Writes the map's markers back to their notes (#448): leaflet markers to the leaflet block, places to the dnd-map
// block (the note is rewritten the way the route window writes it). `pins` is the whole new list.
void saveMarkers(const WorldMap& m, const std::vector<MapPin>& pins, int imageW, int imageH) {
    const dnd::VaultIndex& index = vaultStore().index();
    if (!m.leafletNote.empty()) {
        std::vector<dnd::LeafletMap::Marker> markers;
        for (const auto& pin : pins)
            if (pin.leaflet) markers.push_back(pin.m);
        if (const auto text = dnd::readFile(index.absolutePath(m.leafletNote))) {
            const std::string updated = dnd::setLeafletMarkers(*text, m.leaflet.image, markers);
            if (updated != *text && !SaveOrToast(index.absolutePath(m.leafletNote), updated, "the map's markers"))
                return;
        }
    }
    if (!m.placesNote.empty()) {
        const auto text = dnd::readFile(index.absolutePath(m.placesNote));
        auto places = text ? dnd::findMapBlock(*text) : std::nullopt;
        if (places) {
            places->places.clear();
            for (const auto& pin : pins)
                if (!pin.leaflet)
                    places->places.push_back(
                        {pin.name, pin.at, pin.m.link, pin.number, pin.hidden, pin.picked, pin.battles});
            dnd::followNotes(index, *places, m.placesNote);
            if (!SaveOrToast(index.absolutePath(m.placesNote), dnd::updateMapNote(*text, *places), "the map's places"))
                return;
        }
    }
    (void)imageW, (void)imageH;
    vaultStore().refreshSoon();
}

// What a marker's popup shows as picked: another map's image, "" when the note decides.
std::string pickedFor(const MapsState& s, const MapPin& pin) {
    std::string ref = pin.picked;
    if (pin.leaflet && !pin.notePath.empty())
        ref = dnd::pickedCityMap(vaultStore().index().text(pin.notePath).value_or(""));
    const int i = ref.empty() ? -1 : findMap(s.maps, ref);
    return i < 0 ? "" : s.maps[static_cast<std::size_t>(i)].rel;
}

// A Leaflet marker's city map, in its town's note.
void keepCity(const dnd::VaultNote& note, const std::string& picture) {
    const std::string path = vaultStore().index().absolutePath(note.path);
    const auto text = dnd::readFile(path);
    if (!text || dnd::pickedCityMap(*text) == picture) return;
    SaveOrToast(path, dnd::setPickedCityMap(*text, picture), "the town's note");
}

// Shows another map; `from` the one that's open now, to come back to it as it is.
void goToMap(MapsState& s, const std::string& rel, bool from) {
    const int to = findMap(s.maps, rel);
    if (to < 0) return;
    if (from) s.back.push_back({s.maps[static_cast<std::size_t>(s.choice)].rel, s.zoom, s.pan});
    s.choice = to;
    s.zoom = 1.0f;
    s.pan = {0, 0};
    s.marked = s.menuPin = -1;
}

// The way back from a city map: to the map a click came from, or else to one it's a town on.
void drawBack(MapsState& s) {
    const std::string here = s.maps[static_cast<std::size_t>(s.choice)].rel;
    CameFrom to;
    if (!s.back.empty())
        to = s.back.back();
    else
        for (const WorldMap& m : s.maps)
            if (to.rel.empty() &&
                std::any_of(m.pins.begin(), m.pins.end(), [&](const MapPin& pin) { return pin.city == here; }))
                to.rel = m.rel;
    const int i = to.rel.empty() ? -1 : findMap(s.maps, to.rel);
    if (i < 0) return;
    const std::string title = s.maps[static_cast<std::size_t>(i)].title;
    std::string label = ICON_FA_ARROW_LEFT "  ";
    label += ImGui::CalcTextSize(title.c_str()).x > ImGui::GetFontSize() * 12 ? "World map" : title;
    if (ui::Button((label + "###back").c_str())) {
        if (!s.back.empty()) s.back.pop_back();
        goToMap(s, to.rel, false);
        s.zoom = to.zoom;
        s.pan = to.pan;
    }
    ui::Tooltip(("Back to " + title).c_str());
    ui::FlowSameLine(ImGui::GetFontSize() * 18);
}

// A town with a city map, or a building with a battle map (#264): what to open.
void drawTownMenu(ToolContext& ctx, MapsState& s, const WorldMap& m) {
    if (!ImGui::BeginPopup("##townmenu")) return;
    if (s.menuPin < 0 || s.menuPin >= static_cast<int>(m.pins.size())) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const MapPin pin = m.pins[static_cast<std::size_t>(s.menuPin)];
    const int i = findMap(s.maps, pin.city);
    ui::SectionLabel(pin.name.c_str());
    if (i >= 0 && ImGui::MenuItem(m.city ? ICON_FA_CITY "  Open the district map" : ICON_FA_CITY "  Open the city map"))
        goToMap(s, pin.city, true);
    if (const std::string battle = BattleMapFor(pin.battles); !battle.empty()) {
        if (ImGui::MenuItem(ICON_FA_MAP "  Open the battle map")) RequestMapsOpen(battle);
        ui::Tooltip((battle + ", on the Maps page").c_str());
        if (ImGui::MenuItem(ICON_FA_KHANDA "  Send to encounter")) SendBattleMapToEncounter(battle);
        ui::Tooltip((battle + ", on the Encounter page for a fight").c_str());
    }
    if (!pin.notePath.empty() && ImGui::MenuItem(ICON_FA_BOOK_OPEN "  Open the note"))
        OpenNoteInBrowser(ctx, pin.notePath);
    if (i >= 0 && ImGui::MenuItem(m.city ? ICON_FA_TV "  Show players the district map"
                                         : ICON_FA_TV "  Show players the city map")) {
        const WorldMap& city = s.maps[static_cast<std::size_t>(i)];
        ShowHandout(vaultStore().index().absolutePath(city.forPlayers(s.look)));
    }
    ImGui::EndPopup();
}

// The popup for one marker: its name (places), the note it opens, Save and Delete.
void drawMarkerEditor(MapsState& s, WorldMap& m, int imageW, int imageH) {
    if (s.openEditor) {
        ImGui::OpenPopup("Map marker");
        s.openEditor = false;
    }
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 20, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("Map marker")) return;
    const Palette& p = palette();
    const bool isNew = s.editPin < 0 || s.editPin >= static_cast<int>(m.pins.size());
    const bool leaflet = isNew ? m.placesNote.empty() : m.pins[static_cast<std::size_t>(s.editPin)].leaflet;
    ui::SectionLabel(isNew ? "New marker" : "Marker");
    if (!leaflet) {
        ImGui::TextUnformatted("Name");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##name", "Ravenmoor", &s.editName);
    }
    // Settlements that aren't on this map yet come first (#452).
    std::set<std::string> placed;
    for (const MapPin& pin : m.pins)
        if (!pin.notePath.empty()) placed.insert(pin.notePath);
    NotePickerOptions fits;
    fits.types = {"settlement"};
    if (m.town.empty()) fits.types.insert(fits.types.end(), {"landmark", "natural-feature", "region", "nation"});
    if (!m.town.empty()) fits.types = {"building", "shop", "district", "landmark"};
    fits.name = s.editName;
    fits.placed = &placed;
    fits.none = "(none)";
    fits.missing = true;
    fits.width = ImGui::GetFontSize() * 19;
    if (!m.town.empty()) fits.in = [&m] { return vaultStore().index().find(m.town); };
    ImGui::TextUnformatted("Opens the note");
    const std::string before = s.editNote;
    const auto shown = [](const std::string& link) { return link.substr(link.rfind('/') + 1); };
    const MapPin* old = isNew ? nullptr : &m.pins[static_cast<std::size_t>(s.editPin)];
    const auto found = [&]() -> const dnd::VaultNote* {
        if (s.editNote.empty()) return nullptr;
        if (old && old->m.link == s.editNote && !old->notePath.empty())
            if (const auto* n = vaultStore().index().find(old->notePath)) return n; // its ID led there
        return vaultStore().index().resolve(s.editNote, m.notePath);
    };
    if (NotePicker("##note", s.editNote, found(), fits) && !s.editNote.empty() &&
        (dnd::trim(s.editName).empty() || s.editName == shown(before)))
        s.editName = shown(s.editNote);
    const std::string target = dnd::trim(s.editNote);
    const dnd::VaultNote* note = found();
    if (note) ui::WrapText(p.textMuted, "Opens " + note->path);
    // Its city map (#263). A Leaflet marker has no room for it: the town's note keeps it.
    std::vector<std::string> cityNames, cityRels;
    int city = -1;
    for (const WorldMap& other : s.maps) {
        if (other.rel == m.rel) continue;
        if (other.rel == s.editCity) city = static_cast<int>(cityRels.size());
        cityNames.push_back(other.label);
        cityRels.push_back(other.rel);
    }
    if (!cityNames.empty()) {
        ImGui::TextUnformatted(m.city ? "District map" : "City map");
        const int usual = !note     ? -1
                          : leaflet ? cityNaming(s.maps, note->path, m.rel)
                                    : cityByNote(s.maps, note->path, m.rel);
        const std::string none =
            "By its note: " + (usual >= 0 ? s.maps[static_cast<std::size_t>(usual)].title : std::string("none yet"));
        ImGui::BeginDisabled(leaflet && !note);
        if (ui::SearchCombo("##city", cityNames, &city, none.c_str(), ImGui::GetContentRegionAvail().x))
            s.editCity = city >= 0 ? cityRels[static_cast<std::size_t>(city)] : "";
        ImGui::EndDisabled();
        if (leaflet)
            ui::WrapText(p.textMuted, note ? "Kept in the town's note, as its property city-map."
                                           : "Link it to a note first: the note keeps its city map.");
    }
    if (!leaflet && !BattleMapNames().empty()) { // (#264)
        ImGui::TextUnformatted("Battle map");
        BattleMapChoice("##battle", s.editBattles, ImGui::GetContentRegionAvail().x);
        ui::Tooltip("Opens from the marker's menu. Only you see that it's there");
    }
    const bool ok = leaflet ? !target.empty() || !isNew : !dnd::trim(s.editName).empty();
    ImGui::Spacing();
    if (ui::DialogButtons(ICON_FA_FLOPPY_DISK "  Save", ok)) {
        std::vector<MapPin> pins = m.pins;
        MapPin pin = isNew ? MapPin{} : pins[static_cast<std::size_t>(s.editPin)];
        if (isNew) {
            pin.leaflet = leaflet;
            pin.at = s.newAt;
            if (leaflet) pin.m = dnd::leafletMarkerAt(m.leaflet, s.newAt, imageW, imageH);
        }
        pin.m.link = target;
        pin.notePath = note ? note->path : "";
        pin.name = leaflet ? (target.empty() ? pin.m.type : target) : dnd::trim(s.editName);
        const bool battled = pin.battles != s.editBattles;
        if (!leaflet)
            pin.picked = s.editCity, pin.battles = s.editBattles;
        else if (note)
            keepCity(*note, s.editCity);
        if (isNew)
            pins.push_back(pin);
        else
            pins[static_cast<std::size_t>(s.editPin)] = pin;
        saveMarkers(m, pins, imageW, imageH);
        if (battled)
            KeepBattleMapsInMapFile(m.rel,
                                    {pin.name, pin.at, pin.m.link, pin.number, pin.hidden, pin.picked, pin.battles});
        ImGui::CloseCurrentPopup();
    }
    if (!isNew) {
        ImGui::SameLine();
        if (ui::DangerButton(ICON_FA_TRASH "  Delete")) {
            std::vector<MapPin> pins = m.pins;
            UndoableDelete undo("Deleted the marker " + pins[static_cast<std::size_t>(s.editPin)].name); // #455
            pins.erase(pins.begin() + s.editPin);
            saveMarkers(m, pins, imageW, imageH);
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
}

// The numbered buildings beside a city map (#263): a click goes to one, the button opens its note. Returns the one that
// was clicked, or -1.
int drawNumberList(ToolContext& ctx, MapsState& s, const WorldMap& m, const std::vector<int>& numbers) {
    const Palette& p = palette();
    int clicked = -1;
    ui::SectionLabel("Buildings");
    for (const int i : numbers) {
        const MapPin& pin = m.pins[static_cast<std::size_t>(i)];
        const float line = ImGui::GetFrameHeight(), gap = Px(ds::kSpace1);
        const std::string battle = BattleMapFor(pin.battles);
        const float room = ImGui::GetContentRegionAvail().x - (pin.notePath.empty() ? 0 : line + gap) -
                           (battle.empty() ? 0 : line + gap);
        ImGui::PushID(i);
        const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + room, at.y + line);
        if (ImGui::InvisibleButton("##row", ImVec2(room, line))) clicked = i;
        const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused(), on = s.marked == i;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (on || over)
            dl->AddRectFilled(at, end, ImGui::GetColorU32(on ? p.accentMuted : p.surfaceHover), Px(ds::kRadiusSm));
        const std::string number = std::to_string(pin.number);
        const float wide = std::max(ImGui::CalcTextSize("99").x, ImGui::CalcTextSize(number.c_str()).x),
                    y = at.y + (line - ImGui::GetTextLineHeight()) / 2, right = end.x - (pin.hidden ? line : gap);
        dl->AddText(ImVec2(at.x + gap + wide - ImGui::CalcTextSize(number.c_str()).x, y), ImGui::GetColorU32(p.accent),
                    number.c_str());
        const bool cut = ui::DrawFittedText(dl, ImVec2(at.x + gap + wide + Px(ds::kSpace2), y), right,
                                            ImGui::GetColorU32(p.text), pin.name.c_str());
        if (pin.hidden)
            ui::DrawCenteredIcon(ICON_FA_EYE_SLASH, ImVec2(right, at.y), end, ImGui::GetColorU32(p.textMuted));
        if (over && (cut || pin.hidden))
            ui::ShowTooltip((pin.name + (pin.hidden ? "\nHidden from players" : "")).c_str());
        if (!pin.notePath.empty()) {
            ImGui::SameLine(0, gap);
            if (ui::IconButton(ICON_FA_BOOK_OPEN "##note", "Open its note")) OpenNoteInBrowser(ctx, pin.notePath);
        }
        if (!battle.empty()) {
            ImGui::SameLine(0, gap);
            if (ui::IconButton(ICON_FA_MAP "##battle", ("Its battle map: " + battle).c_str()))
                s.menuPin = i, s.openMenu = true;
        }
        ImGui::PopID();
    }
    return clicked;
}

} // namespace

const std::vector<NoteOnMap>& NoteOnMaps(const std::string& notePath) {
    static std::string of;
    static int generation = -3;
    static std::vector<NoteOnMap> found;
    if (of == notePath && generation == WorldViewGeneration()) return found;
    of = notePath;
    generation = WorldViewGeneration();
    found.clear();
    if (!vaultStore().ready()) return found;
    MapsState& s = state();
    load(s);
    const dnd::VaultIndex& vault = vaultStore().index();
    std::set<std::string> shown; // the notes of the maps it's on
    for (const WorldMap& m : s.maps) {
        if (m.town == notePath) found.push_back({m.title, m.rel});
        for (std::size_t i = 0; i < m.pins.size(); ++i) {
            const MapPin& pin = m.pins[i];
            if (pin.notePath == notePath)
                found.push_back({m.title, m.rel, pin.name, static_cast<int>(i), pin.number, pin.hidden});
        }
        if (!found.empty() && found.back().picture == m.rel) shown.insert(m.placesNote);
    }
    // World maps that aren't published, or weren't since the note was put on them.
    for (const auto& file : vault.mapFiles()) {
        if (!InShownWorld(file.path)) continue;
        std::string own;
        bool links = false;
        for (const auto& link : file.links) {
            if (link.kind == dnd::LinkKind::NotePath) own = link.target;
            if (link.kind != dnd::LinkKind::Note || links) continue;
            const dnd::VaultNote* n = vault.follow(link, file.path);
            links = n && n->path == notePath;
        }
        if (links && (own.empty() || !shown.count(own)))
            found.push_back({std::filesystem::u8path(file.path).stem().u8string(), ""});
    }
    return found;
}

void ShowOnMap(ToolContext& ctx, const NoteOnMap& at) {
    if (at.picture.empty()) {
        RequestWorldMapOpen(at.map);
        return;
    }
    MapsState& s = state();
    load(s);
    s.back.clear();
    goToMap(s, at.picture, false);
    s.centerOn = s.marked = at.pin;
    s.editing = false;
    s.showPins = true;
    s.tabRequested = true;
    ctx.navigate("world");
}

bool TakeWorldMapsRequest() { return std::exchange(state().tabRequested, false); }

void DrawWorldMaps(ToolContext& ctx) {
    MapsState& s = state();
    const Palette& p = palette();
    if (!vaultStore().ready()) {
        ui::EmptyState(ICON_FA_MAP, "Connect your vault to see its maps here.");
        return;
    }
    load(s);
    if (s.maps.empty()) {
        DrawAllWorldsSwitch(false);
        if (ui::EmptyState(ICON_FA_MAP,
                           "No maps yet. Add a Leaflet map to a note (```leaflet with image: [[Map.png]] and markers), "
                           "or mark places on a map in the route window.",
                           "Open the route window"))
            OpenMapRoute();
        return;
    }
    s.choice = std::clamp(s.choice, 0, static_cast<int>(s.maps.size()) - 1);
    // Toolbar.
    drawBack(s);
    int choice = s.choice;
    if (ui::SearchCombo("##map", s.labels, &choice, nullptr, ImGui::GetFontSize() * 18) && choice >= 0) {
        s.choice = choice;
        s.zoom = 1.0f;
        s.pan = {0, 0};
        s.marked = -1;
        s.back.clear();
    }
    WorldMap& m = s.maps[static_cast<std::size_t>(s.choice)];
    const std::string absolute = vaultStore().index().absolutePath(m.rel);
    if (!m.looks.empty()) { // by day, by night, in winter...
        const dnd::LookPicture* now = m.in(s.look);
        const float wide = ImGui::GetFontSize() * 9;
        ui::FlowSameLine(wide);
        ImGui::SetNextItemWidth(wide);
        if (ImGui::BeginCombo("##look", now ? dnd::cityLook(now->look)->name : "Day")) {
            if (ui::Selectable("Day", !now)) s.look.clear();
            for (const auto& l : m.looks)
                if (ui::Selectable(dnd::cityLook(l.look)->name, now == &l)) s.look = l.look;
            ImGui::EndCombo();
        }
        ui::Tooltip("How the map looks here, and in Show players");
    }
    const dnd::LookPicture* look = m.in(s.look);
    const std::string shown = look ? vaultStore().index().absolutePath(look->image) : absolute;
    // The row wraps when it runs out of room (#452: Routes and Fit stuck out at 1100 px).
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ROUTE "  Plan a route"));
    if (ui::PrimaryButton(ICON_FA_ROUTE "  Plan a route")) OpenMapRoute(absolute);
    ui::Tooltip("Open this map in the route window: measure, save routes and run journeys day by day");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_TV "  Show players"));
    if (ui::Button(ICON_FA_TV "  Show players")) ShowHandout(vaultStore().index().absolutePath(m.forPlayers(s.look)));
    ui::Tooltip(m.players.empty() ? "Show the whole map in the Player View"
                                  : "Show the players' picture in the Player View, without what you hid from them");
    ui::FlowSameLine(ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_BOOK_OPEN, "Open the map's note")) OpenNoteInBrowser(ctx, m.notePath);
    // Edit map (#448): markers here, the picture in your image app.
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_PEN "  Edit map"));
    if (s.editing ? ui::PrimaryButton(ICON_FA_CHECK "  Done") : ui::Button(ICON_FA_PEN "  Edit map")) {
        s.editing = !s.editing;
        s.drag = -1;
    }
    ui::Tooltip(s.editing ? "Stop editing the markers"
                          : "Edit the markers: drag one to move it, click one to rename, relink or delete it, click "
                            "the map to add one");
    ui::FlowSameLine(ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_PAINTBRUSH, "Open the image in your image app, to draw on the map itself") &&
        !OpenExternal(shown))
        Toast("Couldn't open " + m.rel, ToastKind::Error);
    ui::FlowSameLine(ui::CheckboxWidth("Markers"));
    if (s.editing) s.showPins = true;
    ImGui::BeginDisabled(s.editing);
    ImGui::Checkbox("Markers", &s.showPins);
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::CheckboxWidth("Routes"));
    ImGui::Checkbox("Routes", &s.showRoutes);
    DrawAllWorldsSwitch();
    ui::FlowSameLine(ImGui::GetFrameHeight());
    if (ui::IconButton(ICON_FA_EXPAND, "Fit the map")) {
        s.zoom = 1.0f;
        s.pan = {0, 0};
    }

    const Texture tex = LoadTexture(shown);
    if (!tex.valid()) {
        ImGui::TextColored(p.danger, "Couldn't load %s", look ? look->image.c_str() : m.rel.c_str());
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
    std::vector<int> numbers;
    for (std::size_t i = 0; i < m.pins.size(); ++i)
        if (m.pins[i].number > 0) numbers.push_back(static_cast<int>(i));
    std::sort(numbers.begin(), numbers.end(), [&](int a, int b) {
        return m.pins[static_cast<std::size_t>(a)].number < m.pins[static_cast<std::size_t>(b)].number;
    });
    if (s.marked >= static_cast<int>(m.pins.size())) s.marked = -1;
    const float all = ImGui::GetContentRegionAvail().x,
                beside = numbers.empty() ? 0 : std::min(ImGui::GetFontSize() * 16, all * 0.4f);
    const ImVec2 size(all - (numbers.empty() ? 0 : beside + ImGui::GetStyle().ItemSpacing.x),
                      std::max(ImGui::GetContentRegionAvail().y, 240.0f));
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
    if (ImGui::IsItemActive() && s.drag < 0 && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        s.pan.x += ImGui::GetIO().MouseDelta.x;
        s.pan.y += ImGui::GetIO().MouseDelta.y;
    }
    if (!numbers.empty()) {
        ImGui::SetCursorScreenPos(ImVec2(origin.x + size.x + ImGui::GetStyle().ItemSpacing.x, origin.y));
        dl->PopClipRect();
        ImGui::BeginChild("##numbers", ImVec2(beside, size.y), ImGuiChildFlags_Borders);
        if (const int to = drawNumberList(ctx, s, m, numbers); to >= 0) {
            s.marked = to;
            s.showPins = true;
            s.zoom = std::max(s.zoom, 3.0f);
            const dnd::MapPoint& at = m.pins[static_cast<std::size_t>(to)].at;
            s.pan = {(static_cast<float>(tex.width) / 2 - static_cast<float>(at.x)) * fit * s.zoom,
                     (static_cast<float>(tex.height) / 2 - static_cast<float>(at.y)) * fit * s.zoom};
        }
        ImGui::EndChild();
        dl->PushClipRect(origin, end, true);
    }
    if (s.centerOn >= 0 && s.centerOn < static_cast<int>(m.pins.size())) {
        const MapPin& pin = m.pins[static_cast<std::size_t>(s.centerOn)];
        const dnd::MapPoint at =
            pin.leaflet ? dnd::leafletMarkerPixel(m.leaflet, pin.m, tex.width, tex.height) : pin.at;
        s.zoom = pin.number > 0 ? 3.0f : 2.0f;
        s.pan = {(static_cast<float>(tex.width) / 2 - static_cast<float>(at.x)) * fit * s.zoom,
                 (static_cast<float>(tex.height) / 2 - static_cast<float>(at.y)) * fit * s.zoom};
    }
    s.centerOn = -1;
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
            const dnd::MapPoint at = s.drag == static_cast<int>(i) ? s.dragAt
                                     : pin.leaflet ? dnd::leafletMarkerPixel(m.leaflet, pin.m, tex.width, tex.height)
                                                   : pin.at;
            const ImVec2 c = toScreen(at);
            const bool over = hovered && (c.x - mouse.x) * (c.x - mouse.x) + (c.y - mouse.y) * (c.y - mouse.y) <=
                                             radius * radius * 3.0f;
            if (over) hover = static_cast<int>(i);
            if (pin.number > 0) { // its name is in the list beside the map
                const std::string number = std::to_string(pin.number);
                ImVec2 wide = ImGui::CalcTextSize(number.c_str());
                float r = std::max(wide.x, wide.y) * 0.5f + 3, font = ImGui::GetFontSize();
                if (const float there = static_cast<float>(m.disc) * k; there > r) { // over the picture's own
                    const float by = there / r;
                    r = there, font *= by, wide = ImVec2(wide.x * by, wide.y * by);
                }
                const float grown = over ? r * 1.15f : r;
                dl->AddCircleFilled(c, grown, IM_COL32(242, 228, 192, 255));
                dl->AddCircle(c, grown, IM_COL32(58, 34, 22, 255), 0, 1.5f);
                if (s.marked == static_cast<int>(i)) dl->AddCircle(c, grown + 4, ImGui::GetColorU32(p.accent), 0, 3);
                dl->AddText(ImGui::GetFont(), font, ImVec2(c.x - wide.x / 2, c.y - wide.y / 2),
                            IM_COL32(58, 34, 22, 255), number.c_str());
                continue;
            }
            const ImVec4 fill = pin.notePath.empty() ? p.textMuted : (pin.leaflet ? p.danger : p.accent);
            dl->AddCircleFilled(c, over ? radius * 1.3f : radius, ImGui::GetColorU32(fill));
            dl->AddCircle(c, over ? radius * 1.3f : radius, IM_COL32(0, 0, 0, 200), 0, 1.5f);
            if (s.marked == static_cast<int>(i))
                dl->AddCircle(c, radius * 1.3f + 4, ImGui::GetColorU32(p.accent), 0, 3);
            const ImVec2 ts = ImGui::CalcTextSize(pin.name.c_str());
            const ImVec2 at2(c.x - ts.x * 0.5f, c.y + radius + 3);
            dl->AddRectFilled(ImVec2(at2.x - 3, at2.y - 1), ImVec2(at2.x + ts.x + 3, at2.y + ts.y + 1),
                              IM_COL32(0, 0, 0, 150), 3.0f);
            dl->AddText(at2, IM_COL32(255, 255, 255, 235), pin.name.c_str());
        }
    }
    dl->PopClipRect();
    if (s.editing) {
        // Edit mode (#448): press on a marker and drag to move it; a click opens it; a click on the map adds one.
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const dnd::MapPoint under{(mouse.x - imageMin.x) / k, (mouse.y - imageMin.y) / k};
        const bool onImage = under.x >= 0 && under.y >= 0 && under.x <= tex.width && under.y <= tex.height;
        if (hover >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        if (hover >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            s.drag = hover;
            const MapPin& pin = m.pins[static_cast<std::size_t>(hover)];
            s.dragAt = pin.leaflet ? dnd::leafletMarkerPixel(m.leaflet, pin.m, tex.width, tex.height) : pin.at;
        }
        if (s.drag >= 0 && s.drag < static_cast<int>(m.pins.size())) {
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f) && onImage) s.dragAt = under;
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
                if (std::abs(moved.x) + std::abs(moved.y) > 3.0f) {
                    std::vector<MapPin> pins = m.pins;
                    MapPin& pin = pins[static_cast<std::size_t>(s.drag)];
                    if (pin.leaflet) {
                        const auto at = dnd::leafletMarkerAt(m.leaflet, s.dragAt, tex.width, tex.height);
                        pin.m.lat = at.lat;
                        pin.m.lng = at.lng;
                    } else {
                        pin.at = s.dragAt;
                    }
                    m.pins = pins; // shown at once; the vault catches up
                    saveMarkers(m, pins, tex.width, tex.height);
                } else {
                    const MapPin& pin = m.pins[static_cast<std::size_t>(s.drag)];
                    s.editPin = s.drag;
                    s.editName = pin.name;
                    s.editNote = pin.m.link;
                    s.editCity = pickedFor(s, pin);
                    s.editBattles = pin.battles;
                    s.openEditor = true;
                }
                s.drag = -1;
            }
        } else if (hovered && hover < 0 && onImage && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
                   std::abs(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x) +
                           std::abs(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).y) <=
                       3.0f) {
            s.editPin = -1;
            s.newAt = under;
            s.editName.clear();
            s.editNote.clear();
            s.editCity.clear();
            s.editBattles.clear();
            s.openEditor = true;
        }
        drawMarkerEditor(s, m, tex.width, tex.height);
        return;
    }
    if (hover >= 0) {
        const MapPin& pin = m.pins[static_cast<std::size_t>(hover)];
        const std::string battle = BattleMapFor(pin.battles);
        const bool menu = !pin.city.empty() || !battle.empty(), opens = menu || !pin.notePath.empty();
        ImGui::SetMouseCursor(opens ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_Arrow);
        std::string tip = pin.name;
        loadSettlements(s);
        if (const auto* st = pin.notePath.empty() ? nullptr : dnd::findSettlement(s.settlements, pin.notePath)) {
            if (const std::string summary = dnd::settlementSummary(*st); !summary.empty()) tip += "\n" + summary;
            if (const int people = s.peopleCount[st->path]; people > 0)
                tip += "\n" + std::to_string(people) + (people == 1 ? " person lives here" : " people live here");
        }
        if (!pin.city.empty())
            tip += m.city ? "\nClick for its district map" : "\nClick for its city map";
        else if (!battle.empty())
            tip += "\nClick for its battle map";
        else if (opens)
            tip += "\nClick to open the note";
        ui::ShowTooltip(tip.c_str());
        if (opens && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
            ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x == 0 &&
            ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).y == 0) {
            if (menu)
                s.menuPin = hover, s.openMenu = true;
            else
                OpenNoteInBrowser(ctx, pin.notePath);
        }
    }
    if (std::exchange(s.openMenu, false)) ImGui::OpenPopup("##townmenu");
    drawTownMenu(ctx, s, m);
}

} // namespace MyApp
