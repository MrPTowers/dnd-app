#pragma once

// Draws a world map (#260) on a thread while it's being painted: only what changed, nearest to where one looks first.
// It has its own copy of the map, so painting never waits for drawing.

#include "core/world_paint.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace dnd {

// The painted data of one part of a map, to bring a copy of it up to date.
struct PaintPatch {
    int col = 0, row = 0, cols = 0, rows = 0;
    std::vector<std::pair<int, std::vector<std::uint8_t>>> layers; // -1: land
};
PaintPatch paintPatch(const WorldPaint& map, const PaintRect& rect);
void applyPaintPatch(WorldPaint& map, const PaintPatch& patch);

class LivePaint {
public:
    static constexpr int kTile = 256;
    static constexpr int kLevels = 5; // the picture, then at 1/2, 1/4, 1/8 and 1/16

    struct Tile {
        PaintRect rect;                                       // in the picture
        std::array<std::vector<std::uint8_t>, kLevels> level; // RGBA
    };

    explicit LivePaint(const WorldPaint& map);
    ~LivePaint();
    LivePaint(const LivePaint&) = delete;
    LivePaint& operator=(const LivePaint&) = delete;

    void changed(const WorldPaint& map, const PaintRect& rect);              // painted data
    void repath(const WorldPaint& map, const std::vector<PaintRect>& where); // its paths and regions
    void restyle(const WorldPaint& map);                                     // the look, the coast, how terrains blend
    void lookAt(double x, double y);                                         // a place in the picture
    std::vector<Tile> take();                                                // tiles finished since the last call
    int waiting() const;                                                     // tiles still to draw

private:
    void run();
    void mark(const PaintRect& rect); // to draw again; under mutex_
    int nearest() const;              // under mutex_; -1 when all are drawn

    WorldPaint map_; // the thread's own
    int cols_ = 0, rows_ = 0;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<PaintPatch> patches_;
    std::optional<WorldPaint> style_; // without data
    std::optional<std::pair<std::vector<MapPath>, std::vector<MapRegion>>> paths_;
    std::vector<bool> dirty_;
    std::vector<Tile> done_;
    double x_ = 0, y_ = 0;
    bool drawing_ = false, stop_ = false;
    std::thread thread_;
};

} // namespace dnd
