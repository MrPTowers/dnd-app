#pragma once

// Draws paths and regions (#262) into one piece of a painted map. Part of world_paint_piece.h.

#include "core/map_canvas.h"
#include "core/map_paths.h"
#include "core/world_paint.h"

#include <functional>
#include <initializer_list>
#include <vector>

namespace dnd::paint {

struct Rgb;

// The stones of streets and squares (#263); `size` is how large one is, in pixels.
Rgb cobbles(bool ink, std::uint32_t seed, float x, float y, float size);
Rgb flagstones(bool ink, std::uint32_t seed, float x, float y, float size);
Rgb beatenEarth(bool ink, std::uint32_t seed, float x, float y);
float cobbleSize(double townUnit);

// The looks (#264), in world_paint_weather.cpp. A street's or the ground's color with the season on it; `lies`: how
// much snow or how many leaves stay there, 0 to 1. And water, `in` pixels from its bank.
Rgb weathered(const WorldPaint& m, float x, float y, Rgb c, float lies);
Rgb waterIn(const WorldPaint& m, float x, float y, Rgb c, float in, float unit);
// Snow for grass and snowy woods for woods, or woods in autumn.
WorldPaint seasonGround(const WorldPaint& map);

class PathArt {
public:
    PathArt(const WorldPaint& m, const PaintRect& piece);
    bool any() const { return any_; }

    struct Water {
        float in = -1000; // how far inside a river, in pixels; under 0 outside
        float half = 1, along = 0, side = 0;
        std::uint32_t color = 0; // the river's own, 0 for the usual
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
    Field field(const Line& l, float reach, int below = 0, int before = 0) const;
    void regions(Canvas& out, const std::function<float(float, float)>& shore) const;
    // Streets of one kind, or canals, as one floor: they run into each other where they meet.
    struct Floor {
        std::vector<float> in, along; // how far inside, in pixels
        std::vector<bool> flags;      // flagstones
    };
    Floor floorOfKinds(std::initializer_list<PathKind> kinds) const;
    void streets(Canvas& out, const Floor& canals) const;
    void canals(Canvas& out, const Floor& f, const std::function<float(float, float)>& shore) const;
    // Calls `each` with the row and where on it a closed line's inside begins and ends.
    static void spans(const std::vector<PathSpot>& line, int top, int bottom,
                      const std::function<void(int, float, float)>& each);
    void road(Canvas& out, const Line& l, const Field& f, bool edges) const;
    void crossing(Canvas& out, const Crossing& c) const;
    // On a city map: a solid bridge, and the water it goes over, where the street under it isn't drawn.
    void bridge(Canvas& out, const Crossing& c) const;
    bool overWater(const Floor& canals, float x, float y) const;
    void dashes(Canvas& out, const Line& l) const;
    void wall(Canvas& out, const Line& l, const std::vector<Crossing>& gates) const;
    Rgb snowed(Rgb c, float x, float y, float much) const;
    void tower(Canvas& out, const std::vector<float>& front, float x, float y, float r, float tall,
               std::uint32_t salt) const;

    const WorldPaint& m_;
    PaintRect r_;
    bool any_ = false, ink_ = false;
    std::vector<Line> lines_;
    std::vector<Crossing> bridges_; // of a city map
    std::vector<Water> water_;
    PaintRect free_{}; // `clear_` covers the piece and what may stand around it
    std::vector<float> clear_;
};

} // namespace dnd::paint
