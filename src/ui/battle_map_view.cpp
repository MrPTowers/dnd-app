// The Encounter page's battle map (for games without TaleSpire): any image with a grid aligned over it,
// tokens for the encounter's combatants, and measuring. Maps are saved with the campaign as
// "DnD Toolbox/Battle maps/<name>.json".

#include "core/battle_map.h"
#include "core/battle_map_pdf.h"
#include "core/building_maps.h"
#include "core/campaign.h" // safeNoteName
#include "core/character.h"
#include "core/encounter.h"
#include "core/map_furniture.h"
#include "core/map_generator.h"
#include "core/map_key.h"
#include "core/map_slab.h"
#include "core/sight.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/themes.h"
#include "ui/campaign_store.h"
#include "ui/monsters.h"
#include "ui/symbiote.h"
#include "ui/textures.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/tools.h"
#include "ui/vault_store.h"
#include "ui/widgets.h"
#include "ui/window_utils.h" // OpenExternal

#include "ui/file_picker.h"
#include <IconsFontAwesome6.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>

namespace MyApp {

namespace {

namespace fs = std::filesystem;

enum class Tool { Move, Measure, Align, Fog, Walls };
// The Walls tool's modes (#501); rooms (#508) and furniture (#520) on generated maps.
enum WallMode { kWall, kDoor, kLight, kSelect, kRoom, kFurniture };

// Walls, doors and lights as they were before a change, for Undo.
struct WallsSnapshot {
    std::vector<dnd::MapWall> walls;
    std::vector<dnd::MapDoor> doors;
    std::vector<dnd::MapLight> lights;
};

struct MapViewState {
    std::string folder; // campaign the list belongs to
    std::vector<std::string> names;
    dnd::BattleMap map;
    bool loaded = false;
    FilePicker picker;
    std::string newName;
    Tool tool = Tool::Move;
    float zoom = 1.0f;
    ImVec2 pan{0, 0};
    std::string placing;  // a combatant picked in the side list, placed by clicking a cell
    std::string dragging; // a token being moved
    bool measuring = false;
    std::pair<int, int> measureFrom{0, 0};
    bool aligning = false;
    ImVec2 alignFrom{0, 0}; // image pixels
    int alignCells = 3;
    int brush = 1;         // fog brush radius in cells
    bool painting = false; // a fog stroke in progress (saved when it ends)
    // The Walls tool (#501): a chain of walls (or a door) being drawn from `chainFrom`, the light kind to place,
    // the picked item (0 wall, 1 door, 2 light) and the undo steps.
    int wallMode = kWall;
    bool chaining = false;
    std::pair<double, double> chainFrom{0, 0};
    int lightKind = 0;
    int selKind = -1, selIndex = -1;
    std::vector<WallsSnapshot> undo;
    std::string openRequest, toolRequest; // ShowBattleMap, done once the campaign's list is read
    // Line of sight (#503): see as a token ("" nobody, "#players" every player token), shade the light for the DM,
    // and the last sight worked out (redone when the map, the picked view or the encounter changes).
    std::string seeAs;
    bool shadeLight = false;
    int version = 0;
    struct CachedSight {
        std::string key;
        dnd::SightGrid grid;
    };
    std::map<std::string, CachedSight> sights; // by who looks (also each player's page, #504)
    dnd::SightGrid sight;                      // what `seeAs` sees, this frame
    // The generator (#505): its dialog's choices and preview, and the open map's generated data (room numbers).
    bool genAsk = false;
    // Editing a generated map's rooms (#508): the picked room, dragging it or a new room's box, from this cell.
    int roomSel = 0;
    bool roomDragging = false, roomBoxing = false, syncing = false;
    // Furniture mode (#520): the piece to place and its turn, the picked piece (an index into the props), a drag.
    std::string furnKind = "table";
    int furnRot = 0, propSel = -1;
    bool propDragging = false;
    std::pair<int, int> propFrom{0, 0};
    std::pair<int, int> roomFrom;
    bool fitRequest = false; // a map just opened: fit a picture bigger than the canvas (#505)
    std::uint32_t genSeedRequest = 0;
    bool genCreate = false;
    dnd::GenOptions gen;
    int genSize = 1; // Small, Medium, Large, Custom
    int genLook = 0; // ink, painted (#507)
    FilePicker pngPicker;
    std::string genKey;
    dnd::GeneratedMap genPreview;
    int genParsedVersion = -1;
    bool prep = false;    // the Maps page's state (#513): no tokens, fog, sight or players
    std::string renameTo; // the Rename... popup's text
    int rev = 0;          // the open map's revision when read or saved here
    int listSeen = -1;    // listRev() when the list was read
    std::optional<dnd::GeneratedMap> genParsed;
    dnd::Slab mapSlab; // the open map as a TaleSpire slab (#511), made when its popup opens
    // Printing at 1-inch squares (#336).
    dnd::MapPrintOptions print;
    FilePicker printPicker;
    FilePicker exportPicker; // .dd2vtt export (#502)
    // Free tokens (#515): the Add/Edit popup's draft, the token it edits ("" for a new one), and one being placed.
    std::string tokenName, tokenEditing;
    dnd::MapToken::Free tokenDraft;
    bool tokenAsk = false;
    std::optional<dnd::MapToken::Free> placingFree;
    std::string tokenMenu; // the free token whose right-click menu is open
    FilePicker tokenPicker;
};

MapViewState& state() { // the Encounter page's map: playing it
    static MapViewState s;
    return s;
}
MapViewState& prepState() { // the Maps page's (#513): making and preparing maps
    static MapViewState s = [] {
        MapViewState m;
        m.prep = true;
        return m;
    }();
    return s;
}

// Both pages can have the same map open (#513): a save bumps the map's revision, and the other page reads it again.
std::map<std::string, int>& mapRevs() {
    static std::map<std::string, int> revs;
    return revs;
}
int& listRev() { // maps added, renamed or deleted
    static int rev = 0;
    return rev;
}

std::string mapsDir() { return campaigns().campaign->dataDir() + "/Battle maps"; }
// Which map a Slab library entry is built from (#511).
std::string slabSource(const std::string& map) { return campaigns().campaign->folder() + "/" + map; }

void refreshList(MapViewState& s) {
    s.names.clear();
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::u8path(mapsDir()), ec))
        if (entry.path().extension() == ".json") s.names.push_back(entry.path().stem().u8string());
    std::sort(s.names.begin(), s.names.end());
    s.listSeen = listRev();
}

void storeGenerated(MapViewState& s, const dnd::GeneratedMap& before, const dnd::GeneratedMap& g);
bool wallsDiffer(const dnd::GeneratedMap& g, const dnd::BattleMap& m);

void saveMap(MapViewState& s) {
    ++s.version; // the sight is worked out again
    if (!s.loaded || s.map.name.empty()) return;
    // The Walls tool's changes on a generated map go into its data and picture (#508).
    if (!s.map.generated.empty() && s.tool == Tool::Walls && !s.syncing)
        if (auto g = dnd::generatedMapFromJson(s.map.generated); g && wallsDiffer(*g, s.map)) {
            const dnd::GeneratedMap before = *g;
            dnd::applyWallEdits(*g, s.map.walls, s.map.doors);
            storeGenerated(s, before, *g);
            return;
        }
    std::error_code ec;
    fs::create_directories(fs::u8path(mapsDir()), ec);
    SaveOrToast(mapsDir() + "/" + s.map.name + ".json", dnd::battleMapToJson(s.map), "the map");
    s.rev = ++mapRevs()[s.map.name];
}

void openMap(MapViewState& s, const std::string& name) {
    const auto text = dnd::readFile(mapsDir() + "/" + name + ".json");
    const auto map = text ? dnd::battleMapFromJson(*text) : std::nullopt;
    if (!map) {
        Toast("Couldn't read the map " + name, ToastKind::Error);
        return;
    }
    s.map = *map;
    s.map.name = name;
    s.loaded = true;
    s.rev = mapRevs()[name];
    ++s.version;
    s.zoom = 1.0f;
    s.pan = {0, 0};
    s.fitRequest = true;
}

// The other page saved the open map, or the list changed (#513): read them again, keeping the view.
void closeMap(MapViewState& s);
void syncMap(MapViewState& s) {
    if (s.listSeen != listRev()) {
        refreshList(s);
        if (s.loaded && std::find(s.names.begin(), s.names.end(), s.map.name) == s.names.end()) closeMap(s);
    }
    if (!s.loaded || mapRevs()[s.map.name] == s.rev) return;
    const auto text = dnd::readFile(mapsDir() + "/" + s.map.name + ".json");
    const auto map = text ? dnd::battleMapFromJson(*text) : std::nullopt;
    s.rev = mapRevs()[s.map.name];
    if (!map) return;
    const std::string name = s.map.name;
    s.map = *map;
    s.map.name = name;
    s.selKind = s.selIndex = -1;
    ++s.version;
}

// Puts the map away (#371): it stays in the list; players stop seeing it.
void closeMap(MapViewState& s) {
    s.loaded = false;
    s.map = {};
    s.placing.clear();
    s.dragging.clear();
    s.measuring = s.aligning = s.painting = s.chaining = false;
    s.selKind = s.selIndex = -1;
    s.undo.clear();
}

void pushUndo(MapViewState& s) {
    s.undo.push_back({s.map.walls, s.map.doors, s.map.lights});
    if (s.undo.size() > 100) s.undo.erase(s.undo.begin());
}

void deleteSelected(MapViewState& s) {
    const auto i = static_cast<std::size_t>(s.selIndex);
    pushUndo(s);
    if (s.selKind == 0 && i < s.map.walls.size()) s.map.walls.erase(s.map.walls.begin() + s.selIndex);
    if (s.selKind == 1 && i < s.map.doors.size()) s.map.doors.erase(s.map.doors.begin() + s.selIndex);
    if (s.selKind == 2 && i < s.map.lights.size()) s.map.lights.erase(s.map.lights.begin() + s.selIndex);
    s.selKind = s.selIndex = -1;
}

// The Walls tool's row: the mode, the light kind, Undo and Clear, the picked item's settings and a hint (#501).
void storeGenerated(MapViewState& s, const dnd::GeneratedMap& before, const dnd::GeneratedMap& g);
std::uint32_t freshSeed();

// Rooms mode (#508): the picked room's reroll and delete, and how to add and move rooms.
void drawRoomTools(MapViewState& s) {
    const Palette& p = palette();
    auto g = dnd::generatedMapFromJson(s.map.generated);
    if (!g) return;
    if (s.roomSel > static_cast<int>(g->rooms.size())) s.roomSel = 0;
    if (s.roomSel > 0) {
        ui::FlowSameLine(ImGui::CalcTextSize("Room 99").x);
        ImGui::Text("Room %d", s.roomSel);
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_DICE "  Reroll room"));
        if (ui::Button(ICON_FA_DICE "  Reroll room")) {
            const dnd::GeneratedMap before = *g;
            dnd::rerollGeneratedRoom(*g, s.roomSel, freshSeed());
            storeGenerated(s, before, *g);
        }
        ui::Tooltip("New things in this room: furniture, pillars, a brazier. Its size, doors and key stay.");
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_TRASH "  Delete room"));
        if (ui::Button(ICON_FA_TRASH "  Delete room") || ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            const int n = s.roomSel;
            ui::RequestConfirm("Delete room " + std::to_string(n) + "?",
                               "It goes back to rock with its doors and things, and the rooms after it move down a "
                               "number.",
                               "Delete", [n, ps = &s] {
                                   MapViewState& st = *ps;
                                   auto gg = dnd::generatedMapFromJson(st.map.generated);
                                   if (!gg) return;
                                   const dnd::GeneratedMap before = *gg;
                                   if (dnd::deleteGeneratedRoom(*gg, n)) storeGenerated(st, before, *gg);
                                   st.roomSel = 0;
                               });
        }
    }
    ui::WrapText(p.textMuted, "Drag across rock to add a room. Click a room's number to pick it; drag the number to "
                              "move the room (its doors stay behind: add new ones with Door). Doors and walls you "
                              "change with the other modes go into the map's picture too.");
}

// Furniture mode (#520): the palette and the turn for new pieces; the picked piece's turn, delete and effects.
void drawFurnitureTools(MapViewState& s) {
    const Palette& p = palette();
    auto g = dnd::generatedMapFromJson(s.map.generated);
    if (!g) return;
    if (s.propSel >= static_cast<int>(g->props.size())) s.propSel = -1;
    const float em = ImGui::GetFontSize();
    const dnd::FurnitureKind* kind = dnd::furnitureKind(s.furnKind);
    ui::FlowSameLine(em * 12);
    ImGui::SetNextItemWidth(em * 12);
    if (ImGui::BeginCombo("##furnkind", kind ? kind->name : "Pick a piece", ImGuiComboFlags_HeightLarge)) {
        static char filter[48] = "";
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##furnfilter", "Search", filter, sizeof filter);
        std::vector<const dnd::FurnitureKind*> kinds;
        for (const auto& k : dnd::furnitureKinds()) kinds.push_back(&k);
        std::sort(kinds.begin(), kinds.end(),
                  [](const auto* a, const auto* b) { return std::string(a->name) < std::string(b->name); });
        const std::string want = dnd::toLower(filter);
        for (const auto* k : kinds) {
            if (!want.empty() && dnd::toLower(k->name).find(want) == std::string::npos) continue;
            const std::string label =
                std::string(k->name) + "  (" + std::to_string(k->w) + "\xc3\x97" + std::to_string(k->h) + ")";
            if (ui::FitSelectable(label, s.furnKind == k->id)) {
                s.furnKind = k->id;
                s.propSel = -1;
            }
        }
        ImGui::EndCombo();
    }
    ui::Tooltip("The piece a click on open ground places (pick a placed piece to change it instead)");
    const auto turnLabel = ICON_FA_ROTATE_RIGHT "  Turn";
    ui::FlowSameLine(ui::ButtonWidth(turnLabel));
    if (ui::Button(turnLabel) || (ImGui::IsKeyPressed(ImGuiKey_R, false) && !ImGui::GetIO().WantTextInput)) {
        if (s.propSel >= 0) {
            const dnd::GeneratedMap before = *g;
            if (dnd::turnGeneratedProp(*g, s.propSel))
                storeGenerated(s, before, *g);
            else
                Toast("There's no room to turn it there", ToastKind::Info);
        } else {
            s.furnRot = (s.furnRot + 1) & 3;
        }
    }
    ui::Tooltip("A quarter turn clockwise: the picked piece, or the next one placed (R)");
    if (s.propSel >= 0) {
        dnd::GenProp prop = g->props[static_cast<std::size_t>(s.propSel)];
        const dnd::FurnitureKind* k = dnd::furnitureKind(prop.kind);
        std::string name = k ? k->name : prop.kind;
        if (!k && !name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        const auto deleteLabel = ICON_FA_TRASH "  Delete";
        ui::FlowSameLine(ui::ButtonWidth(deleteLabel));
        if (ui::Button(deleteLabel) || ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
            const dnd::GeneratedMap before = *g;
            if (dnd::deleteGeneratedProp(*g, s.propSel)) storeGenerated(s, before, *g);
            s.propSel = -1;
            return;
        }
        ui::FlowSameLine(em * 8);
        ui::FitText(name, em * 8);
        bool changed = false;
        ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::CalcTextSize("Blocks movement").x + em);
        changed |= ImGui::Checkbox("Blocks movement", &prop.blocks);
        ui::Tooltip("Players can't put their token on it");
        ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::CalcTextSize("Blocks sight").x + em);
        changed |= ImGui::Checkbox("Blocks sight", &prop.sight);
        ui::Tooltip("Walls round it for line of sight");
        ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::CalcTextSize("Difficult terrain").x + em);
        changed |= ImGui::Checkbox("Difficult terrain", &prop.difficult);
        ui::Tooltip("Hatched on your map, not on the players'");
        if (changed) {
            const dnd::GeneratedMap before = *g;
            g->props[static_cast<std::size_t>(s.propSel)] = prop;
            dnd::rebuildWalls(*g);
            storeGenerated(s, before, *g);
        }
    }
    ui::WrapText(p.textMuted, "Click open ground to place the piece; click a piece to pick it, drag it to move it. "
                              "The map's picture redraws after each change.");
}

