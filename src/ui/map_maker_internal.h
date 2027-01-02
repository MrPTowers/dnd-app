#pragma once

// The map maker (#260): the Maps page's World maps tab. map_maker_page.cpp draws the start screen, the dialogs and the
// editor's frame, map_maker_canvas.cpp the map and what the mouse does on it, map_maker_panel.cpp the tools and their
// options, map_maker_store.cpp keeps the files. The stamps (#261): map_maker_stamps.cpp on the map,
// map_maker_stamp_panel.cpp their list and options. The labels: map_maker_labels.cpp and map_maker_label_panel.cpp.
// Paths and regions (#262), and the streets of city maps (#263): map_maker_paths.cpp and map_maker_path_panel.cpp.
// Their buildings: map_maker_buildings.cpp and map_maker_building_panel.cpp; their names, numbers and the list of them:
// map_maker_names.cpp. The towns of world maps and their city maps: map_maker_city.cpp; maps of a part of a city:
// map_maker_parts.cpp. Its lights: map_maker_lights.cpp. The full-window catalog to choose from: map_maker_catalog.cpp;
// the keys under the map: map_maker_keys.cpp.

#include "core/city_scale.h"
#include "core/map_part.h"
#include "core/settings.h"
#include "core/stamp_pictures.h"
#include "core/storage.h"
#include "core/town_rows.h"
#include "core/world_map_file.h"
#include "core/world_paint_live.h"
#include "ui/file_picker.h"
#include "ui/note_picker.h"
#include "ui/textures.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {
struct VaultNote;
}

namespace MyApp::mm {

enum class Tool { Land, Outline, Terrain, Paths, Streets, Buildings, Stamps, Labels, Guide, Settings, Parts, Lights };

// A map on the start screen.
struct Listed {
    std::string rel, name, image; // the editable file, vault-relative
    bool city = false;
    bool newer = false;                // made by a newer version of the app (#561)
    std::string town;                  // the note it's the city map of (#263)
    std::vector<dnd::TownStamp> towns; // of a world map (#264)
    double miles = 0;                  // how wide it is, 0 when it has no scale
    int width = 0, height = 0;
    dnd::MapPreview preview;
    Texture texture;
};

struct Published {
    std::string error;              // "" = the plain picture is written
    std::vector<std::string> looks; // those whose pictures are written too
};

struct PublishProgress { // shared with its thread
    std::atomic<int> drawn{0};
    int all = 1;
    std::atomic<bool> stop{false}; // after the picture it's at
};

struct Editor {
    std::string rel;  // the open map's file
    std::string path; // the same, absolute: it stays when another vault is chosen
    dnd::WorldMapFile map;
    dnd::FileStamp stamp; // of the file as it was last read or written
    std::unique_ptr<dnd::LivePaint> live;
    Texture texture;
    dnd::MapPreview mini; // the picture at 1/2^miniLevel, for the start screen
    int miniLevel = 4;

    dnd::MapUndo undo;
    bool stroke = false; // a stroke is being painted (undo.begin was called)
    double lastX = 0, lastY = 0;

    std::optional<dnd::PartBox> part; // the box of a new district map (#264)
    int partGrab = 0;                 // the edges being dragged, see map_maker_parts.cpp
    dnd::PartBox partFrom;
    int partOver = -1;     // the one the mouse is over in the list
    std::string battles;   // the buildings' battle maps as the published map's note has them (#264)
    double changedAt = -1; // when something changed that isn't saved yet; -1 = all saved
    int serial = 0, savedSerial = 0;
    std::future<std::pair<dnd::SaveResult, std::string>> saving;
    dnd::FileStamp savingStamp;
    std::future<Published> publishing;
    std::shared_ptr<PublishProgress> progress;
    std::vector<std::string> unwanted; // pictures of looks to delete once it's published
    std::future<Published> exporting;  // a picture saved elsewhere

    // The view: map pixels a screen pixel shows is 1 / (fit * zoom).
    float zoom = 1;
    ImVec2 pan{0, 0};
    std::optional<std::pair<double, double>> goTo; // the place on the map to show next

    std::vector<std::pair<double, double>> outline;
    std::vector<std::size_t> outlineSteps; // how many points it had before each click or drag
    bool outlineDrag = false;

