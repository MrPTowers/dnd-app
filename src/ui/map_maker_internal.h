#pragma once

// The map maker (#260): the Maps page's World maps tab. map_maker_page.cpp draws the start screen, the dialogs and the
// editor's frame, map_maker_canvas.cpp the map and what the mouse does on it, map_maker_panel.cpp the tools and their
// options, map_maker_store.cpp keeps the files.

#include "core/storage.h"
#include "core/world_map_file.h"
#include "core/world_paint_live.h"
#include "ui/file_picker.h"
#include "ui/textures.h"

#include <imgui.h>

#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace MyApp::mm {

enum class Tool { Land, Outline, Terrain, Guide, Settings };

// A map on the start screen.
struct Listed {
    std::string rel, name, image; // the editable file, vault-relative
    int width = 0, height = 0;
    dnd::MapPreview preview;
    Texture texture;
};

struct Published {
    std::string error; // "" = the picture is written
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

    dnd::PaintUndo undo;
    bool stroke = false; // a stroke is being painted (undo.begin was called)
    double lastX = 0, lastY = 0;

    double changedAt = -1; // when something changed that isn't saved yet; -1 = all saved
    int serial = 0, savedSerial = 0;
    std::future<std::pair<dnd::SaveResult, std::string>> saving;
    dnd::FileStamp savingStamp;
    std::future<Published> publishing;
    std::future<Published> exporting; // a picture saved elsewhere

    // The view: map pixels a screen pixel shows is 1 / (fit * zoom).
    float zoom = 1;
    ImVec2 pan{0, 0};

    std::vector<std::pair<double, double>> outline;
    std::vector<std::size_t> outlineSteps; // how many points it had before each click or drag
    bool outlineDrag = false;

    int guideGrab = 0; // 0 none, 1 the picture, 2-5 its corners
    double grabX = 0, grabY = 0;
    dnd::MapGuide guideFrom;

    bool open() const { return !rel.empty(); }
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
    float landSize = 90, groundSize = 90, softness = 0.6f, strength = 1;
    bool vary = false;
    dnd::Ground ground = dnd::Ground::Forest;
    std::vector<dnd::Ground> recent = {dnd::Ground::Forest, dnd::Ground::Hills, dnd::Ground::Rock}; // always three
    std::string search;
    Texture samples[2]; // a tile of every terrain, painted and in ink
    std::future<std::vector<std::vector<std::uint8_t>>> drawing[2];

    bool full = false;   // the editor fills the window
    int escFrame = -1;   // when Esc was last for the editor
    int lastFrame = -10; // when the editor was last drawn
    FilePicker guidePicker, exportPicker;

    // Dialogs.
    bool askNew = false, askRename = false;
    std::string newName, renameRel, renameTo;
    int newSize = 1, newShape = 0, newLook = 0;
    float newWide = 0;
    int newUnit = 0;

    std::string openRequest, toolRequest; // --show, by name
};
State& state();

// Files (map_maker_store.cpp).
void refreshList(State& s);
bool openMap(State& s, const std::string& rel);
bool createMap(State& s, const std::string& name, dnd::WorldPaint paint, const dnd::MapScale& scale);
void renameMap(State& s, const std::string& rel, const std::string& to);
void deleteMap(State& s, const Listed& map);
void closeMap(State& s); // saves first
void touch(Editor& e);   // something changed: it's saved a few seconds after the last change
void tickFiles(State& s);
void saveNow(State& s); // and wait for it, and for a map being published
void publish(State& s);
void exportPicture(State& s, const std::string& file);
void setGuide(State& s, const std::string& file); // copies the picture beside the map

// The painter and the picture (map_maker_canvas.cpp).
void startPicture(Editor& e);
void changed(Editor& e, const dnd::PaintRect& rect);
void restyled(Editor& e);
void drawCanvas(State& s, const ImVec2& size);
bool undoStep(State& s);
bool redoStep(State& s);

void chooseGround(State& s, dnd::Ground ground); // and lists it under Recent
void drawTools(State& s);                        // map_maker_panel.cpp
void drawPanel(State& s);
Texture sampleTexture(State& s, dnd::PaintLook look, bool wait);
ImVec2 sampleUv(dnd::Ground ground, bool end);

} // namespace MyApp::mm