void drawWallsToolbar(MapViewState& s) {
    const Palette& p = palette();
    static const char* const kModes[] = {ICON_FA_DRAW_POLYGON " Wall",   ICON_FA_DOOR_CLOSED " Door",
                                         ICON_FA_FIRE " Light",          ICON_FA_ARROW_POINTER " Select",
                                         ICON_FA_VECTOR_SQUARE " Rooms", ICON_FA_COUCH " Furniture"};
    const bool generated = !s.map.generated.empty();
    if (!generated && s.wallMode >= kRoom) s.wallMode = kWall;
    if (ui::SegmentedControl("##wallmode", kModes, generated ? 6 : 4, &s.wallMode)) {
        s.chaining = false;
        s.selKind = s.selIndex = -1;
        s.propSel = -1;
    }
    if (s.wallMode == kLight) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
        const dnd::MapLightKind& k = dnd::kMapLightKinds[s.lightKind];
        const std::string shown =
            std::string(k.name) + " (" + std::to_string(k.bright) + " / " + std::to_string(k.dim) + " ft)";
        if (ImGui::BeginCombo("##lightkind", shown.c_str())) {
            for (int i = 0; i < dnd::kMapLightKindCount; ++i) {
                const auto& o = dnd::kMapLightKinds[i];
                const std::string label = std::string(o.name) + "  " + std::to_string(o.bright) + " ft bright, " +
                                          std::to_string(o.dim) + " ft dim";
                if (ui::Selectable(label.c_str(), i == s.lightKind)) s.lightKind = i;
            }
            ImGui::EndCombo();
        }
    }
    if (s.wallMode == kRoom) {
        drawRoomTools(s);
        return;
    }
    if (s.wallMode == kFurniture) {
        drawFurnitureTools(s);
        return;
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ROTATE_LEFT "  Undo"));
    ImGui::BeginDisabled(s.undo.empty());
    if (ui::Button(ICON_FA_ROTATE_LEFT "  Undo")) {
        s.map.walls = s.undo.back().walls;
        s.map.doors = s.undo.back().doors;
        s.map.lights = s.undo.back().lights;
        s.undo.pop_back();
        s.selKind = s.selIndex = -1;
        s.chaining = false;
        saveMap(s);
    }
    ImGui::EndDisabled();
    ui::FlowSameLine(ui::ButtonWidth("Clear all"));
    ImGui::BeginDisabled(s.map.walls.empty() && s.map.doors.empty() && s.map.lights.empty());
    if (ui::Button("Clear all"))
        ui::RequestConfirm("Clear the walls?",
                           "Every wall, door and light on this map is removed (Undo brings them back).", "Clear",
                           [ps = &s] {
                               MapViewState& st = *ps;
                               pushUndo(st);
                               st.map.walls.clear();
                               st.map.doors.clear();
                               st.map.lights.clear();
                               st.selKind = st.selIndex = -1;
                               saveMap(st);
                           });
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(p.textMuted, "%zu walls, %zu doors, %zu lights", s.map.walls.size(), s.map.doors.size(),
                       s.map.lights.size());
    // The picked item.
    bool changed = false;
    if (s.selKind == 1 && s.selIndex < static_cast<int>(s.map.doors.size())) {
        dnd::MapDoor& d = s.map.doors[static_cast<std::size_t>(s.selIndex)];
        ImGui::TextUnformatted(ICON_FA_DOOR_CLOSED " Door");
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Open", &d.open);
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Locked", &d.locked);
        ui::Tooltip("Players can't open it");
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Secret", &d.secret);
        ui::Tooltip("Looks like wall to players; untick to reveal it");
    } else if (s.selKind == 2 && s.selIndex < static_cast<int>(s.map.lights.size())) {
        dnd::MapLight& l = s.map.lights[static_cast<std::size_t>(s.selIndex)];
        ImGui::Text(ICON_FA_FIRE " %s", l.kind.empty() ? "Light" : l.kind.c_str());
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Lit", &l.on);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        changed |= ui::InputInt("bright ft", &l.bright, 5, 10);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        changed |= ui::InputInt("dim ft", &l.dim, 5, 10);
        l.bright = std::clamp(l.bright, 0, 1000);
        l.dim = std::clamp(l.dim, 0, 1000);
    } else if (s.selKind == 0) {
        ImGui::TextUnformatted(ICON_FA_DRAW_POLYGON " Wall");
    }
    if (s.selKind >= 0) {
        ImGui::SameLine();
        if (ui::Button(ICON_FA_TRASH "  Delete")) {
            deleteSelected(s);
            changed = true;
        }
    }
    if (changed) saveMap(s);
    static const char* const kHints[] = {
        "Click corner to corner to draw walls; each click goes on from the last. Right-click or Esc ends the line. "
        "Hold Alt to place off the grid.",
        "Click the door's two ends (a door on a wall cuts its stretch out). Click a door with the Move tool to open or "
        "close it.",
        "Click to place a light in a square's middle. Lights show and light the map once line of sight is on.",
        "Click a wall, door or light to change or delete it (Delete key)."};
    ui::WrapText(p.textMuted, kHints[s.wallMode]);
}

// Walls, doors and lights over the map, for the DM: all of it in the Walls tool, otherwise the doors and lights (#501).
template <class ToScreen>
void drawWallsOverlay(ImDrawList* dl, const MapViewState& s, ToScreen toScreen, bool full) {
    const dnd::BattleMap& m = s.map;
    const float z = s.zoom;
    const auto at = [&](double gx, double gy) {
        const auto [px, py] = m.toPixels(gx, gy);
        return toScreen(px, py);
    };
    const auto picked = [&](int kind, std::size_t i) { return s.selKind == kind && s.selIndex == static_cast<int>(i); };
    if (full)
        for (std::size_t i = 0; i < m.walls.size(); ++i) {
            const auto& w = m.walls[i];
            dl->AddLine(at(w.x1, w.y1), at(w.x2, w.y2),
                        picked(0, i) ? IM_COL32(255, 230, 120, 255) : IM_COL32(235, 110, 40, 230),
                        std::max(2.0f, 3.0f * z));
        }
    for (std::size_t i = 0; i < m.doors.size(); ++i) {
        const auto& d = m.doors[i];
        const ImVec2 a = at(d.x1, d.y1), b = at(d.x2, d.y2);
        // A door: a dark bar with a light core (wood, or violet for a secret one), so it stands out on a wall.
        const ImU32 color = picked(1, i) ? IM_COL32(255, 230, 120, 255)
                            : d.secret   ? IM_COL32(200, 140, 255, 245)
                                         : IM_COL32(240, 200, 140, 245);
        const float thick = std::max(5.0f, 9.0f * z);
        const auto bar = [&](ImVec2 from, ImVec2 to) {
            dl->AddLine(from, to, IM_COL32(25, 15, 5, 240), thick);
            dl->AddLine(from, to, color, thick * 0.45f);
        };
        if (d.open) { // open: the ends only, so the gap shows
            const ImVec2 dir((b.x - a.x) * 0.2f, (b.y - a.y) * 0.2f);
            bar(a, ImVec2(a.x + dir.x, a.y + dir.y));
            bar(b, ImVec2(b.x - dir.x, b.y - dir.y));
        } else {
            bar(a, b);
        }
        if (d.locked) {
            const ImVec2 mid((a.x + b.x) / 2, (a.y + b.y) / 2), ts = ImGui::CalcTextSize(ICON_FA_LOCK);
            dl->AddText(ImVec2(mid.x - ts.x / 2, mid.y - ts.y / 2), IM_COL32(255, 255, 255, 240), ICON_FA_LOCK);
        }
    }
    for (std::size_t i = 0; i < m.lights.size(); ++i) {
        const auto& l = m.lights[i];
        const ImVec2 c = at(l.x, l.y);
        if (full && l.on) { // its reach: bright, then dim (5 ft squares)
            const float sq = static_cast<float>(m.cell) * z / 5.0f;
            dl->AddCircle(c, l.bright * sq, IM_COL32(255, 210, 90, 110), 0, 1.5f);
            dl->AddCircle(c, (l.bright + l.dim) * sq, IM_COL32(255, 210, 90, 60), 0, 1.0f);
        }
        const float r = std::max(5.0f, static_cast<float>(m.cell) * z * 0.18f);
        dl->AddCircleFilled(c, r, l.on ? IM_COL32(255, 200, 70, 240) : IM_COL32(110, 110, 110, 220));
        dl->AddCircle(c, r, picked(2, i) ? IM_COL32(255, 255, 255, 255) : IM_COL32(40, 30, 10, 220), 0, 1.5f);
    }
}

// Deletes a saved map (#371) and the picture the app copied for it under "DnD Toolbox/Maps" (a Universal VTT
// import), unless another map uses that picture. A picture picked from elsewhere is the user's and stays.
void deleteMap(MapViewState& s, const std::string& name, const std::string& image) {
    std::error_code ec;
    if (!fs::remove(fs::u8path(mapsDir() + "/" + name + ".json"), ec) || ec) {
        Toast("Couldn't delete the map " + name, ToastKind::Error);
        return;
    }
    if (s.loaded && s.map.name == name) closeMap(s);
    ++listRev();
    refreshList(s);
    const fs::path picture = fs::u8path(image).lexically_normal();
    const fs::path copies = fs::u8path(campaigns().campaign->dataDir() + "/Maps").lexically_normal();
    const bool copied = !image.empty() && picture.parent_path() == copies;
    bool shared = false;
    for (const auto& other : s.names) {
        const auto text = dnd::readFile(mapsDir() + "/" + other + ".json");
        const auto map = text ? dnd::battleMapFromJson(*text) : std::nullopt;
        if (map && fs::u8path(map->image).lexically_normal() == picture) shared = true;
    }
    if (copied && !shared) fs::remove(picture, ec);
    Toast("Deleted the map " + name, ToastKind::Success);
}

// Short token label: initials and a trailing number ("Goblin 2" -> "G2", "Icarus" -> "Ic").
std::string initials(const std::string& name) {
    std::string out, number;
    for (std::size_t i = name.size(); i > 0 && std::isdigit(static_cast<unsigned char>(name[i - 1])); --i)
        number.insert(number.begin(), name[i - 1]);
    if (!name.empty()) out += static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    if (number.empty() && name.size() > 1) out += name[1];
    return out + number;
}

// A new map from the picked file: an image (then fit the grid by hand) or a Universal VTT file, which brings its
// grid (#335). It takes the typed name, or the file's.
void newMapFromFile(MapViewState& s, const std::string& file) {
    std::string name = dnd::trim(s.newName);
    if (name.empty()) name = std::filesystem::u8path(file).stem().u8string();
    name = dnd::safeNoteName(name);
    if (dnd::isUniversalVttFile(file)) { // #335: the picture goes beside the encounter setups
        std::string error;
        if (auto map = dnd::importUniversalVtt(file, campaigns().campaign->dataDir() + "/Maps", name, &error)) {
            s.map = std::move(*map);
            s.loaded = true;
            s.newName.clear();
            s.tool = Tool::Move;
            saveMap(s);
            ++listRev();
            refreshList(s);
            const std::size_t walls = s.map.walls.size(), doors = s.map.doors.size(), lights = s.map.lights.size();
            Toast("Imported " + name + " with its grid" +
                      (walls + doors + lights ? ", " + std::to_string(walls) + " walls, " + std::to_string(doors) +
                                                    " doors and " + std::to_string(lights) + " lights"
                                              : std::string()),
                  ToastKind::Success);
        } else {
            Toast("Couldn't import the map: " + error, ToastKind::Error);
        }
    } else {
        s.map = {};
        s.map.name = name;
        s.map.image = file;
        s.loaded = true;
        s.newName.clear();
        s.tool = Tool::Align;
        saveMap(s);
        ++listRev();
        refreshList(s);
        Toast("Drag across 3 grid squares to fit the grid", ToastKind::Info);
    }
}

// The generator (#505) ------------------------------------------------------------------------------------------

constexpr int kGeneratedPx = 70; // pixels a square in a generated map's picture

std::uint32_t freshSeed() {
    static std::random_device device;
    return device() % 999999 + 1;
}

// A generated map drawn small: floor, walls, doors (locked red, secret violet) and room numbers.
void drawGeneratedPreview(const dnd::GeneratedMap& m, float width, float height) {
    const ImVec2 o = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, height));
    if (m.width <= 0 || m.height <= 0) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float k = std::min(width / m.width, height / m.height);
    const ImVec2 at(o.x + (width - k * m.width) / 2, o.y + (height - k * m.height) / 2);
    const auto P = [&](double x, double y) {
        return ImVec2(at.x + static_cast<float>(x) * k, at.y + static_cast<float>(y) * k);
    };
    static const ImU32 kTile[] = {IM_COL32(43, 38, 32, 255),    IM_COL32(227, 214, 184, 255),
                                  IM_COL32(111, 155, 179, 255), IM_COL32(159, 174, 120, 255),
                                  IM_COL32(184, 142, 94, 255),  IM_COL32(201, 178, 138, 255)};
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            dl->AddRectFilled(P(x, y), P(x + 1, y + 1), kTile[std::min<int>(m.tile(x, y), 5)]);
    const float t = std::max(1.0f, k * 0.18f);
    for (const auto& w : m.walls) dl->AddLine(P(w.x1, w.y1), P(w.x2, w.y2), IM_COL32(28, 23, 18, 255), t);
    for (const auto& pr : m.props) // things that block sight, as dots (trees green)
        if (pr.blocks)
            dl->AddCircleFilled(P(pr.x + pr.w / 2, pr.y + pr.h / 2),
                                std::max(1.0f, static_cast<float>(std::min(pr.w, pr.h)) * k / 2),
                                pr.kind == "tree" ? IM_COL32(47, 74, 38, 255) : IM_COL32(90, 84, 76, 255));
    for (const auto& d : m.doors)
        dl->AddLine(P(d.x1, d.y1), P(d.x2, d.y2),
                    d.secret   ? IM_COL32(170, 110, 230, 255)
                    : d.locked ? IM_COL32(220, 70, 60, 255)
                               : IM_COL32(200, 140, 60, 255),
                    t * 1.6f);
    if (k >= 5)
        for (std::size_t i = 0; i < m.rooms.size(); ++i) {
            const std::string n = std::to_string(i + 1);
            const ImVec2 size = ImGui::CalcTextSize(n.c_str());
            const ImVec2 c = P(m.rooms[i].labelX, m.rooms[i].labelY);
            dl->AddText(ImVec2(c.x - size.x / 2, c.y - size.y / 2), IM_COL32(90, 50, 20, 255), n.c_str());
        }
}