    int guideGrab = 0; // 0 none, 1 the picture, 2-5 its corners
    double grabX = 0, grabY = 0;
    dnd::MapGuide guideFrom;

    // Stamps.
    std::vector<std::size_t> chosen;   // the selected ones, in map.stamps
    std::vector<dnd::MapStamp> before; // the stamps as they were when a drag or a slider began
    std::vector<dnd::MapLabel> beforeLabels;
    bool changing = false; // one of those is going on
    enum class Grab { None, Move, Size, Turn, Box, Scatter } grab = Grab::None;
    double fromX = 0, fromY = 0;     // where the mouse went down
    double aroundX = 0, aroundY = 0; // what stays while resizing, or the middle of a turn
    bool toggled = false;            // that click took a stamp out of the selection
    int label = -1;                  // the selected one, in map.labels
    enum class LabelGrab { None, Move, From, To, Bend, Size } labelGrab = LabelGrab::None;
    dnd::MapLabel labelFrom;   // as it was when it was grabbed
    double offX = 0, offY = 0; // from the mouse to the handle's place on the label
    bool typeLabel = false;    // its text takes the keyboard
    // Paths and regions.
    int line = -1, region = -1;            // the selected one of either
    int point = -1, gate = -1;             // the one of its points, or a wall's own gates, that Del removes
    std::vector<dnd::MapPath> beforePaths; // as they were when a change began
    std::vector<dnd::MapRegion> beforeRegions;
    std::vector<dnd::MapPath> shownPaths; // as the painter has them
    std::vector<dnd::MapRegion> shownRegions;
    dnd::MapPoints draft;                // a new one being drawn
    std::vector<std::size_t> draftSteps; // how many points it had before each click or drag
    dnd::MapPoints drawn;                // the part that's being drawn by hand
    bool draftDrag = false;
    enum class LineGrab { None, Point, All, Gate } lineGrab = LineGrab::None;
    dnd::MapPoints pointsFrom, gatesFrom, darkFrom; // as they were when it was grabbed
    bool ringFrom = false;                          // it was a closed wall
    int rowPath = -1;                               // the street a row is being drawn out along; -1 none
    dnd::StreetSide row;
    // Lights of a city map (#264).
    std::vector<dnd::StreetLight> lights; // those that stand along its streets by themselves
    std::vector<std::uint32_t> lanterns;  // at the doors of each of map.stamps
    int lightsOf = -1;                    // the serial they were worked out for
    std::vector<dnd::MapPath> lightPaths; // and the streets
    int light = -1;                       // the selected one of them
    bool lightGrab = false;               // the mouse went down on it
    bool ownLights = false;               // the selected street gets its own, though none are ticked yet
    std::future<std::vector<dnd::BorderPart>> bordering;
    std::string borderShown; // what the border's pictures were drawn from
    std::vector<std::pair<dnd::PaintRect, Texture>> borderParts;

    bool open() const { return !rel.empty(); }
};

// A picture that's on the graphics card.
struct StampTexture {
    Texture texture;
    double wide = 0, tall = 0; // in units
    dnd::PictureCorner corner; // where it is when it isn't the usual one
    int used = 0;              // the last frame it was drawn
};

struct State {
    std::string folder; // where the vault's maps are
    std::int64_t folderTime = 0;
    double checkedAt = -10;
    std::vector<Listed> list;
    std::future<std::vector<Listed>> listing;
    bool listDirty = true;

    Editor ed;
    Tool tool = Tool::Land;
    float landSize = 90, groundSize = 90, softness = 0.6f, strength = 1, groundOpacity = 1;
    bool vary = false;
    dnd::Ground ground = dnd::Ground::Forest;
    // The catalog over the whole window (map_maker_catalog.cpp).
    bool catalog = false, catalogTop = false; // it's open; scroll to the top
    int catalogFrame = -10;                   // when it was last drawn
    std::string catalogGroup = "Everything", catalogSearch;
    std::string unfolded; // the one whose drawings show (#545)
    Texture samples[4];   // a tile of every terrain, painted and in ink, then both seen from above
    std::future<std::vector<std::vector<std::uint8_t>>> drawing[4];

