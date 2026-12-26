#pragma once

// Draws paths and regions (#262) into one piece of a painted map. Part of world_paint_piece.h.

#include "core/map_canvas.h"
#include "core/map_paths.h"
#include "core/world_paint.h"

#include <functional>
#include <vector>

namespace dnd::paint {

struct Rgb;

class PathArt {
public:
    PathArt(const WorldPaint& m, const PaintRect& piece);
    bool any() const { return any_; }

    struct Water {
        float in = -1000; // how far inside a river, in pixels; under 0 outside
        float half = 1, along = 0, side = 0;
    };
    const Water& waterAt(float x, float y) const; // only on the piece
    Rgb river(float x, float y, const Water& w) const;
    // A tree or a hill standing here would hide a river or a road.
    bool blocks(float x, float y, float wide, float tall) const; // `wide`: to each side

    // Everything that lies over the ground's little pictures. `shore`: how far the coast is from a pixel.
    void draw(Canvas& out, const std::function<float(float, float)>& shore) const;

private:
    struct Line {
        const MapPath* path;
        std::vector<PathSpot> at;
        float whole = 0;
    };
    struct Near { // the nearest place of a line to a pixel
        float dist = 1e9f, along = 0, side = 0, half = 0;
    };
    struct Field {
        int x = 0, y = 0, w = 0, h = 0;
        std::vector<Near> at;
        const Near& of(int px, int py) const {
            return at[static_cast<std::size_t>(py - y) * static_cast<std::size_t>(w) +
                      static_cast<std::size_t>(px - x)];
        }
    };
    // Around the piece, as far as `reach` pixels past the line's edge. Empty when it isn't near.
    Field field(const Line& l, float reach, int below = 0) const;
    void regions(Canvas& out, const std::function<float(float, float)>& shore) const;
    void road(Canvas& out, const Line& l, const Field& f, bool edges) const;
    void crossing(Canvas& out, const Crossing& c) const;
    void dashes(Canvas& out, const Line& l) const;
    void wall(Canvas& out, const Line& l, const std::vector<Crossing>& gates) const;
    void tower(Canvas& out, float x, float y, float r, float tall, std::uint32_t salt) const;

    const WorldPaint& m_;
    PaintRect r_;
    bool any_ = false, ink_ = false;
    std::vector<Line> lines_;
    std::vector<Water> water_;
    PaintRect free_{}; // `clear_` covers the piece and what may stand around it
    std::vector<float> clear_;
};

} // namespace dnd::paint