// Saves the previewed map: its picture under "DnD Toolbox/Maps", the battle map with its walls, doors and data.
// Draws a generated map's picture again (after a change of look, #507, or an edit) and saves it beside its map.
bool redrawGenerated(MapViewState& s, const dnd::GeneratedMap& g) {
    const std::string png =
        dnd::encodePng(dnd::renderGeneratedMap(g, kGeneratedPx), g.width * kGeneratedPx, g.height * kGeneratedPx);
    std::string error;
    if (png.empty() || !dnd::writeFileAtomic(s.map.image, png, &error)) {
        Toast("Couldn't save the map's picture" + (error.empty() ? std::string() : ": " + error), ToastKind::Error);
        return false;
    }
    return true;
}

// Whether the map's walls or doors (where, locked, secret) aren't the generated data's.
bool wallsDiffer(const dnd::GeneratedMap& g, const dnd::BattleMap& m) {
    const auto wallKey = [](const dnd::MapWall& w) {
        return std::array<long long, 4>{std::llround(w.x1 * 1000), std::llround(w.y1 * 1000), std::llround(w.x2 * 1000),
                                        std::llround(w.y2 * 1000)};
    };
    const auto doorKey = [](const dnd::MapDoor& d) {
        return std::array<long long, 6>{std::llround(d.x1 * 1000),
                                        std::llround(d.y1 * 1000),
                                        std::llround(d.x2 * 1000),
                                        std::llround(d.y2 * 1000),
                                        d.locked,
                                        d.secret};
    };
    std::multiset<std::array<long long, 4>> a, b;
    for (const auto& w : g.walls) a.insert(wallKey(w));
    for (const auto& w : m.walls) b.insert(wallKey(w));
    std::multiset<std::array<long long, 6>> c, d;
    for (const auto& x : g.doors) c.insert(doorKey(x));
    for (const auto& x : m.doors) d.insert(doorKey(x));
    return a != b || c != d;
}

// Puts an edited generated map back (#508): its data and picture, its walls, its doors (open ones stay open), and
// its lights (the ones placed by hand stay).
void storeGenerated(MapViewState& s, const dnd::GeneratedMap& before, const dnd::GeneratedMap& g) {
    if (!redrawGenerated(s, g)) return;
    const auto sameLight = [](const dnd::MapLight& a, const dnd::MapLight& b) {
        return std::abs(a.x - b.x) < 1e-6 && std::abs(a.y - b.y) < 1e-6;
    };
    std::vector<dnd::MapLight> lights;
    for (const auto& l : s.map.lights)
        if (std::none_of(before.lights.begin(), before.lights.end(),
                         [&](const dnd::MapLight& o) { return sameLight(l, o); }))
            lights.push_back(l);
    for (const auto& l : g.lights) lights.push_back(l);
    std::vector<dnd::MapDoor> doors = g.doors;
    for (auto& d : doors)
        for (const auto& o : s.map.doors)
            if (o.x1 == d.x1 && o.y1 == d.y1 && o.x2 == d.x2 && o.y2 == d.y2) d.open = o.open;
    s.map.lights = lights;
    s.map.doors = doors;
    s.map.walls = g.walls;
    s.map.generated = dnd::generatedMapJson(g);
    s.selKind = s.selIndex = -1;
    s.syncing = true;
    saveMap(s);
    s.syncing = false;
}

const std::vector<dnd::KeyCandidate>& keyBestiary();
std::pair<int, int> keyParty();
void writeKey(dnd::GeneratedMap& g, int room = 0);

// Adds room `number`'s monsters to the encounter and puts their tokens on free squares in it (#509). With line of
// sight on, players see them only once a token of theirs does.
bool addRoomMonsters(MapViewState& s, dnd::Encounter& e, const dnd::GeneratedMap& g, int number) {
    const dnd::GenRoom& r = g.rooms[static_cast<std::size_t>(number - 1)];
    std::vector<std::pair<int, int>> free;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) {
            if (g.regionAt(x, y) != number) continue;
            if (dnd::generatedCellBlocked(g, x, y)) continue;
            if (std::any_of(s.map.tokens.begin(), s.map.tokens.end(),
                            [&](const dnd::MapToken& t) { return t.col == x && t.row == y; }))
                continue;
            free.emplace_back(x, y);
        }
    // From the middle out.
    std::sort(free.begin(), free.end(), [&](const auto& a, const auto& b) {
        const auto d = [&](const auto& c) { return std::hypot(c.first + 0.5 - r.labelX, c.second + 0.5 - r.labelY); };
        return d(a) < d(b);
    });
    std::size_t next = 0;
    int added = 0;
    for (const auto& [key, count] : r.monsters) {
        const dnd::Monster* m = FindMonster(key);
        if (!m) continue;
        for (int i = 0; i < count; ++i) {
            dnd::Combatant c;
            std::string name = m->name;
            for (int n = 1;; ++n) { // "Goblin 1", "Goblin 2"... after the ones already in
                name = m->name + " " + std::to_string(n);
                if (std::none_of(e.combatants().begin(), e.combatants().end(),
                                 [&](const dnd::Combatant& o) { return o.name == name; }))
                    break;
            }
            c.name = name;
            c.initiativeModifier = m->initiativeBonus;
            c.maxHp = c.hp = m->hitPoints;
            c.armorClass = m->armorClass;
            c.monster = m->key();
            c.xp = m->xp;
            c.conSave = MonsterSaveBonus(*m, 2);
            c.legendaryActions = m->legendaryActions;
            c.legendaryResistances = m->legendaryResistances;
            e.add(c);
            if (next < free.size()) {
                s.map.tokens.push_back({name, free[next].first, free[next].second, "", 0, 0, {}});
                ++next;
            }
            ++added;
        }
    }
    if (!added) {
        Toast("None of this room's monsters are in the bestiary", ToastKind::Info);
        return false;
    }
    e.sortByInitiative();
    Toast("Added " + std::to_string(added) + (added == 1 ? " monster" : " monsters") + " to the encounter, in room " +
              std::to_string(number),
          ToastKind::Success);
    return true;
}

// The room key (#509): a line per room, editable, rerolled one at a time, its monsters one click from the fight.
bool drawRoomKey(MapViewState& s, dnd::Encounter& e) {
    if (s.genParsedVersion != s.version) {
        s.genParsedVersion = s.version;
        s.genParsed = dnd::generatedMapFromJson(s.map.generated);
    }
    if (!s.genParsed) return false;
    dnd::GeneratedMap& g = *s.genParsed;
    ImGui::Separator();
    ImGui::TextUnformatted(ICON_FA_KEY " Room key");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_DICE " All"));
    if (ui::Button(ICON_FA_DICE " All"))
        ui::RequestConfirm(
            "Write every room's key again?",
            "Each room gets a new line and monsters for the party's level. Lines you wrote are replaced.", "Write",
            [ps = &s] {
                MapViewState& st = *ps;
                auto gg = dnd::generatedMapFromJson(st.map.generated);
                if (!gg) return;
                const auto [level, size] = keyParty();
                dnd::generateMapKey(*gg, level, size, keyBestiary(), freshSeed());
                st.map.generated = dnd::generatedMapJson(*gg);
                saveMap(st);
            });
    ui::Tooltip("A new key for every room, for the party's level");
    bool store = false, changed = false;
    const float wide = ImGui::GetContentRegionAvail().x;
    for (std::size_t i = 0; i < g.rooms.size(); ++i) {
        dnd::GenRoom& r = g.rooms[i];
        const int number = static_cast<int>(i) + 1;
        ImGui::PushID(number);
        const std::string title = std::to_string(number) + (r.name.empty() ? "" : ". " + r.name);
        const float x0 = ImGui::GetCursorPosX();
        ui::FitText(title.c_str(), wide - ui::ButtonWidth(ICON_FA_DICE) - ui::ButtonWidth(ICON_FA_USERS " Add") -
                                       ImGui::GetStyle().ItemSpacing.x * 2);
        if (!r.monsters.empty() && !s.prep) { // Add is the Encounter page's (#514)
            ImGui::SameLine(x0 + wide - ui::ButtonWidth(ICON_FA_USERS " Add") - ui::ButtonWidth(ICON_FA_DICE) -
                            ImGui::GetStyle().ItemSpacing.x);
            if (ui::Button(ICON_FA_USERS " Add")) changed |= addRoomMonsters(s, e, g, number);
            std::string who;
            for (const auto& [key, count] : r.monsters)
                who += (who.empty() ? "" : ", ") + std::to_string(count) + " " + key.substr(0, key.find('|'));
            ui::Tooltip(("Add to the encounter and place in the room: " + who).c_str());
        }
        ImGui::SameLine(x0 + wide - ui::ButtonWidth(ICON_FA_DICE));
        if (ui::Button(ICON_FA_DICE)) {
            writeKey(g, number);
            store = true;
        }
        ui::Tooltip("A new line for this room");
        ImGui::SetNextItemWidth(wide);
        const ImVec2 pad = ImGui::GetStyle().FramePadding;
        const float lines =
            std::clamp(std::ceil(ImGui::CalcTextSize(r.key.c_str(), nullptr, false, wide - pad.x * 2 - 4).y /
                                 ImGui::GetTextLineHeight()),
                       2.0f, 6.0f) +
            0.4f;
        ImGui::InputTextMultiline("##key", &r.key, ImVec2(wide, ImGui::GetTextLineHeight() * lines + pad.y * 2),
                                  ImGuiInputTextFlags_WordWrap);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (dnd::trim(r.key).empty()) r.monsters.clear(); // a blank line: nothing in the room
            store = true;
        }
        ImGui::PopID();
    }
    if (store) {
        s.map.generated = dnd::generatedMapJson(g);
        saveMap(s);
    }
    return changed;
}

// The room key's monsters (#509): the bestiary for the rules edition in use.
const std::vector<dnd::KeyCandidate>& keyBestiary() {
    static std::vector<dnd::KeyCandidate> list;
    static std::size_t from = 0;
    const auto& all = MonstersForEdition();
    if (from != all.size() || list.empty()) {
        list.clear();
        for (const dnd::Monster* m : all)
            if (m) list.push_back({m->key(), m->name, m->xp, m->environments});
        from = all.size();
    }
    return list;
}

// The party the key is made for: the campaign's (average level), or 4 at level 3.
std::pair<int, int> keyParty() {
    int total = 0, count = 0;
    if (campaigns().active())
        for (const auto& m : campaigns().party) {
            total += m.level;
            ++count;
        }
    if (!count) return {3, 4};
    return {std::clamp((total + count / 2) / count, 1, 20), count};
}

void writeKey(dnd::GeneratedMap& g, int room) {
    const auto [level, size] = keyParty();
    if (room > 0)
        dnd::generateRoomKey(g, room, level, size, keyBestiary(), freshSeed());
    else
        dnd::generateMapKey(g, level, size, keyBestiary(), g.options.seed);
}

void createGenerated(MapViewState& s) {
    s.genPreview.look = s.genLook == 1 ? "painted" : "ink";
    writeKey(s.genPreview);
    const dnd::GeneratedMap& g = s.genPreview;
    std::string name = dnd::trim(s.newName);
    if (name.empty()) { // "Dungeon 4242", "Mine 58"
        std::string type = g.variant.empty() ? dnd::mapTypeName(g.options.type) : g.variant;
        type = type.substr(0, type.find(" /"));
        type[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(type[0])));
        name = type + " " + std::to_string(g.options.seed);
    }
    name = dnd::safeNoteName(name);
    const std::string base = name;
    for (int n = 2; std::find(s.names.begin(), s.names.end(), name) != s.names.end(); ++n)
        name = base + " " + std::to_string(n);
    const std::string folder = campaigns().campaign->dataDir() + "/Maps";
    std::error_code ec;
    fs::create_directories(fs::u8path(folder), ec);
    const std::string image = folder + "/" + name + ".png";
    const std::string png =
        dnd::encodePng(dnd::renderGeneratedMap(g, kGeneratedPx), g.width * kGeneratedPx, g.height * kGeneratedPx);
    std::string error;
    if (png.empty() || !dnd::writeFileAtomic(image, png, &error)) {
        Toast("Couldn't save the map's picture" + (error.empty() ? std::string() : ": " + error), ToastKind::Error);
        return;
    }
    s.map = {};
    s.map.name = name;
    s.map.image = image;
    s.map.cell = kGeneratedPx;
    s.map.walls = g.walls;
    s.map.doors = g.doors;
    s.map.generated = dnd::generatedMapJson(g);
    s.map.lights = g.lights;
    s.map.sight = true; // players see what their tokens see; underground is dark
    s.map.ambient = dnd::generatedAmbient(g.options.type);
    s.loaded = true;
    s.newName.clear();
    s.tool = Tool::Move;
    s.zoom = 1.0f;
    s.pan = {0, 0};
    s.fitRequest = true;
    saveMap(s);
    ++listRev();
    refreshList(s);
    Toast("Made " + name + ": " + std::to_string(g.rooms.size()) + " rooms, " + std::to_string(g.doors.size()) +
              " doors",
          ToastKind::Success);
}

// A generated map as a TaleSpire slab (#511): copy it, and it's kept in the Slab library.
void drawSlabPopup(MapViewState& s) {
    if (!ImGui::BeginPopup("mapslab")) return;
    const Palette& p = palette();
    const float width = ImGui::GetFontSize() * 26;
    ImGui::Dummy(ImVec2(width, 0));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ui::WrapText(p.textMuted, "This map built from TaleSpire's own floors, walls, doors and furniture. Copy it, then "
                              "press Ctrl+V in TaleSpire.");
    const bool copied = DrawSlabCopy(s.mapSlab);
    if (vaultStore().ready()) {
        bool older = false;
        const bool kept = MapSlabKept(s.mapSlab, &older);
        if (copied && !kept && !older) KeepMapSlab(s.mapSlab, false);
        if (kept) {
            ui::WrapText(p.textMuted, "In your Slab library.");
        } else if (older) {
            ui::WrapText(p.textMuted, "Your Slab library has an earlier version of this map.");
            if (ui::Button(ICON_FA_ROTATE "  Update it"))
                ui::RequestConfirm("Update the slab in your library?",
                                   "\"" + s.mapSlab.name +
                                       "\" gets this version's codes, left-out list and secret doors. "
                                       "Everything else in the note stays as it is.",
                                   "Update", [slab = s.mapSlab] {
                                       if (KeepMapSlab(slab, true)) Toast("Updated " + slab.name, ToastKind::Success);
                                   });
        } else {
            ui::WrapText(p.textMuted, "Copying also keeps it in your Slab library.");
        }
    }
    ImGui::PopTextWrapPos();
    ImGui::EndPopup();
}