    // Stamps: what the next ones look like.
    std::shared_ptr<dnd::StampPictures> pictures;
    std::map<std::string, StampTexture> stampTextures;
    std::size_t stampBytes = 0;
    bool scatter = false;
    std::string stampId;   // the one clicks place, "" for none: clicks select
    int stampVariant = -1; // -1: another one each time
    int nextVariant = 0;
    std::vector<std::string> stampMix;                // what the scatter brush scatters
    std::map<std::string, std::uint32_t> stampColors; // where it's not the usual one
    float stampSize = 1, stampTurn = 0;
    bool stampFlip = false;
    float stampOpacity = 1; // of what's placed next, buildings and lights too (#547)
    dnd::MapStamp::Shadow stampShadow = dnd::MapStamp::Shadow::Usual;
    int stampLayer = dnd::kUsualLayer;
    dnd::ScatterBrush scatterBrush;
    std::uint32_t scatterSeed = 1;
    std::string stampSearch;
    std::vector<dnd::MapStamp> copied;
    std::vector<std::string> ownStamps; // the ids of the user's pictures
    std::int64_t ownTime = 0;
    double ownChecked = -10;
    FilePicker stampPicker;
    std::optional<std::uint32_t> newColor; // being chosen; used once the mouse is let go

    // Labels.
    std::string labelStyle; // the one clicks place, "" for none
    std::optional<dnd::MapLabel> copiedLabel;

    // Paths and regions.
    int lineKind = -1; // what clicks draw: a PathKind, the number after them for a region, or -1
    std::array<dnd::MapPath, dnd::kPathKinds> nextPaths;
    dnd::MapRegion nextRegion;
    bool addGate = false; // the next click puts one on the selected wall
    Texture pathSamples[2];
    int pathSamplesOf[2] = {-1, -1}; // drawn for a world map, or a city map and its view
    double pathsOf = 0;              // the city scale `nextPaths` are for; 0: a world map

    // Buildings of a city map (#263).
    enum class Build { Single, Rows, Blocks, List } build = Build::Single;
    float buildSize = 1, buildTurn = 0; // 1: as large as the map's scale says; in degrees
    bool rowLine = false;               // rows along a line that's drawn for them, not a street
    bool rowBoth = false, rowLeft = false;
    dnd::BlockFill fill = dnd::BlockFill::Edge;
    int neighborhood = 1;
    std::vector<std::vector<std::string>> ticked; // of each neighborhood, the buildings it's made of
    std::vector<float> gaps;                      // and the space between them, in units
    std::uint32_t houseSeed = 1;                  // another one, another mix
    std::vector<dnd::MapStamp> ghosts;            // what a click would place
    std::string ghostsOf;                         // what they were worked out from

    bool lightHand = false; // the Lights tool places single ones

    bool full = false;        // the editor fills the window: always on the Maps page (#543)
    bool fromPanel = false;   // it went there from the workspace or a window of its own, and can go back
    Tool before = Tool::Land; // the one the map settings go back to
    int escFrame = -1;        // when Esc was last for the editor
    int lastFrame = -10;      // when the editor was last drawn
    FilePicker guidePicker, exportPicker;

    // Dialogs.
    bool askNew = false, askRename = false;
    bool askLooks = false, askRemove = false; // the Publish dialog of a city map, and its second question (#264)
    std::vector<std::string> wantedLooks;
    std::string newName, renameRel, renameTo;
    int newSize = 1, newShape = 0, newLook = 0;
    float newWide = 0;
    int newUnit = 0;
    int newCity = 0, newAbove = 0; // a city map, and how it's seen
    float newCityWide = 0;         // 0: as wide as is usual for its size
    int newCityUnit = 0;
    bool checkScale = false;        // the open city map's, against its town on the world map (#264)
    double scaleOffer = 0;          // how much wider the city would be now, 0 for no offer
    std::string scaleWhy;           // "a city on Sagar"
    std::string partName, partNote; // of a new district map
    int partSize = 1;
    std::string newTown, newFor; // the note it's the city map of; the one to begin with