// A generated map's look (#507) and its PNG export at twice the size.
void drawGeneratedTools(MapViewState& s) {
    if (s.genParsedVersion != s.version) {
        s.genParsedVersion = s.version;
        s.genParsed = dnd::generatedMapFromJson(s.map.generated);
    }
    if (!s.genParsed) return;
    static const char* const kLooks[] = {"Ink", "Painted"};
    int look = s.genParsed->look == "painted" ? 1 : 0;
    const float width = ImGui::CalcTextSize("Painted").x * 2 + ImGui::GetStyle().FramePadding.x * 6;
    ui::FlowSameLine(width);
    if (ui::SegmentedControl("##maplook", kLooks, 2, &look, width)) {
        dnd::GeneratedMap g = *s.genParsed;
        g.look = look == 1 ? "painted" : "ink";
        if (redrawGenerated(s, g)) {
            s.map.generated = dnd::generatedMapJson(g);
            saveMap(s);
        }
    }
    ui::Tooltip("How the generated map is drawn: ink on parchment (prints well in black and white) or painted color");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_DICE "  Reroll map"));
    if (ui::Button(ICON_FA_DICE "  Reroll map"))
        ui::RequestConfirm("Reroll the whole map?",
                           "A new map of the same type, size and look from a new seed. Its rooms, doors, room keys "
                           "and your wall edits are replaced; tokens stay where they are.",
                           "Reroll", [ps = &s] {
                               MapViewState& st = *ps;
                               auto g = dnd::generatedMapFromJson(st.map.generated);
                               if (!g) return;
                               dnd::GenOptions o = g->options;
                               o.seed = freshSeed();
                               dnd::GeneratedMap fresh = dnd::generateMap(o);
                               fresh.look = g->look;
                               writeKey(fresh);
                               storeGenerated(st, *g, fresh);
                               st.roomSel = 0;
                           });
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_CUBES "  TaleSpire slab..."));
    const bool shown = s.toolRequest == "slab" && !ImGui::IsPopupOpen("mapslab"); // --show maps:<name>:slab
    if (ui::Button(ICON_FA_CUBES "  TaleSpire slab...") || shown) {
        s.mapSlab = dnd::mapSlabEntry(dnd::buildMapSlab(*s.genParsed), s.map.name, s.genParsed->options.type);
        s.mapSlab.source = slabSource(s.map.name);
        ImGui::OpenPopup("mapslab");
    }
    ui::Tooltip("Builds this map in TaleSpire: floors, walls, doors and furniture to paste onto a board");
    drawSlabPopup(s);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_IMAGE "  Export PNG..."));
    ImGui::BeginDisabled(s.pngPicker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FILE_IMAGE "  Export PNG..."))
        s.pngPicker.saveFile("Export " + s.map.name + " as a picture", s.map.name + ".png",
                             std::vector<std::string>{"PNG", "*.png"});
    ImGui::EndDisabled();
    ui::Tooltip("The map in its look at twice the size (140 pixels a square, smaller for very big maps), without room "
                "numbers");
    if (std::string target; s.pngPicker.done(target) && !target.empty()) {
        if (fs::u8path(target).extension().empty()) target += ".png";
        const dnd::GeneratedMap& g = *s.genParsed;
        const int px = std::clamp(6000 / std::max(g.width, g.height), 20, 140);
        const std::string png = dnd::encodePng(dnd::renderGeneratedMap(g, px), g.width * px, g.height * px);
        std::string error;
        if (!png.empty() && dnd::writeFileAtomic(target, png, &error))
            Toast("Exported " + fs::u8path(target).filename().u8string(), ToastKind::Success);
        else
            Toast("Couldn't export the picture" + (error.empty() ? std::string() : ": " + error), ToastKind::Error);
    }
}

// Generate...: a type, a size and a seed, with a preview, then Create.
void drawGenerateDialog(MapViewState& s) {
    if (std::exchange(s.genAsk, false)) {
        ImGui::OpenPopup("Generate a battle map");
        s.gen.seed = s.genSeedRequest ? std::exchange(s.genSeedRequest, 0u) : freshSeed();
    }
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 30, 0), ImGuiCond_Always);
    if (!ImGui::BeginPopupModal("Generate a battle map", nullptr,
                                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const Palette& p = palette();
    ImGui::TextColored(p.textMuted, "Type");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##gentype", dnd::mapTypeName(s.gen.type))) {
        for (int i = 0; i < dnd::kMapTypeCount; ++i) {
            const auto type = static_cast<dnd::MapType>(i);
            if (ui::Selectable(dnd::mapTypeName(type), s.gen.type == type)) s.gen.type = type;
        }
        ImGui::EndCombo();
    }
    ImGui::TextColored(p.textMuted, "Size");
    static const char* const kSizes[] = {"Small", "Medium", "Large", "Custom"};
    if (ui::SegmentedControl("##gensize", kSizes, 4, &s.genSize, -FLT_MIN) && s.genSize < 3) {
        s.gen.width = dnd::kMapSizes[s.genSize].width;
        s.gen.height = dnd::kMapSizes[s.genSize].height;
        s.gen.rooms = dnd::kMapSizes[s.genSize].rooms;
    }
    if (s.genSize == 3) {
        const float field = em * 8;
        ImGui::SetNextItemWidth(field);
        if (ui::InputInt("Width", &s.gen.width))
            s.gen.width = std::clamp(s.gen.width, dnd::kMapMinSide, dnd::kMapMaxSide);
        ui::FlowSameLine(field + ImGui::CalcTextSize("Height").x + em);
        ImGui::SetNextItemWidth(field);
        if (ui::InputInt("Height", &s.gen.height))
            s.gen.height = std::clamp(s.gen.height, dnd::kMapMinSide, dnd::kMapMaxSide);
        ui::FlowSameLine(field + ImGui::CalcTextSize("Rooms").x + em);
        ImGui::SetNextItemWidth(field);
        if (ui::InputInt("Rooms", &s.gen.rooms)) s.gen.rooms = std::clamp(s.gen.rooms, 1, dnd::kMapMaxRooms);
    } else {
        ui::WrapText(p.textMuted, std::to_string(s.gen.width) + " x " + std::to_string(s.gen.height) +
                                      " squares, about " + std::to_string(s.gen.rooms) + " rooms");
    }
    ImGui::TextColored(p.textMuted, "Seed");
    int seed = static_cast<int>(s.gen.seed);
    ImGui::SetNextItemWidth(em * 9);
    if (ui::InputInt("##genseed", &seed)) s.gen.seed = static_cast<std::uint32_t>(std::clamp(seed, 1, 999999));
    ImGui::SameLine();
    if (ui::Button(ICON_FA_DICE "  Reroll")) s.gen.seed = freshSeed();
    ui::Tooltip("A new seed: the same seed, type and size always make the same map");
    ImGui::TextColored(p.textMuted, "Furniture");
    static const char* const kDensity[] = {"Sparse", "Furnished", "Cluttered"};
    ui::SegmentedControl("##gendensity", kDensity, 3, &s.gen.density, -FLT_MIN);
    ui::Tooltip("How much furniture each room gets, by what the room is for (a library's shelves, a barracks' bunks)");
    const std::string key = std::to_string(static_cast<int>(s.gen.type)) + "|" + std::to_string(s.gen.seed) + "|" +
                            std::to_string(s.gen.width) + "x" + std::to_string(s.gen.height) + "|" +
                            std::to_string(s.gen.rooms) + "|" + std::to_string(s.gen.density);
    if (key != s.genKey) {
        s.genKey = key;
        s.genPreview = dnd::generateMap(s.gen);
    }
    ImGui::Spacing();
    drawGeneratedPreview(s.genPreview, ImGui::GetContentRegionAvail().x, em * 18);
    static const char* const kAmbient[] = {"in daylight", "in dim light", "in the dark"};
    const std::string variant =
        s.genPreview.variant.empty() ? std::string() : "A " + s.genPreview.variant + " (by the seed). ";
    ui::WrapText(p.textMuted, variant + std::to_string(s.genPreview.rooms.size()) + " rooms, " +
                                  std::to_string(s.genPreview.doors.size()) +
                                  " doors (red locked, violet secret). Room 1 is the way in. It opens with line of "
                                  "sight on, " +
                                  kAmbient[dnd::generatedAmbient(s.gen.type)] + ".");
    ImGui::TextColored(p.textMuted, "Look");
    static const char* const kLooks[] = {"Ink on parchment", "Painted"};
    ui::SegmentedControl("##genlook", kLooks, 2, &s.genLook, -FLT_MIN);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##genname", "Name (or the type and seed)", &s.newName);
    if (ui::DialogButtons("Create") || std::exchange(s.genCreate, false)) {
        createGenerated(s);
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Print at 1-inch squares (#336): paper, margin and crop marks, how many pages that makes, then a PDF.
void drawPrintPopup(MapViewState& s) {
    const Palette& p = palette();
    if (ImGui::BeginPopup("mapprint")) {
        ImGui::TextUnformatted("Print at 1-inch squares");
        static const char* const kPaper[] = {"Letter", "A4"};
        int paper = s.print.a4 ? 1 : 0;
        if (ui::SegmentedControl("##paper", kPaper, 2, &paper)) s.print.a4 = paper == 1;
        float margin = static_cast<float>(s.print.margin);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        if (ui::InputFloat("Margin (in)", &margin, 0.25f, 0.25f, "%.2f"))
            s.print.margin = std::clamp(static_cast<double>(margin), 0.25, 1.0);
        ImGui::Checkbox("Crop marks", &s.print.cropMarks);
        if (!s.map.generated.empty()) { // a generated map's rooms (#510)
            ImGui::Checkbox("Room numbers", &s.print.roomNumbers);
            ui::Tooltip("On the map: for your copy, or leave them off for the players' table");
            ImGui::Checkbox("Room key", &s.print.roomKey);
            ui::Tooltip("Every room's key line, on pages after the sheet showing how the pages fit");
        }
        const Texture tex = LoadTexture(s.map.image);
        const dnd::MapPrintLayout l = dnd::mapPrintLayout(tex.width, tex.height, s.map, s.print);
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 20);
        if (l.pages() > 0)
            ImGui::TextColored(p.textMuted,
                               "%d page%s (%d across, %d down) of %d x %d squares, plus a sheet showing how "
                               "they fit. The map, its grid and page labels print; tokens and fog don't.",
                               l.pages(), l.pages() == 1 ? "" : "s", l.cols, l.rows, l.tileCols, l.tileRows);
        else
            ImGui::TextColored(p.warning, "The map's picture can't be opened.");
        ImGui::PopTextWrapPos();
        ImGui::BeginDisabled(l.pages() == 0 || s.printPicker.busy() || !FilePicker::available());
        if (ui::Button(ICON_FA_FILE_PDF "  Save PDF...")) {
            s.printPicker.saveFile("Save " + s.map.name + " for printing", s.map.name + ".pdf",
                                   std::vector<std::string>{"PDF", "*.pdf"});
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    if (std::string target; s.printPicker.done(target) && !target.empty()) {
        if (fs::u8path(target).extension().empty()) target += ".pdf";
        int w = 0, h = 0;
        std::string rgba, error;
        dnd::MapPrintOptions options = s.print;
        options.rooms.clear();
        if (auto g = dnd::generatedMapFromJson(s.map.generated))
            for (std::size_t i = 0; i < g->rooms.size(); ++i)
                options.rooms.push_back(
                    {g->rooms[i].labelX, g->rooms[i].labelY, std::to_string(i + 1), g->rooms[i].name, g->rooms[i].key});
        if (options.rooms.empty()) options.roomNumbers = options.roomKey = false;
        const std::string pdf =
            LoadImagePixels(s.map.image, w, h, rgba) ? dnd::battleMapPdf(s.map, w, h, rgba, options) : std::string();
        if (pdf.empty())
            Toast("Couldn't make the PDF: the map's picture can't be read", ToastKind::Error);
        else if (dnd::writeFileAtomic(target, pdf, &error))
            Toast("Saved " + fs::u8path(target).filename().u8string() + ": print it at 100%", ToastKind::Success);
        else
            Toast("Couldn't save the PDF: " + error, ToastKind::Error);
    }
}

// The light kinds a token can carry (#503), in feet; "Light" is the cantrip.
struct CarriedLight {
    const char* name;
    int bright, dim;
};
const CarriedLight kCarried[] = {{"Torch", 20, 20}, {"Lantern", 30, 30}, {"Candle", 5, 5}, {"Light (cantrip)", 20, 20}};

// The best light in a character's inventory: a lantern, then a torch, then a candle.
const CarriedLight* lightFromInventory(const dnd::Character& c) {
    for (const auto& kind : {kCarried[1], kCarried[0], kCarried[2]})
        for (const auto& item : c.items)
            if (item.quantity > 0 && dnd::containsIgnoreCase(item.name, kind.name))
                for (const auto& k : kCarried)
                    if (std::string(k.name) == kind.name) return &k;
    return nullptr;
}

// How far a combatant sees in the dark: a player's senses from their sheet, a monster's from the bestiary.
int combatantDarkvision(const dnd::Combatant& c) {
    if (c.isPlayer) {
        int best = 0;
        if (const dnd::Character* ch = FindCampaignCharacter(c.name))
            for (const auto& sense : ch->senses) best = std::max(best, dnd::darkvisionFeet(sense));
        return best;
    }
    const dnd::Monster* m = c.monster.empty() ? FindMonsterByName(c.name) : FindMonster(c.monster);
    return m ? dnd::darkvisionFeet(m->senses) : 0;
}

// What `who` sees (a token's name, or "#players" for all the party's), worked out again only when something changed.
const dnd::SightGrid& sightFor(MapViewState& s, const dnd::Encounter& e, int width, int height,
                               const std::string& who) {
    std::string key = std::to_string(s.version) + "|" + std::to_string(width) + "x" + std::to_string(height) + "|" +
                      std::to_string(s.map.ambient);
    for (const auto& c : e.combatants()) key += "|" + c.name + (c.isPlayer ? "*" : "");
    MapViewState::CachedSight& cached = s.sights[who];
    if (key == cached.key) return cached.grid;
    cached.key = key;
    std::vector<dnd::SightViewer> viewers;
    std::vector<dnd::SightLight> carried;
    for (const auto& t : s.map.tokens) {
        const auto it = std::find_if(e.combatants().begin(), e.combatants().end(),
                                     [&](const dnd::Combatant& k) { return k.name == t.name; });
        if (it == e.combatants().end()) continue;
        if (!t.light.empty()) carried.push_back({t.col + 0.5, t.row + 0.5, t.lightBright, t.lightDim});
        if (t.name == who || (who == "#players" && (it->isPlayer || !it->companionOf.empty())))
            viewers.push_back({t.col + 0.5, t.row + 0.5, combatantDarkvision(*it)});
    }
    const auto [c0, r0] = s.map.cellAt(0, 0);
    const auto [c1, r1] = s.map.cellAt(width - 1, height - 1);
    cached.grid = dnd::computeSight(s.map, c0, r0, c1, r1, viewers, carried);
    return cached.grid;
}

// The Sight popup (#503): line of sight on or off, the ambient light, and who the DM sees as.
void drawSightPopup(MapViewState& s, const dnd::Encounter& e) {
    if (!ImGui::BeginPopup("mapsight")) return;
    bool changed = ImGui::Checkbox("Line of sight", &s.map.sight);
    ui::Tooltip("Players see only what their tokens can see, through walls and doors, in the light");
    ImGui::TextColored(palette().textMuted, "Light");
    static const char* const kAmbient[] = {"Daylight", "Dim", "Dark"};
    changed |= ui::SegmentedControl("##ambient", kAmbient, 3, &s.map.ambient);
    ImGui::Checkbox("Shade the light for me", &s.shadeLight);
    ui::Tooltip("Darkens what's dim or dark on your map; players never see your map");
    ImGui::TextColored(palette().textMuted, "See as");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    const char* shown = s.seeAs.empty()         ? "Nobody (all of it)"
                        : s.seeAs == "#players" ? "All players"
                                                : s.seeAs.c_str();
    if (ImGui::BeginCombo("##seeas", shown)) {
        if (ui::Selectable("Nobody (all of it)", s.seeAs.empty())) s.seeAs.clear();
        if (ui::Selectable("All players", s.seeAs == "#players")) s.seeAs = "#players";
        for (const auto& t : s.map.tokens)
            if (std::any_of(e.combatants().begin(), e.combatants().end(),
                            [&](const dnd::Combatant& k) { return k.name == t.name; }) &&
                ui::Selectable(t.name.c_str(), s.seeAs == t.name))
                s.seeAs = t.name;
        ImGui::EndCombo();
    }
    ui::Tooltip("Shows the map as that token sees it: black where it can't see, grey where only darkvision does");
    ImGui::EndPopup();
    if (changed) saveMap(s);
}

// A click with the Walls tool at `grid` (in squares; `snapped` to the grid): the next wall of the line, a door's end,
// a light, or picking what's under it. True when the map changed.
bool wallsClick(MapViewState& s, std::pair<double, double> grid, std::pair<double, double> snapped) {
    if (s.wallMode == kRoom || s.wallMode == kFurniture) return false; // handled with the drag (#508, #520)
    if (s.wallMode == kSelect) {
        const double tolerance = std::max(0.15, 8.0 / (s.map.cell * s.zoom));
        s.selKind = s.selIndex = -1;
        if (const int i = dnd::lightAt(s.map, grid.first, grid.second, tolerance * 2); i >= 0) {
            s.selKind = 2;
            s.selIndex = i;
        } else if (const int d = dnd::doorAt(s.map, grid.first, grid.second, tolerance); d >= 0) {
            s.selKind = 1;
            s.selIndex = d;
        } else if (const int w = dnd::wallAt(s.map, grid.first, grid.second, tolerance); w >= 0) {
            s.selKind = 0;
            s.selIndex = w;
        }
        return false;
    }
    if (s.wallMode == kLight) {
        pushUndo(s);
        const dnd::MapLightKind& k = dnd::kMapLightKinds[s.lightKind];
        s.map.lights.push_back({snapped.first, snapped.second, k.name, k.bright, k.dim, true});
        return true;
    }
    if (!s.chaining) {
        s.chaining = true;
        s.chainFrom = snapped;
        return false;
    }
    if (snapped == s.chainFrom) return false;
    pushUndo(s);
    const auto [x1, y1] = s.chainFrom;
    const auto [x2, y2] = snapped;
    if (s.wallMode == kDoor) {
        dnd::cutWallsUnder(s.map, x1, y1, x2, y2);
        s.map.doors.push_back({x1, y1, x2, y2, false, false, false});
        s.chaining = false; // one door at a time
    } else {
        s.map.walls.push_back({x1, y1, x2, y2});
        s.chainFrom = snapped; // the line goes on
    }
    return true;
}

// The Maps page's library actions (#513): a new map from a picture or a Universal VTT file, generated, or from Ink
// and Torch.
void drawNewMapTools(MapViewState& s) {
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 12));
    ImGui::InputTextWithHint("##newmap", "New map name", &s.newName);
    ImGui::BeginDisabled(s.picker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_IMAGE "  From a file...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.picker.openFile("Choose a battle map image or Universal VTT file", start,
                          std::vector<std::string>{
                              "Maps", "*.png *.jpg *.jpeg *.gif *.bmp *.webp *.dd2vtt *.uvtt *.df2vtt", "Images",
                              "*.png *.jpg *.jpeg *.gif *.bmp *.webp", "Universal VTT", "*.dd2vtt *.uvtt *.df2vtt"});
    }
    ImGui::EndDisabled();
    ui::Tooltip("Any image (a grid map or a picture you lay a grid over), or a Universal VTT file (.dd2vtt from "
                "Dungeondraft or Ink and Torch, .uvtt), which brings its grid, walls, doors and lights along. Without "
                "a name, the map takes the file's.");
    if (std::string file; s.picker.done(file) && !file.empty()) newMapFromFile(s, file);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_WAND_MAGIC_SPARKLES "  Generate..."));
    if (ui::Button(ICON_FA_WAND_MAGIC_SPARKLES "  Generate...")) s.genAsk = true;
    ui::Tooltip("A new map from a seed: a dungeon, cave, tavern, forest, temple, castle, sewer or mine, ship or camp, "
                "with walls, doors, lights and numbered rooms");
    drawGenerateDialog(s);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Ink and Torch"));
    if (ui::Button(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  Ink and Torch")) OpenExternal("https://inkandtorch.com");
    ui::Tooltip("Opens inkandtorch.com, a free battle map generator. Download a map there as .dd2vtt, then bring it in "
                "with From a file...: its walls, doors and lights come too.");
}

void drawRenamePopup(MapViewState& s);
void sendToEncounter(const std::string& name);
void drawExportTools(MapViewState& s);

// Renames the open map (#513): its saved file, and the other page's copy if it has it open.
void drawRenamePopup(MapViewState& s) {
    if (!ImGui::BeginPopup("maprename")) return;
    ImGui::TextUnformatted("Rename the map");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    const bool enter = ImGui::InputText("##rename", &s.renameTo, ImGuiInputTextFlags_EnterReturnsTrue);
    const std::string to = dnd::safeNoteName(dnd::trim(s.renameTo));
    const bool taken = to != s.map.name && std::find(s.names.begin(), s.names.end(), to) != s.names.end();
    if (taken) ImGui::TextColored(palette().warning, "There's already a map called %s", to.c_str());
    ImGui::BeginDisabled(to.empty() || taken || to == s.map.name);
    if (ui::PrimaryButton("Rename") || (enter && !to.empty() && !taken && to != s.map.name)) {
        const std::string from = s.map.name;
        std::error_code ec;
        fs::rename(fs::u8path(mapsDir() + "/" + from + ".json"), fs::u8path(mapsDir() + "/" + to + ".json"), ec);
        if (ec) {
            Toast("Couldn't rename the map: " + ec.message(), ToastKind::Error);
        } else {
            for (MapViewState* o : {&state(), &prepState()})
                if (o->loaded && o->map.name == from) {
                    o->map.name = to;
                    o->rev = mapRevs()[to];
                }
            ++listRev();
            refreshList(s);
            const std::string folder = campaigns().campaign->folder(); // buildings on city maps link to it (#264)
            FollowBattleMapRename(dnd::battleMapFile(folder, from), dnd::battleMapFile(folder, to));
            RenameMapSlab(slabSource(from), slabSource(to));
            Toast("Renamed " + from + " to " + to, ToastKind::Success);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void sendToEncounter(const std::string& name) {
    state().openRequest = name;
    state().toolRequest.clear();
    RequestPage("encounter");
    RequestEncounterMapView();
}

// The Maps page's actions on the open map (#513): send it to the encounter, rename, print and export, delete.
void drawExportTools(MapViewState& s) {
    if (ui::PrimaryButton(ICON_FA_KHANDA "  Send to encounter")) sendToEncounter(s.map.name);
    ui::Tooltip("Opens this map on the Encounter page's battle map, for the fight");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_PEN "  Rename..."));
    if (ui::Button(ICON_FA_PEN "  Rename...")) {
        s.renameTo = s.map.name;
        ImGui::OpenPopup("maprename");
    }
    drawRenamePopup(s);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_PRINT "  Print..."));
    if (ui::Button(ICON_FA_PRINT "  Print...")) ImGui::OpenPopup("mapprint");
    ui::Tooltip("A PDF of the map at 1-inch squares, tiled across pages to cut out and tape together");
    drawPrintPopup(s);
    if (!s.map.generated.empty()) drawGeneratedTools(s);
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_FILE_EXPORT "  Export .dd2vtt..."));
    ImGui::BeginDisabled(s.exportPicker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_FILE_EXPORT "  Export .dd2vtt..."))
        s.exportPicker.saveFile("Export " + s.map.name + " as Universal VTT", s.map.name + ".dd2vtt",
                                std::vector<std::string>{"Universal VTT", "*.dd2vtt"});
    ImGui::EndDisabled();
    ui::Tooltip("The map with its grid, walls, doors and lit lights as a Universal VTT file, for Foundry, Roll20 and "
                "other VTTs (secret doors go out as plain doors)");
    if (std::string target; s.exportPicker.done(target) && !target.empty()) {
        if (fs::u8path(target).extension().empty()) target += ".dd2vtt";
        const Texture tex = LoadTexture(s.map.image);
        const auto bytes = dnd::readFile(s.map.image);
        std::string error;
        if (!bytes || !tex.valid())
            Toast("Couldn't export: the map's picture can't be read", ToastKind::Error);
        else if (dnd::writeFileAtomic(target, dnd::universalVttJson(s.map, tex.width, tex.height, *bytes), &error))
            Toast("Exported " + fs::u8path(target).filename().u8string(), ToastKind::Success);
        else
            Toast("Couldn't export the map: " + error, ToastKind::Error);
    }
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_TRASH "  Delete").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_TRASH "  Delete")) {
        const std::string name = s.map.name, image = s.map.image;
        ui::RequestConfirm(
            "Delete " + name + "?",
            "The saved map (its grid, walls, tokens and fog) is deleted, with the picture the app copied for "
            "it under DnD Toolbox/Maps. A picture you picked from elsewhere stays where it is.",
            "Delete", [name, image, ps = &s] { deleteMap(*ps, name, image); });
    }
    ui::Tooltip("Delete the saved map");
}

// A free token's "#rrggbb" color as ImGui's, and back.
ImVec4 hexToColor(const std::string& hex) {
    std::uint32_t c = 0xc0392b;
    dnd::parseHexColor(hex, c);
    return {((c >> 16) & 0xff) / 255.0f, ((c >> 8) & 0xff) / 255.0f, (c & 0xff) / 255.0f, 1.0f};
}
std::string colorToHex(const ImVec4& c) {
    const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    return dnd::hexColor(byte(c.x) << 16 | byte(c.y) << 8 | byte(c.z));
}

// Free tokens (#515): the Add/Edit popup, and a token's right-click menu.
const char* const kTokenSizes[] = {"Medium (1 square)", "Large (2 x 2)", "Huge (3 x 3)", "Gargantuan (4 x 4)"};

void openTokenPopup(MapViewState& s, const dnd::MapToken* editing) {
    s.tokenEditing = editing ? editing->name : "";
    s.tokenName = editing ? editing->name : "";
    s.tokenDraft = editing && editing->free ? *editing->free : dnd::MapToken::Free{};
    s.tokenAsk = true;
}

// A name no other token or combatant has: "Statue", "Statue 2"...
std::string freeTokenName(const MapViewState& s, const std::string& wanted) {
    std::string base = wanted.empty() ? std::string("Token") : wanted;
    const auto taken = [&](const std::string& n) {
        if (n == s.tokenEditing) return false;
        if (std::any_of(s.map.tokens.begin(), s.map.tokens.end(), [&](const dnd::MapToken& t) { return t.name == n; }))
            return true;
        const auto& all = CurrentEncounter().combatants();
        return std::any_of(all.begin(), all.end(), [&](const dnd::Combatant& c) { return c.name == n; });
    };
    if (!taken(base)) return base;
    for (int i = 2;; ++i)
        if (!taken(base + " " + std::to_string(i))) return base + " " + std::to_string(i);
}

bool drawTokenPopup(MapViewState& s) {
    bool changed = false;
    if (std::exchange(s.tokenAsk, false)) ImGui::OpenPopup("freetoken");
    if (std::string file; s.tokenPicker.done(file) && !file.empty()) s.tokenDraft.picture = file;
    if (!ImGui::BeginPopup("freetoken")) return false;
    ImGui::TextUnformatted(s.tokenEditing.empty() ? "Add a token" : "Edit the token");
    ui::WrapText(palette().textMuted, "Not in initiative: an NPC, a statue, a marker.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##tokenname", "Name", &s.tokenName);
    ImVec4 col = hexToColor(s.tokenDraft.color);
    if (ImGui::ColorEdit3("Color", &col.x, ImGuiColorEditFlags_NoInputs)) s.tokenDraft.color = colorToHex(col);
    int size = s.tokenDraft.size - 1;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::Combo("Size", &size, kTokenSizes, 4)) s.tokenDraft.size = size + 1;
    ImGui::Checkbox("Hidden from players", &s.tokenDraft.hidden);
    ui::Tooltip("Only you see it until you show it");
    ImGui::BeginDisabled(s.tokenPicker.busy() || !FilePicker::available());
    if (ui::Button(ICON_FA_IMAGE "  Picture...")) {
        const std::string start = vaultStore().ready() ? vaultStore().index().root() : std::string();
        s.tokenPicker.openFile("Choose the token's picture", start,
                               std::vector<std::string>{"Images", "*.png *.jpg *.jpeg *.gif *.bmp *.webp"});
    }
    ImGui::EndDisabled();
    ui::Tooltip(
        "An image drawn in the token's circle for you and on the Player View (the players' pages show its color)");
    if (!s.tokenDraft.picture.empty()) {
        ImGui::SameLine();
        if (ui::Button("No picture")) s.tokenDraft.picture.clear();
        ui::FitText(fs::u8path(s.tokenDraft.picture).filename().u8string().c_str(), ImGui::GetFontSize() * 14);
    }
    const std::string name = freeTokenName(s, dnd::trim(s.tokenName));
    if (ui::PrimaryButton(s.tokenEditing.empty() ? "Place on the map" : "Save")) {
        if (s.tokenEditing.empty()) { // then a click on the map puts it there
            s.tokenName = name;
            s.placingFree = s.tokenDraft;
            s.placing.clear();
        } else if (dnd::MapToken* t = s.map.token(s.tokenEditing)) {
            t->name = name;
            t->free = s.tokenDraft;
            changed = true;
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return changed;
}

bool drawFreeTokenMenu(MapViewState& s) {
    bool changed = false;
    if (!ImGui::BeginPopup("freetokenmenu")) return false;
    dnd::MapToken* t = s.map.token(s.tokenMenu);
    if (!t || !t->free) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return false;
    }
    ImGui::TextUnformatted(t->name.c_str());
    if (ImGui::MenuItem(ICON_FA_PEN "  Edit...")) openTokenPopup(s, t);
    if (ImGui::MenuItem(t->free->hidden ? ICON_FA_EYE "  Show to players" : ICON_FA_EYE_SLASH "  Hide from players")) {
        t->free->hidden = !t->free->hidden;
        changed = true;
    }
    if (ImGui::MenuItem(ICON_FA_TRASH "  Delete")) {
        const std::string gone = t->name;
        auto& all = s.map.tokens;
        all.erase(std::remove_if(all.begin(), all.end(), [&](const dnd::MapToken& m) { return m.name == gone; }),
                  all.end());
        changed = true;
    }
    ImGui::EndPopup();
    return changed;
}