    std::string openRequest, toolRequest; // --show, by name
    std::string openBattle;               // a battle map of the campaign's, by its name
    std::string openNote;                 // to open this frame, by its title
    bool openPublished = false;           // the published map's own note
    std::string openCity;                 // the same for another map, by its file
};
State& state();

// Files (map_maker_store.cpp).
void refreshList(State& s);
bool openMap(State& s, const std::string& rel);
bool createMap(State& s, const std::string& name, dnd::WorldPaint paint, const dnd::MapScale& scale,
               const std::string& town = "", double townFeet = 0);
void renameMap(State& s, const std::string& rel, const std::string& to);
void deleteMap(State& s, const Listed& map);
void closeMap(State& s); // saves first
void touch(Editor& e);   // something changed: it's saved a few seconds after the last change
void tickFiles(State& s);
void saveNow(State& s); // and wait for it, and for a map being published
void publish(State& s);
void exportPicture(State& s, const std::string& file);
void setGuide(State& s, const std::string& file); // copies the picture beside the map
void refreshOwnStamps(State& s);                  // the pictures in the vault's Stamps folder
void addOwnStamp(State& s, const std::string& file);

// How wide the world map says a town's city map is (#264), in feet; 0 while the list of maps is read.
struct TownSize {
    double feet = 0;
    std::string why; // "a city on Sagar"
};
TownSize townSize(State& s, const std::string& town);
void setCityScale(State& s, const dnd::MapScale& scale); // of the open city map
void tickCityScale(State& s);
void drawScaleOffer(State& s); // above the tool's options, when the town changed since

struct View;
// District maps (map_maker_parts.cpp).
void drawPartsPanel(State& s);
void drawPartOf(State& s); // the way back to the city
void partsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down);
std::vector<dnd::MapPart> partsThere(const dnd::WorldMapFile& map); // those whose file is still there
int previewLevel(const dnd::WorldPaint& m);                         // the start screen's picture is 1/2^this as large
bool createPart(State& s, const dnd::PartBox& box, const std::string& name, const std::string& note, int side);

// A city map (#263).
inline bool isCity(const State& s) { return s.ed.map.paint.townUnit > 0; }
inline bool isLines(Tool t) { return t == Tool::Paths || t == Tool::Streets; }
inline constexpr const char* kCityUnits[] = {"ft", "m"};
void chooseTool(State& s, Tool tool);

// The layers (map_maker_layers.cpp).
void drawLayers(State& s);
inline constexpr const char* kNewerMap = "This map was made by a newer version and can only be looked at";
std::string
lockedWhy(State& s); // why the tool at hand can't change the map: its layer is hidden or locked. "" if it can
bool layerClosed(const State& s); // nothing in the tool's options can change the map either
void repaint(Editor& e);          // all of the picture, when other layers show

// The keys of the tool at hand, under the map (map_maker_keys.cpp).
float keyBarHeight();
void drawKeyBar(const State& s, float width);

// The painter and the picture (map_maker_canvas.cpp).
void startPicture(Editor& e);
void changed(Editor& e, const dnd::PaintRect& rect);
void restyled(Editor& e);
void drawCanvas(State& s, const ImVec2& size);

// Where the map lies on the screen.
struct View {
    ImVec2 min; // its corner
    float k;    // screen pixels for one of the map's
    ImVec2 at(double x, double y) const {
        return {min.x + static_cast<float>(x) * k, min.y + static_cast<float>(y) * k};
    }
    double x(float sx) const { return (sx - min.x) / k; }
    double y(float sy) const { return (sy - min.y) / k; }
};