// The picked tool's options under the toolbar: fog, walls, grid alignment.
void drawToolOptions(MapViewState& s) {
    if (s.tool == Tool::Fog) {
        if (ImGui::Checkbox("Fog of war", &s.map.fog)) saveMap(s);
        ui::Tooltip("Players see only the revealed squares; you see the fog dimmed");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::SliderInt("##brush", &s.brush, 0, 6, s.brush ? "brush %d" : "1 square");
        ImGui::SameLine();
        if (ui::Button("Hide all")) {
            s.map.fog = true;
            s.map.revealed.clear();
            saveMap(s);
        }
        ImGui::SameLine();
        if (ui::Button("Reveal all")) {
            s.map.fog = false;
            saveMap(s);
        }
        ImGui::TextColored(palette().textMuted, "Paint to reveal; hold Shift to hide again.");
    }
    if (s.tool == Tool::Walls) drawWallsToolbar(s);
    if (s.tool == Tool::Align) {
        float cell = static_cast<float>(s.map.cell), ox = static_cast<float>(s.map.offsetX),
              oy = static_cast<float>(s.map.offsetY);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
        bool changed = ImGui::DragFloat("cell px", &cell, 0.2f, 4.0f, 2000.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        changed |= ImGui::DragFloat("x", &ox, 0.2f, -2000.0f, 2000.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        changed |= ImGui::DragFloat("y", &oy, 0.2f, -2000.0f, 2000.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        ui::InputInt("squares", &s.alignCells);
        s.alignCells = std::clamp(s.alignCells, 1, 50);
        if (changed) {
            s.map.cell = cell;
            s.map.offsetX = std::fmod(ox, cell);
            s.map.offsetY = std::fmod(oy, cell);
            saveMap(s);
        }
        ImGui::TextColored(palette().textMuted,
                           "Drag on the map from one grid corner across %d squares to fit the size; the start "
                           "corner sets the offset. Fine-tune with the numbers.",
                           s.alignCells);
    }
}

void drawToolbar(MapViewState& s) {
    if (s.prep) { // the Maps page (#513): the open map's actions and editing tools (#514); the list is beside it
        if (!s.loaded) return;
        drawExportTools(s);
        static const char* const kPrepTools[] = {ICON_FA_HAND " Look", ICON_FA_RULER " Measure",
                                                 ICON_FA_BORDER_ALL " Grid", ICON_FA_DUNGEON " Walls"};
        static const Tool kPrepTool[] = {Tool::Move, Tool::Measure, Tool::Align, Tool::Walls};
        if (s.tool == Tool::Fog) s.tool = Tool::Move;
        int pick =
            static_cast<int>(std::find(std::begin(kPrepTool), std::end(kPrepTool), s.tool) - std::begin(kPrepTool));
        if (ui::SegmentedControl("##preptool", kPrepTools, 4, &pick)) {
            s.tool = kPrepTool[pick];
            s.chaining = false;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        ImGui::SliderFloat("##zoom", &s.zoom, 0.2f, 4.0f, "zoom %.1fx");
        ui::FlowSameLine(ui::ButtonWidth(ICON_FA_CIRCLE_PLUS "  Add token..."));
        if (ui::Button(ICON_FA_CIRCLE_PLUS "  Add token...")) openTokenPopup(s, nullptr);
        ui::Tooltip("A token that isn't in initiative (an NPC, a statue, a marker), placed ahead: it's there when a "
                    "fight uses this map");
        if (drawTokenPopup(s)) saveMap(s);
        drawToolOptions(s);
        return;
    }
    // Map picker, and the map on the Maps page (#513).
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    if (ImGui::BeginCombo("##maps", s.loaded ? s.map.name.c_str() : "Choose a map")) {
        for (const auto& n : s.names)
            if (ui::Selectable(n.c_str(), s.loaded && n == s.map.name)) openMap(s, n);
        if (s.names.empty()) ImGui::TextDisabled("No maps yet: make one on the Maps page");
        ImGui::EndCombo();
    }
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_MAP "  Open in Maps"));
    if (ui::Button(ICON_FA_MAP "  Open in Maps")) {
        if (s.loaded) prepState().openRequest = s.map.name;
        RequestPage("maps");
    }
    ui::Tooltip("The Maps page: new maps, generating, the room layout, exports and deleting");
    if (!s.loaded) return;
    // Tools.
    static const char* const kTools[] = {ICON_FA_HAND " Move", ICON_FA_RULER " Measure", ICON_FA_BORDER_ALL " Grid",
                                         ICON_FA_CLOUD " Fog", ICON_FA_DUNGEON " Walls"};
    int tool = static_cast<int>(s.tool);
    if (ui::SegmentedControl("##maptool", kTools, 5, &tool)) {
        s.tool = static_cast<Tool>(tool);
        s.chaining = false;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    ImGui::SliderFloat("##zoom", &s.zoom, 0.2f, 4.0f, "zoom %.1fx");
    ImGui::SameLine();
    if (ImGui::Checkbox("5/10/5 diagonals", &s.map.alternateDiagonals)) saveMap(s);
    ui::Tooltip("The optional rule: every second diagonal counts 10 ft (otherwise each is 5 ft)");
    ui::FlowSameLine(ImGui::GetFrameHeight() + ImGui::CalcTextSize("Show to players").x +
                     ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Checkbox("Show to players", &BattleMapShown()) && BattleMapShown()) PlayerViewOpen() = true;
    ui::Tooltip("The map on the Player View and the players' Table tab, with solid fog; players can drag their "
                "own token");
    ui::FlowSameLine(ui::ButtonWidth(ICON_FA_EYE "  Sight..."));
    if (ui::Button(ICON_FA_EYE "  Sight...")) ImGui::OpenPopup("mapsight");
    ui::Tooltip(s.map.sight ? "Line of sight is on: the light, and seeing as a token" : "Line of sight and light");
    drawSightPopup(s, CurrentEncounter());
    ui::FlowSameLine(ImGui::CalcTextSize(ICON_FA_XMARK "  Close").x + ImGui::GetStyle().FramePadding.x * 2);
    if (ui::Button(ICON_FA_XMARK "  Close")) {
        closeMap(s);
        return;
    }
    ui::Tooltip("Put the map away; it stays in the list");
    drawToolOptions(s);
}

} // namespace

void RequestBattleMapOpen(const std::string& name, const std::string& tool) {
    // "generate[:<seed>]" opens the generator (#505) instead, with that seed for screenshots.
    if (name == "generate") { // on the Maps page (#513)
        RequestMapsOpen(name, tool);
        return;
    }
    state().openRequest = name;
    state().toolRequest = tool;
}

namespace {
// The tab the Maps page should show next: 0 battle maps, 1 world maps, -1 as it is.
int& mapsTabRequest() {
    static int tab = -1;
    return tab;
}
} // namespace

void ShowWorldMapsTab() { mapsTabRequest() = 1; }

void RequestMapsOpen(const std::string& name, const std::string& tool) {
    MapViewState& s = prepState();
    RequestPage("maps");
    mapsTabRequest() = 0;
    if (name == "generate") {
        s.genAsk = true;
        s.genSeedRequest = tool.empty() ? 0u : static_cast<std::uint32_t>(std::atoi(tool.c_str()));
        s.genCreate = tool.find("+create") != std::string::npos; // and press Create
        return;
    }
    s.openRequest = name;
    s.toolRequest = tool;
}

const dnd::BattleMap* OpenBattleMap(int* width, int* height) {
    MapViewState& s = state();
    const bool open = s.loaded && campaigns().active() && s.folder == campaigns().campaign->folder();
    if (width || height) {
        const Texture tex = open ? LoadTexture(s.map.image) : Texture{};
        if (width) *width = tex.valid() ? tex.width : 0;
        if (height) *height = tex.valid() ? tex.height : 0;
    }
    return open ? &s.map : nullptr;
}

const std::string kParty = "#players"; // every party token's sight

bool MoveBattleMapToken(const std::string& name, int col, int row) {
    int width = 0, height = 0;
    if (!OpenBattleMap(&width, &height) || width <= 0) return false;
    MapViewState& s = state();
    dnd::MapToken* t = s.map.token(name);
    const auto [c0, r0] = s.map.cellAt(0, 0);
    const auto [c1, r1] = s.map.cellAt(width - 1, height - 1);
    const bool seen = s.map.sight && sightFor(s, CurrentEncounter(), width, height, kParty).seenAt(col, row);
    if (!t || col < c0 || col > c1 || row < r0 || row > r1 || !(seen || s.map.known(col, row))) return false;
    if (t->col == col && t->row == row) return true;
    // Not onto furniture that blocks movement (#519).
    if (!s.map.generated.empty()) {
        if (s.genParsedVersion != s.version) {
            s.genParsedVersion = s.version;
            s.genParsed = dnd::generatedMapFromJson(s.map.generated);
        }
        if (s.genParsed && dnd::generatedCellBlocked(*s.genParsed, col, row)) return false;
    }
    t->col = col;
    t->row = row;
    saveMap(s);
    return true;
}

nlohmann::json BattleMapSymbioteReference() {
    MapViewState& s = state();
    static std::string sentFor; // the picture handed over: map name and version
    if (!s.loaded || s.map.generated.empty()) {
        if (!sentFor.empty()) SetSymbioteMapPicture("");
        sentFor.clear();
        return nullptr;
    }
    const auto g = dnd::generatedMapFromJson(s.map.generated);
    if (!g) return nullptr;
    const std::string stamp = s.map.name + "#" + std::to_string(s.version);
    if (stamp != sentFor) {
        SetSymbioteMapPicture(dnd::readFile(s.map.image).value_or(""));
        sentFor = stamp;
    }
    nlohmann::json rooms = nlohmann::json::array();
    for (std::size_t i = 0; i < g->rooms.size(); ++i) {
        const auto& r = g->rooms[i];
        rooms.push_back({{"n", i + 1},
                         {"name", r.name},
                         {"key", r.key},
                         {"x", r.labelX / std::max(1, g->width)},
                         {"y", r.labelY / std::max(1, g->height)}});
    }
    return {{"name", s.map.name}, {"v", stamp}, {"w", g->width}, {"h", g->height}, {"rooms", rooms}};
}

const dnd::SightGrid* BattleMapPartySight() {
    int width = 0, height = 0;
    if (!OpenBattleMap(&width, &height) || width <= 0) return nullptr;
    MapViewState& s = state();
    if (!s.map.sight) return nullptr;
    const dnd::SightGrid& g = sightFor(s, CurrentEncounter(), width, height, kParty);
    if (dnd::addExplored(s.map, g)) saveMap(s); // what the party sees stays on their maps
    return &sightFor(s, CurrentEncounter(), width, height, kParty);
}

std::string BattleMapPlayerSightJson(const std::string& name) {
    int width = 0, height = 0;
    if (!BattleMapShown() || !OpenBattleMap(&width, &height) || width <= 0) return "";
    MapViewState& s = state();
    if (!s.map.sight || !s.map.token(name)) return "";
    return dnd::playerMapSightJson(s.map, CurrentEncounter(), sightFor(s, CurrentEncounter(), width, height, name));
}

std::string ToggleBattleMapDoor(const std::string& name, double x, double y) {
    if (!BattleMapShown() || !OpenBattleMap()) return "the battle map isn't shown";
    MapViewState& s = state();
    const dnd::MapToken* t = s.map.token(name);
    if (!t) return "your token isn't on the map";
    for (auto& d : s.map.doors) {
        if (std::abs((d.x1 + d.x2) / 2 - x) > 0.01 || std::abs((d.y1 + d.y2) / 2 - y) > 0.01 || d.secret) continue;
        if (dnd::distanceToSegment(t->col + 0.5, t->row + 0.5, d.x1, d.y1, d.x2, d.y2) > 1.01)
            return "that door is too far from your token";
        if (d.locked) return "that door is locked";
        d.open = !d.open;
        saveMap(s);
        return "";
    }
    return "there's no door there";
}

namespace {
void drawMapList(MapViewState& s);

// The map view both pages draw (#513): the Encounter page's plays the map with the encounter's tokens; the Maps
// page's (s.prep) prepares it, with the list of maps beside it.
void drawMapView(MapViewState& s, dnd::Encounter& e) {
    const Palette& p = palette();
    if (!campaigns().active()) {
        ui::EmptyState(ICON_FA_MAP, "Open a campaign to keep battle maps with it.");
        return;
    }
    if (s.folder != campaigns().campaign->folder()) {
        s.folder = campaigns().campaign->folder();
        s.loaded = false;
        refreshList(s);
    }
    syncMap(s);
    if (!s.openRequest.empty()) {
        openMap(s, std::exchange(s.openRequest, std::string()));
        // "move@#players": the tool, then who the DM sees as (#503).
        if (const auto at = s.toolRequest.find('@'); at != std::string::npos) {
            s.seeAs = s.toolRequest.substr(at + 1);
            s.toolRequest.resize(at);
        }
        static const char* const kToolNames[] = {"move", "measure", "grid", "fog", "walls"};
        for (int i = 0; i < 5; ++i)
            if (s.toolRequest == kToolNames[i]) s.tool = static_cast<Tool>(i);
        if (s.toolRequest == "rooms") { // the Walls tool's Rooms mode (#508), with room 1 picked
            s.tool = Tool::Walls;
            s.wallMode = kRoom;
            s.roomSel = 1;
        }
        if (s.toolRequest == "furniture") { // Furniture mode (#520), with the first piece picked
            s.tool = Tool::Walls;
            s.wallMode = kFurniture;
            s.propSel = s.map.generated.empty() ? -1 : 0;
        }
    }
    drawToolbar(s);
    const float height = std::max(ImGui::GetFontSize() * 20, ImGui::GetContentRegionAvail().y);
    if (s.prep) { // the Maps page: its list of maps first
        ImGui::BeginChild("##maplist", ImVec2(ImGui::GetFontSize() * 15, height), ImGuiChildFlags_Borders);
        drawMapList(s);
        ImGui::EndChild();
        ImGui::SameLine();
    }
    if (!s.loaded) {
        ImGui::BeginChild("##empty", ImVec2(0, height));
        ui::EmptyState(ICON_FA_MAP, s.prep
                                        ? "Pick a map from the list, or make a new one: from a picture or a Universal "
                                          "VTT file (.dd2vtt, .uvtt), or generated."
                                        : "Choose a saved map, or make one on the Maps page.");
        ImGui::EndChild();
        return;
    }
    const Texture tex = LoadTexture(s.map.image);
    if (!tex.valid()) {
        ImGui::TextColored(p.warning, "Can't open the image %s", s.map.image.c_str());
        return;
    }

    // Side list: the combatants, placed or not.
    bool changed = false;
    if (!s.prep) {
        const float side = ImGui::GetFontSize() * (s.genParsed && !s.map.generated.empty() ? 17 : 11);
        ImGui::BeginChild("##tokens", ImVec2(side, height), ImGuiChildFlags_Borders);
        ImGui::PushStyleColor(ImGuiCol_Text, p.textMuted);
        ImGui::TextWrapped("Click a name, then a square. Right-click a placed one to take it off.");
        ImGui::PopStyleColor();
        for (const auto& c : e.combatants()) {
            if (c.isLair) continue;
            ImGui::PushID(c.id);
            const bool placed = s.map.token(c.name) != nullptr;
            ImGui::PushStyleColor(ImGuiCol_Text, c.isPlayer ? p.accent : placed ? p.text : p.textMuted);
            if (ui::Selectable((std::string(placed ? ICON_FA_LOCATION_DOT " " : "   ") + c.name).c_str(),
                               s.placing == c.name))
                s.placing = s.placing == c.name ? "" : c.name;
            ImGui::PopStyleColor();
            if (placed && ImGui::BeginPopupContextItem()) {
                dnd::MapToken* token = s.map.token(c.name);
                if (ImGui::BeginMenu(ICON_FA_FIRE "  Carries a light")) { // #503
                    if (ImGui::MenuItem("None", nullptr, token->light.empty())) {
                        token->light.clear();
                        token->lightBright = token->lightDim = 0;
                        changed = true;
                    }
                    const dnd::Character* ch = c.isPlayer ? FindCampaignCharacter(c.name) : nullptr;
                    const CarriedLight* own = ch ? lightFromInventory(*ch) : nullptr;
                    for (const auto& k : kCarried) {
                        const std::string label = std::string(k.name) + " (" + std::to_string(k.bright) + " / " +
                                                  std::to_string(k.dim) + " ft)" + (own == &k ? ", in their pack" : "");
                        if (ImGui::MenuItem(label.c_str(), nullptr, token->light == k.name)) {
                            token->light = k.name;
                            token->lightBright = k.bright;
                            token->lightDim = k.dim;
                            changed = true;
                        }
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Take off the map")) {
                    auto& t = s.map.tokens;
                    t.erase(
                        std::remove_if(t.begin(), t.end(), [&](const dnd::MapToken& m) { return m.name == c.name; }),
                        t.end());
                    changed = true;
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (e.combatants().empty()) ImGui::TextColored(p.textMuted, "The encounter is empty.");
        // Free tokens (#515): the ones on the map, and adding one.
        for (const auto& t : s.map.tokens)
            if (t.free) {
                const std::string label =
                    std::string(t.free->hidden ? ICON_FA_EYE_SLASH " " : ICON_FA_CIRCLE " ") + t.name;
                ImGui::PushStyleColor(ImGuiCol_Text, hexToColor(t.free->color));
                ui::FitText(label.c_str(), ImGui::GetContentRegionAvail().x);
                ImGui::PopStyleColor();
                ui::Tooltip("Not in initiative. Right-click it on the map to edit, hide or delete it.");
            }
        if (ui::Button(ICON_FA_CIRCLE_PLUS "  Add token...")) openTokenPopup(s, nullptr);
        ui::Tooltip("A token that isn't in initiative: an NPC, a statue, a marker");
        changed |= drawTokenPopup(s);
        if (!s.map.generated.empty()) changed |= drawRoomKey(s, e);
        ImGui::EndChild();
        ImGui::SameLine();
    }

    // The canvas.
    ImGui::BeginChild("##canvas", ImVec2(0, height), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##map", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    if (std::exchange(s.fitRequest, false) && tex.valid() && size.x > 0 && size.y > 0) {
        s.zoom = std::clamp(std::min({1.0f, size.x / tex.width, size.y / tex.height}), 0.2f, 1.0f);
        s.pan = {(size.x - tex.width * s.zoom) / 2, (size.y - tex.height * s.zoom) / 2};
    }
    // Pan with the right mouse, zoom with the wheel (around the cursor).
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
        s.pan.x += ImGui::GetIO().MouseDelta.x;
        s.pan.y += ImGui::GetIO().MouseDelta.y;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (hovered && ImGui::GetIO().MouseWheel != 0) {
        const float before = s.zoom;
        s.zoom = std::clamp(s.zoom * (ImGui::GetIO().MouseWheel > 0 ? 1.1f : 1.0f / 1.1f), 0.2f, 4.0f);
        const float k = s.zoom / before;
        s.pan.x = mouse.x - origin.x - (mouse.x - origin.x - s.pan.x) * k;
        s.pan.y = mouse.y - origin.y - (mouse.y - origin.y - s.pan.y) * k;
    }
    const auto toScreen = [&](double x, double y) {
        return ImVec2(origin.x + s.pan.x + static_cast<float>(x) * s.zoom,
                      origin.y + s.pan.y + static_cast<float>(y) * s.zoom);
    };
    const auto toImage = [&](ImVec2 v) {
        return ImVec2((v.x - origin.x - s.pan.x) / s.zoom, (v.y - origin.y - s.pan.y) / s.zoom);
    };
    dl->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    dl->AddImage(tex.id, toScreen(0, 0), toScreen(tex.width, tex.height));
    // Grid.
    const ImU32 gridColor = IM_COL32(0, 0, 0, 90);
    const double c = std::max(4.0, s.map.cell);
    for (double x = s.map.offsetX; x <= tex.width; x += c)
        dl->AddLine(toScreen(x, 0), toScreen(x, tex.height), gridColor);
    for (double y = s.map.offsetY; y <= tex.height; y += c)
        dl->AddLine(toScreen(0, y), toScreen(tex.width, y), gridColor);

    const ImVec2 im = toImage(mouse);
    const auto cell = s.map.cellAt(im.x, im.y);
    // Fog: dimmed for the DM (players see it solid).
    if (!s.prep && s.map.fog) {
        const auto [c0, r0] = s.map.cellAt(0, 0);
        const auto [c1, r1] = s.map.cellAt(tex.width - 1, tex.height - 1);
        const ImU32 fogColor = IM_COL32(10, 10, 14, 150);
        for (int col = c0; col <= c1; ++col)
            for (int row = r0; row <= r1; ++row) {
                if (s.map.visible(col, row)) continue;
                const auto [x, y] = s.map.cellOrigin(col, row);
                dl->AddRectFilled(toScreen(std::max(0.0, x), std::max(0.0, y)),
                                  toScreen(std::min<double>(tex.width, x + c), std::min<double>(tex.height, y + c)),
                                  fogColor);
            }
    }
    // Line of sight (#503): as the picked token sees it, or the light shaded.
    if (!s.prep && s.map.sight && (!s.seeAs.empty() || s.shadeLight)) {
        const dnd::SightGrid& g = s.sight = sightFor(s, e, tex.width, tex.height, s.seeAs);
        for (int row = g.r0; row < g.r0 + g.rows; ++row)
            for (int col = g.c0; col < g.c0 + g.cols; ++col) {
                ImU32 shade = 0;
                if (!s.seeAs.empty()) {
                    const std::uint8_t seen = g.seenAt(col, row);
                    shade = seen == dnd::kUnseen           ? IM_COL32(0, 0, 0, 235)
                            : seen == dnd::kSeenDarkvision ? IM_COL32(45, 45, 55, 170)
                            : seen == dnd::kSeenDim        ? IM_COL32(0, 0, 15, 95)
                                                           : 0;
                } else {
                    const std::uint8_t light = g.lightAt(col, row);
                    shade = light == dnd::kDark  ? IM_COL32(0, 0, 20, 150)
                            : light == dnd::kDim ? IM_COL32(0, 0, 20, 75)
                                                 : 0;
                }
                if (!shade) continue;
                const auto [x, y] = s.map.cellOrigin(col, row);
                dl->AddRectFilled(toScreen(std::max(0.0, x), std::max(0.0, y)),
                                  toScreen(std::min<double>(tex.width, x + c), std::min<double>(tex.height, y + c)),
                                  shade);
            }
    }
    drawWallsOverlay(dl, s, toScreen, s.tool == Tool::Walls);
    // A generated map's room numbers (#505), for the DM only (the picture players see has none).
    if (!s.map.generated.empty()) {
        if (s.genParsedVersion != s.version) {
            s.genParsedVersion = s.version;
            s.genParsed = dnd::generatedMapFromJson(s.map.generated);
        }
        // Difficult terrain (#519): a light hatch, for the DM only.
        if (s.genParsed)
            for (const auto& pr : s.genParsed->props) {
                if (!pr.difficult) continue;
                const auto [ax, ay] = s.map.toPixels(pr.x, pr.y);
                const auto [bx, by] = s.map.toPixels(pr.x + pr.w, pr.y + pr.h);
                const ImVec2 a = toScreen(ax, ay), b = toScreen(bx, by);
                dl->PushClipRect(a, b, true);
                const float step = std::max(4.0f, (b.x - a.x) / 4);
                for (float d = -(b.y - a.y); d < b.x - a.x; d += step)
                    dl->AddLine(ImVec2(a.x + d, b.y), ImVec2(a.x + d + (b.y - a.y), a.y), IM_COL32(230, 190, 70, 150),
                                std::max(1.0f, s.zoom * 1.5f));
                dl->PopClipRect();
                dl->AddRect(a, b, IM_COL32(230, 190, 70, 110));
            }
        if (s.genParsed)
            for (std::size_t i = 0; i < s.genParsed->rooms.size(); ++i) {
                const auto& r = s.genParsed->rooms[i];
                const auto [px, py] = s.map.toPixels(r.labelX, r.labelY);
                const ImVec2 at = toScreen(px, py);
                const std::string n = std::to_string(i + 1);
                const ImVec2 size = ImGui::CalcTextSize(n.c_str());
                const float radius = std::max(size.x, size.y) * 0.5f + 4;
                dl->AddCircleFilled(at, radius, IM_COL32(120, 40, 30, 230));
                dl->AddText(ImVec2(at.x - size.x / 2, at.y - size.y / 2), IM_COL32(255, 245, 225, 255), n.c_str());
            }
    }
    const int activeIndex = e.activeIndex();
    const int activeId = e.started() && activeIndex >= 0 && activeIndex < static_cast<int>(e.combatants().size())
                             ? e.combatants()[static_cast<std::size_t>(activeIndex)].id
                             : -1;
    // Tokens.
    std::string hoveredToken;
    for (const auto& t : s.map.tokens) {
        if (t.free) { // a free token (#515): its color or picture, over its size in squares
            const int n = t.free->size;
            const auto [fx, fy] = s.map.cellOrigin(t.col, t.row);
            const ImVec2 center = toScreen(fx + c * n / 2, fy + c * n / 2);
            const float radius = static_cast<float>(c * n * 0.45) * s.zoom;
            const float alpha = t.free->hidden ? 0.45f : 1.0f;
            const ImVec4 col = hexToColor(t.free->color);
            const Texture pic = t.free->picture.empty() ? Texture{} : LoadTexture(t.free->picture);
            if (pic.valid())
                dl->AddImageRounded(pic.id, ImVec2(center.x - radius, center.y - radius),
                                    ImVec2(center.x + radius, center.y + radius), ImVec2(0, 0), ImVec2(1, 1),
                                    ImGui::GetColorU32(ImVec4(1, 1, 1, alpha)), radius);
            else
                dl->AddCircleFilled(center, radius, ImGui::GetColorU32(ImVec4(col.x, col.y, col.z, alpha)));
            dl->AddCircle(center, radius, ImGui::GetColorU32(ImVec4(col.x * 0.6f, col.y * 0.6f, col.z * 0.6f, 1)), 0,
                          2.0f);
            if (!pic.valid()) {
                const std::string label = initials(t.name);
                const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
                dl->AddText(ImVec2(center.x - ts.x / 2, center.y - ts.y / 2), IM_COL32(255, 255, 255, 230),
                            label.c_str());
            }
            if (t.free->hidden) {
                const ImVec2 hs = ImGui::CalcTextSize(ICON_FA_EYE_SLASH);
                dl->AddText(ImVec2(center.x + radius - hs.x * 0.6f, center.y - radius - hs.y * 0.4f),
                            ImGui::GetColorU32(p.textMuted), ICON_FA_EYE_SLASH);
            }
            if (cell.first >= t.col && cell.first < t.col + n && cell.second >= t.row && cell.second < t.row + n)
                hoveredToken = t.name;
            continue;
        }
        const auto it = std::find_if(e.combatants().begin(), e.combatants().end(),
                                     [&](const dnd::Combatant& k) { return k.name == t.name; });
        if (it == e.combatants().end()) continue; // not in this encounter
        const auto [x, y] = s.map.cellOrigin(t.col, t.row);
        const ImVec2 center = toScreen(x + c / 2, y + c / 2);
        const float radius = static_cast<float>(c * 0.42) * s.zoom;
        const ImVec4 base = it->isPlayer ? ImVec4(0.25f, 0.5f, 0.9f, 1) : ImVec4(0.75f, 0.2f, 0.2f, 1);
        // Seeing as a token (#503): the ones it can't see are faint, for the DM only.
        const bool unseen = s.map.sight && !s.seeAs.empty() && s.sight.seenAt(t.col, t.row) == dnd::kUnseen;
        const float fade = it->isDefeated() || unseen ? 0.35f : 1.0f;
        dl->AddCircleFilled(center, radius, ImGui::GetColorU32(ImVec4(base.x, base.y, base.z, fade)));
        dl->AddCircle(center, radius, it->id == activeId ? ImGui::GetColorU32(p.accent) : IM_COL32(20, 20, 20, 200), 0,
                      it->id == activeId ? 3.0f : 1.5f);
        if (!t.light.empty()) { // a carried light (#503)
            const ImVec2 fs = ImGui::CalcTextSize(ICON_FA_FIRE);
            dl->AddText(ImVec2(center.x + radius - fs.x * 0.6f, center.y - radius - fs.y * 0.4f),
                        IM_COL32(255, 200, 70, 255), ICON_FA_FIRE);
        }
        const std::string label = initials(t.name);
        const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
        dl->AddText(ImVec2(center.x - ts.x / 2, center.y - ts.y / 2), IM_COL32(255, 255, 255, 230), label.c_str());
        if (t.col == cell.first && t.row == cell.second) hoveredToken = t.name;
    }
    if (hovered && !hoveredToken.empty() && s.dragging.empty()) {
        const auto it = std::find_if(e.combatants().begin(), e.combatants().end(),
                                     [&](const dnd::Combatant& k) { return k.name == hoveredToken; });
        const dnd::MapToken* ht = s.map.token(hoveredToken);
        if (ht && ht->free)
            ImGui::SetTooltip("%s%s\nRight-click to edit, hide or delete", hoveredToken.c_str(),
                              ht->free->hidden ? " (hidden from players)" : "");
        else if (it != e.combatants().end())
            ImGui::SetTooltip("%s\n%d / %d HP%s", it->name.c_str(), it->hp, it->maxHp,
                              it->isDefeated() ? " (defeated)" : "");
    }
    // A free token's menu (#515): right-click it (not a pan).
    if (hovered && !hoveredToken.empty() && s.tool != Tool::Walls && ImGui::IsMouseReleased(ImGuiMouseButton_Right) &&
        ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < 16.0f)
        if (const dnd::MapToken* ht = s.map.token(hoveredToken); ht && ht->free) {
            s.tokenMenu = hoveredToken;
            ImGui::OpenPopup("freetokenmenu");
        }
    changed |= drawFreeTokenMenu(s);

    // Where the mouse is in squares, snapped to a corner (or with Alt, as it is); a door under it (#501).
    const auto grid = s.map.toGrid(im.x, im.y);
    const bool free = ImGui::GetIO().KeyAlt;
    std::pair<double, double> snapped = free ? grid : dnd::snapToGrid(grid.first, grid.second);
    if (s.tool == Tool::Walls && s.wallMode == kLight && !free)
        snapped = {std::floor(grid.first) + 0.5, std::floor(grid.second) + 0.5};
    const double pick = std::max(0.15, 8.0 / (s.map.cell * s.zoom)); // about 8 screen pixels, in squares
    const int doorUnder = dnd::doorAt(s.map, grid.first, grid.second, pick);
    if (!s.prep && hovered && s.tool == Tool::Move && doorUnder >= 0 && hoveredToken.empty()) {
        const auto& d = s.map.doors[static_cast<std::size_t>(doorUnder)];
        ImGui::SetTooltip("%s door%s: click to %s",
                          d.secret   ? "Secret"
                          : d.locked ? "Locked"
                                     : "A",
                          "", d.open ? "close it" : "open it");
    }
    if (s.tool == Tool::Walls && hovered) {
        const auto [sx, sy] = s.map.toPixels(snapped.first, snapped.second);
        const ImVec2 dot = toScreen(sx, sy);
        if (s.wallMode != kSelect) dl->AddCircle(dot, 5, ImGui::GetColorU32(p.accent), 0, 2.0f);
        if (s.chaining) {
            const auto [fx, fy] = s.map.toPixels(s.chainFrom.first, s.chainFrom.second);
            dl->AddLine(toScreen(fx, fy), dot,
                        s.wallMode == kDoor ? IM_COL32(170, 110, 50, 200) : IM_COL32(235, 110, 40, 200),
                        s.wallMode == kDoor ? 5.0f : 3.0f);
        }
        // Right-click (not a pan) or Esc ends the line.
        const bool rightClick = ImGui::IsMouseReleased(ImGuiMouseButton_Right) &&
                                ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Right] < 16.0f;
        if (rightClick || ImGui::IsKeyPressed(ImGuiKey_Escape)) s.chaining = false;
        if (s.selKind >= 0 && ImGui::IsKeyPressed(ImGuiKey_Delete)) {
            deleteSelected(s);
            changed = true;
        }
    }

    // Left mouse: move, measure or align.
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (s.placingFree) { // a new free token (#515)
            s.map.tokens.push_back({s.tokenName, cell.first, cell.second, "", 0, 0, s.placingFree});
            s.placingFree.reset();
            changed = true;
        } else if (!s.placing.empty()) {
            if (dnd::MapToken* t = s.map.token(s.placing)) {
                t->col = cell.first;
                t->row = cell.second;
            } else {
                s.map.tokens.push_back({s.placing, cell.first, cell.second, "", 0, 0, {}});
            }
            s.placing.clear();
            changed = true;
        } else if (s.tool == Tool::Move && !hoveredToken.empty()) {
            s.dragging = hoveredToken;
        } else if (!s.prep && s.tool == Tool::Move && doorUnder >= 0) { // the DM opens and closes doors (#501)
            dnd::MapDoor& d = s.map.doors[static_cast<std::size_t>(doorUnder)];
            d.open = !d.open;
            changed = true;
        } else if (s.tool == Tool::Walls) {
            changed |= wallsClick(s, grid, snapped);
        } else if (s.tool == Tool::Measure) {
            s.measuring = true;
            s.measureFrom = cell;
        } else if (s.tool == Tool::Align) {
            s.aligning = true;
            s.alignFrom = im;
        } else if (s.tool == Tool::Fog) {
            s.painting = true;
            if (!s.map.fog) s.map.fog = true; // painting turns the fog on
        }
    }
    // Rooms mode (#508): pick or drag a room by its number, or drag out a new one.
    if (s.tool == Tool::Walls && s.wallMode == kRoom && s.genParsed) {
        const auto [cx, cy] = cell;
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            int hit = 0;
            for (std::size_t i = 0; i < s.genParsed->rooms.size(); ++i) {
                const auto [px, py] = s.map.toPixels(s.genParsed->rooms[i].labelX, s.genParsed->rooms[i].labelY);
                const ImVec2 at = toScreen(px, py);
                if (std::hypot(mouse.x - at.x, mouse.y - at.y) < 14) hit = static_cast<int>(i) + 1;
            }
            s.roomSel = hit;
            s.roomDragging = hit > 0;
            s.roomBoxing = hit == 0;
            s.roomFrom = cell;
        }
        if ((s.roomDragging || s.roomBoxing) && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            auto g = dnd::generatedMapFromJson(s.map.generated);
            if (g) {
                const dnd::GeneratedMap before = *g;
                bool done = false;
                if (s.roomDragging && (cx != s.roomFrom.first || cy != s.roomFrom.second)) {
                    done = dnd::moveGeneratedRoom(*g, s.roomSel, cx - s.roomFrom.first, cy - s.roomFrom.second);
                    if (!done) Toast("A room can only move onto rock", ToastKind::Info);
                } else if (s.roomBoxing) {
                    const int x0 = std::min(cx, s.roomFrom.first), y0 = std::min(cy, s.roomFrom.second);
                    const int w = std::abs(cx - s.roomFrom.first) + 1, h = std::abs(cy - s.roomFrom.second) + 1;
                    if (w >= 2 && h >= 2) {
                        const int n = dnd::addGeneratedRoom(*g, x0, y0, w, h);
                        done = n > 0;
                        if (done)
                            s.roomSel = n;
                        else
                            Toast("A new room goes on rock, clear of other rooms and corridors", ToastKind::Info);
                    }
                }
                if (done) storeGenerated(s, before, *g);
            }
            s.roomDragging = s.roomBoxing = false;
        }
        // What the drag would do.
        if (s.roomBoxing && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const int x0 = std::min(cx, s.roomFrom.first), y0 = std::min(cy, s.roomFrom.second);
            const int x1 = std::max(cx, s.roomFrom.first) + 1, y1 = std::max(cy, s.roomFrom.second) + 1;
            const auto [ax, ay] = s.map.toPixels(x0, y0);
            const auto [bx, by] = s.map.toPixels(x1, y1);
            dl->AddRect(toScreen(ax, ay), toScreen(bx, by), ImGui::GetColorU32(p.accent), 0, 0, 2.0f);
        }
        if (s.roomDragging && ImGui::IsMouseDown(ImGuiMouseButton_Left) && s.roomSel > 0) {
            const auto& r = s.genParsed->rooms[static_cast<std::size_t>(s.roomSel - 1)];
            const int dx = cx - s.roomFrom.first, dy = cy - s.roomFrom.second;
            const auto [ax, ay] = s.map.toPixels(r.x + dx, r.y + dy);
            const auto [bx, by] = s.map.toPixels(r.x + r.w + dx, r.y + r.h + dy);
            dl->AddRect(toScreen(ax, ay), toScreen(bx, by), ImGui::GetColorU32(p.accent), 0, 0, 2.0f);
        }
        if (s.roomSel > 0 && s.roomSel <= static_cast<int>(s.genParsed->rooms.size())) {
            const auto& r = s.genParsed->rooms[static_cast<std::size_t>(s.roomSel - 1)];
            const auto [ax, ay] = s.map.toPixels(r.x, r.y);
            const auto [bx, by] = s.map.toPixels(r.x + r.w, r.y + r.h);
            dl->AddRect(toScreen(ax, ay), toScreen(bx, by), IM_COL32(255, 230, 120, 200), 0, 0, 2.0f);
        }
    }
    // Furniture mode (#520): pick and drag a piece, or place the palette's on open ground.
    if (s.tool == Tool::Walls && s.wallMode == kFurniture && s.genParsed) {
        const auto [cx, cy] = cell;
        const auto [gx, gy] = s.map.toGrid(im.x, im.y);
        const int under = dnd::generatedPropAt(*s.genParsed, gx, gy);
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (under >= 0) {
                s.propSel = under;
                s.propDragging = true;
                s.propFrom = cell;
            } else if (auto g = dnd::generatedMapFromJson(s.map.generated)) {
                const dnd::GeneratedMap before = *g;
                const int n = dnd::placeGeneratedProp(*g, s.furnKind, cx, cy, s.furnRot);
                if (n >= 0) {
                    storeGenerated(s, before, *g);
                    s.propSel = n;
                } else {
                    s.propSel = -1;
                    if (dnd::furnitureKind(s.furnKind))
                        Toast("A piece goes on open ground, every square of it", ToastKind::Info);
                }
            }
        }
        if (s.propDragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            if (cx != s.propFrom.first || cy != s.propFrom.second)
                if (auto g = dnd::generatedMapFromJson(s.map.generated)) {
                    const dnd::GeneratedMap before = *g;
                    if (dnd::moveGeneratedProp(*g, s.propSel, cx - s.propFrom.first, cy - s.propFrom.second))
                        storeGenerated(s, before, *g);
                    else
                        Toast("A piece can only move onto open ground", ToastKind::Info);
                }
            s.propDragging = false;
        }
        const auto box = [&](double x0, double y0, double x1, double y1, ImU32 col) {
            const auto [ax, ay] = s.map.toPixels(x0, y0);
            const auto [bx, by] = s.map.toPixels(x1, y1);
            dl->AddRect(toScreen(ax, ay), toScreen(bx, by), col, 0, 0, 2.0f);
        };
        if (s.propSel >= 0 && s.propSel < static_cast<int>(s.genParsed->props.size())) {
            const auto& pr = s.genParsed->props[static_cast<std::size_t>(s.propSel)];
            const int dx = s.propDragging ? cx - s.propFrom.first : 0, dy = s.propDragging ? cy - s.propFrom.second : 0;
            box(pr.x + dx, pr.y + dy, pr.x + pr.w + dx, pr.y + pr.h + dy, IM_COL32(255, 230, 120, 220));
        } else if (hovered && under < 0) { // where the next piece would go
            if (const dnd::FurnitureKind* k = dnd::furnitureKind(s.furnKind)) {
                const int w = s.furnRot % 2 ? k->h : k->w, h = s.furnRot % 2 ? k->w : k->h;
                box(cx, cy, cx + w, cy + h, ImGui::GetColorU32(p.accent));
            }
        }
        if (hovered && under >= 0 && !s.propDragging) {
            const auto& pr = s.genParsed->props[static_cast<std::size_t>(under)];
            const dnd::FurnitureKind* k = dnd::furnitureKind(pr.kind);
            ImGui::SetTooltip("%s", k ? k->name : pr.kind.c_str());
        }
    }
    if (s.painting) {
        s.map.brush(cell.first, cell.second, s.brush, !ImGui::GetIO().KeyShift);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            s.painting = false;
            changed = true;
        }
    }
    if (!s.dragging.empty()) {
        if (dnd::MapToken* t = s.map.token(s.dragging)) {
            const ImVec2 at = toScreen(s.map.cellOrigin(cell.first, cell.second).first,
                                       s.map.cellOrigin(cell.first, cell.second).second);
            dl->AddRect(at, ImVec2(at.x + static_cast<float>(c) * s.zoom, at.y + static_cast<float>(c) * s.zoom),
                        ImGui::GetColorU32(p.accent), 0, 0, 2.0f);
            const int feet = dnd::gridDistanceFeet(t->col, t->row, cell.first, cell.second, s.map.alternateDiagonals);
            ImGui::SetTooltip("%s: %d ft", t->name.c_str(), feet);
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                t->col = cell.first;
                t->row = cell.second;
                changed = true; // saveMap redoes the sight
                s.dragging.clear();
            }
        } else {
            s.dragging.clear();
        }
    }
    if (s.measuring) {
        const auto [fx, fy] = s.map.cellOrigin(s.measureFrom.first, s.measureFrom.second);
        const auto [tx, ty] = s.map.cellOrigin(cell.first, cell.second);
        const ImVec2 a = toScreen(fx + c / 2, fy + c / 2), b = toScreen(tx + c / 2, ty + c / 2);
        dl->AddLine(a, b, ImGui::GetColorU32(p.accent), 3.0f);
        const int feet = dnd::gridDistanceFeet(s.measureFrom.first, s.measureFrom.second, cell.first, cell.second,
                                               s.map.alternateDiagonals);
        const std::string text = std::to_string(feet) + " ft";
        dl->AddText(ImVec2(b.x + 10, b.y - 10), ImGui::GetColorU32(p.accent), text.c_str());
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) s.measuring = false;
    }
    if (s.aligning) {
        const ImVec2 a = toScreen(s.alignFrom.x, s.alignFrom.y);
        dl->AddRect(a, mouse, ImGui::GetColorU32(p.accent), 0, 0, 2.0f);
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            s.aligning = false;
            const double size = dnd::cellFromDrag(im.x - s.alignFrom.x, im.y - s.alignFrom.y, s.alignCells);
            if (std::abs(im.x - s.alignFrom.x) > 8 || std::abs(im.y - s.alignFrom.y) > 8) {
                s.map.cell = size;
                s.map.offsetX = std::fmod(std::min(s.alignFrom.x, im.x), size);
                s.map.offsetY = std::fmod(std::min(s.alignFrom.y, im.y), size);
                changed = true;
            }
        }
    }
    dl->PopClipRect();
    ImGui::EndChild();
    if (changed) saveMap(s);
}