// The stamps (map_maker_stamps.cpp).
void drawStamps(State& s, const View& v, const ImVec2& from, const ImVec2& to); // and the border
void stampsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down);
bool stampKeys(State& s); // true when it took this frame's Esc
dnd::MapStamp newStamp(State& s, const std::string& id, int variant);
void drawStamp(State& s, const View& v, dnd::MapStamp m, int alpha = 255);
const StampTexture* stampTexture(State& s, const dnd::StampKey& key, bool first = false);
void beginChange(Editor& e); // of stamps: one undo step until endChange
void endChange(Editor& e);
void letGo(Editor& e); // of a drag that's going on, as it is now
std::pair<double, double> middleOf(const std::vector<dnd::MapStamp>& all, const std::vector<std::size_t>& chosen);
bool turnsOnGround(const Editor& e); // what's chosen: buildings of a city seen at a corner
void keepChosen(Editor& e);          // what's chosen and still there
void forEachChosen(Editor& e, const std::function<void(dnd::MapStamp&)>& change); // as one step
void deleteChosen(Editor& e);
void copyChosen(State& s);
void pasteStamps(State& s, double dx, double dy); // that far from where they were copied
void freeStampPictures(State& s);                 // of the open map's border
void measure(State& s, dnd::MapStamp& stamp);     // its drawing's size
void drawLetters(State& s, const View& v, const std::vector<dnd::Letter>& letters, int alpha = 255);
void drawLabels(State& s, const View& v); // map_maker_labels.cpp
void labelsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down);
bool labelKeys(State& s); // true when it took this frame's Esc
void letGoLabel(Editor& e);
void chooseLabel(State& s, int label); // -1 for none; one left without text goes away
void deleteLabel(State& s);
void copyLabel(State& s);
void pasteLabel(State& s);
// The buildings of a city map (map_maker_buildings.cpp).
void buildingsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down);
bool buildingKeys(State& s); // true when it took this frame's Esc
void chooseBuild(State& s, State::Build build);
void fillNeighborhoods(State& s); // with their usual buildings, the first time
void drawBuildingPanel(State& s); // map_maker_building_panel.cpp
// Its lights (map_maker_lights.cpp).
void refreshLights(State& s); // where they stand, after something changed
void lightsWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down);
bool lightKeys(State& s); // true when it took this frame's Esc
void drawLightPanel(State& s);
void removeLight(State& s); // the automatic one that's selected
// Names and numbers of buildings (map_maker_names.cpp).
void nameOptions(State& s);                          // of the one that's chosen
void numberListOptions(State& s, std::size_t which); // of the list that's on the map
void drawNumbers(State& s);                          // all of them
// Towns and their city maps (map_maker_city.cpp).
// The city map of a place with this note on a world map: found by the note, or picked. True when `city` changed.
bool cityChoice(State& s, const std::string& note, std::string& city);
bool isTown(const dnd::MapStamp& stamp); // one of the places of a world map
void townOptions(State& s);              // of the one that's chosen: its note and city map
// Paths and regions (map_maker_paths.cpp).
struct DraftStyle {
    bool around = false, closes = false, straight = false; // an outline; a line that can be closed; sharp corners
    double wide = 0;                                       // of the line, in map pixels
    std::function<bool(double&, double&)> join;            // moves the next point onto something: true when it did
    std::function<void(dnd::MapPoints)> finish;
};
// A new line drawn point by point or by hand; returns what's shown of it so far, with the mouse as its last point.
dnd::MapPoints drawDraft(State& s, const View& v, bool hovered, bool pressed, bool down, const DraftStyle& style);
void linesWithMouse(State& s, const View& v, bool hovered, bool pressed, bool down);
void sendPaths(Editor& e); // to the painter, when they changed
bool lineKeys(State& s);   // true when it took this frame's Esc
void letGoLine(Editor& e);
void letGoDraft(Editor& e);
void chooseLine(State& s, int line); // -1 for none
void chooseRegion(State& s, int region);
void deleteLine(State& s, bool whole);                                     // or only the point or gate that's selected
void drawPathPanel(State& s);                                              // map_maker_path_panel.cpp
const dnd::VaultNote* noteCalled(const State& s, const std::string& name); // that the open map links to
// What a spot on the open map is in, for a new note about it; nullptr when the map doesn't say.
const dnd::VaultNote* noteAround(const State& s, double x, double y, const dnd::MapRegion* self = nullptr);
bool noteChoice(State& s, const char* id, std::string& note, NotePickerOptions options);
void drawLabelPanel(State& s); // map_maker_label_panel.cpp
bool fontChoice(State& s, const char* id, std::string& font);
// Sliders over what's selected: one step to undo, from grabbing the slider to letting it go.
template <class Draw>
void asOneStep(Editor& e, const Draw& draw) {
    ImGui::BeginGroup();
    draw();
    ImGui::EndGroup();
    if (ImGui::IsItemActivated()) beginChange(e);
    if (ImGui::IsItemDeactivated()) endChange(e);
}
void drawStampPanel(State& s); // map_maker_stamp_panel.cpp
void drawSingleBuilding(State& s);
void drawSingleLight(State& s);
bool sizeSlider(float* size, const char* tip = nullptr);
inline constexpr std::uint32_t kEachItsOwn = 0x1000000; // for colorChoice: several with a color each
bool colorChoice(State& s, const char* id, std::uint32_t& color, std::uint32_t usual, const char* label = "Color",
                 bool shining = false);
bool undoStep(State& s);
bool redoStep(State& s);

void chooseGround(State& s, dnd::Ground ground); // and lists it under Recent

// Something to choose from in pictures (#544), each with a key of its own.
struct CatalogGroup {
    const char* name;
    std::vector<std::string> keys;
    std::function<void()> head = {}; // drawn above them
};
struct Catalog {
    // "Terrain", "Search terrains...", "No terrain by that name.", "All terrains"
    const char *title = "", *hint = "", *none = "", *all = "";
    std::vector<CatalogGroup> groups;
    std::function<std::string(const std::string&)> nameOf;
    // The picture in a box: which of its drawings, from 0.
    std::function<void(const std::string&, int, const ImVec2&, const ImVec2&)> draw;
    std::function<int(const std::string&)> drawings; // how many it has (#545); unset: one each
    std::function<int(const std::string&)> usual;    // the one that's picked with it, -1: another each time
    std::function<void(const std::string&, int)> pick;
    std::string dnd::Settings::*recent = nullptr, dnd::Settings::*favorites = nullptr;
    std::string chosen;
    float aspect = 1, tile = 13; // its pictures' shape, and how wide they are at least, in letters
    // Several are ticked instead, and it stays open until Done. `pick` puts one in or takes it out.
    bool mixing = false;
    std::vector<std::string> mix;
    std::function<void()> clear;

    bool mixed(const std::string& key) const { return std::find(mix.begin(), mix.end(), key) != mix.end(); }
    int count(const std::string& key) const { return drawings && !mixing ? drawings(key) : 1; }
    void pickUsual(const std::string& key) const { pick(key, usual ? usual(key) : 0); }
};
inline constexpr std::size_t kRecentShown = 6, kRecentKept = 18; // in the options, and in the catalog
std::optional<Catalog> catalogNow(State& s);                     // what the tool at hand chooses from
void openCatalog(State& s);
void drawCatalog(State& s, const Catalog& c);
void drawPicks(State& s, const Catalog& c); // the recent ones and the favorites, in the options
void drawMix(State& s, const Catalog& c);   // what's ticked, in the options, and the way to the catalog
void openButton(State& s, const Catalog& c);
// A large picture of the chosen one, which opens the catalog. With `variant`, arrows go through its drawings, and with
// `any` a dice picks another one each time (-1), of which `next` comes first. True when the variant changed.
bool drawChosen(State& s, const Catalog& c, const std::string& key, int* variant = nullptr, bool any = false,
                int next = 0);
void used(std::string dnd::Settings::*recent, const std::string& key); // it goes under Recent
Catalog groundCatalog(State& s);
Catalog stampCatalog(State& s);
Catalog buildingCatalog(State& s);
Catalog lightCatalog(State& s);
// The same with ticks, of what `keep` puts away.
void mixInto(Catalog& c, const std::vector<std::string>& mix, std::function<void(std::vector<std::string>)> keep);
std::optional<Catalog> streetLightCatalog(State& s); // of the whole map or the chosen street (map_maker_lights.cpp)
Catalog rowCatalog(State& s);                        // of the neighborhood (map_maker_building_panel.cpp)
void drawTools(State& s);                            // map_maker_panel.cpp
void drawPanel(State& s);
// The value stands beside the label, where the slider's grab never covers it. Ctrl+click still types one.
bool slider(const char* label, const char* id, float* v, float lo, float hi, const char* format,
            ImGuiSliderFlags flags = 0);
Texture sampleTexture(State& s, dnd::PaintLook look, bool above, bool wait);
ImVec2 sampleUv(dnd::Ground ground, bool end);
dnd::Ground groundOf(const std::string& key);

} // namespace MyApp::mm