// The Maps page's list (#513): every saved map, the open one picked, and new ones below.
void drawMapList(MapViewState& s) {
    const Palette& p = palette();
    ImGui::TextUnformatted(ICON_FA_MAP " Maps");
    const std::string fighting = state().loaded ? state().map.name : "";
    for (const auto& n : s.names) {
        const std::string label = (n == fighting ? ICON_FA_KHANDA " " : "    ") + n;
        if (ui::FitSelectable(label, s.loaded && n == s.map.name)) openMap(s, n);
        if (n == fighting) ui::Tooltip("Open on the Encounter page");
    }
    if (s.names.empty()) ui::WrapText(p.textMuted, "No maps yet.");
    ImGui::Separator();
    drawNewMapTools(s);
    if (s.loaded && !s.map.generated.empty()) { // the room key, to write ahead (#514)
        static dnd::Encounter none;
        drawRoomKey(s, none);
    }
}
} // namespace

void DrawBattleMap(dnd::Encounter& e) { drawMapView(state(), e); }

namespace {
int& worldMapsFrame() { // when that tab was last drawn
    static int frame = -10;
    return frame;
}
} // namespace

bool WorldMapsShown() { return MapMakerFills() || ImGui::GetFrameCount() - worldMapsFrame() <= 1; }

void DrawMapsPage(ToolContext& ctx) {
    if (!ImGui::BeginTabBar("##maps_tabs")) return;
    const int wanted = std::exchange(mapsTabRequest(), -1);
    const auto flags = [wanted](int tab) { return wanted == tab ? ImGuiTabItemFlags_SetSelected : 0; };
    const bool iconsOnly =
        !ui::TabNamesFit({ICON_FA_CHESS_BOARD "  Battle maps", ICON_FA_EARTH_AMERICAS "  World maps"});
    if (ui::TabItem(ICON_FA_CHESS_BOARD, "Battle maps", "battle", iconsOnly, flags(0))) {
        static dnd::Encounter none; // no tokens on the Maps page
        drawMapView(prepState(), none);
        ImGui::EndTabItem();
    }
    if (ui::TabItem(ICON_FA_EARTH_AMERICAS, "World maps", "world", iconsOnly, flags(1))) { // #260
        DrawMapMaker(ctx);
        worldMapsFrame() = ImGui::GetFrameCount();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

std::string BattleMapInEncounter() { return state().loaded ? state().map.name : ""; }

void SendBattleMapToEncounter(const std::string& name) { sendToEncounter(name); }

const std::vector<std::string>& BattleMapNames() {
    static MapViewState list; // only its names
    static double readAt = -10;
    if (!campaigns().active()) {
        list.names.clear();
        list.folder.clear();
        return list.names;
    }
    const std::string folder = campaigns().campaign->folder();
    if (list.folder != folder || list.listSeen != listRev() || ImGui::GetTime() - readAt > 3) {
        list.folder = folder;
        readAt = ImGui::GetTime();
        refreshList(list);
    }
    return list.names;
}

std::string BattleMapFor(const std::vector<std::string>& files) {
    if (files.empty() || !campaigns().active()) return "";
    const std::string name = dnd::battleMapOf(files, campaigns().campaign->folder());
    const auto& all = BattleMapNames();
    return std::find(all.begin(), all.end(), name) == all.end() ? "" : name;
}

bool BattleMapChoice(const char* id, std::vector<std::string>& files, float width) {
    const auto& names = BattleMapNames();
    const auto at = std::find(names.begin(), names.end(), BattleMapFor(files));
    int index = at == names.end() ? -1 : static_cast<int>(at - names.begin());
    if (!ui::SearchCombo(id, names, &index, "None", width)) return false;
    const auto was = files;
    dnd::pickBattleMap(files, campaigns().campaign->folder(), index < 0 ? "" : names[static_cast<std::size_t>(index)]);
    return files != was;
}

void OpenBattleMapInEncounter(const std::string& name) {
    if (name.empty()) return;
    state().openRequest = name;
    state().toolRequest.clear();
}

} // namespace MyApp
