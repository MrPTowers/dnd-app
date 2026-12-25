#pragma once

// A flat drawing of filled shapes and pen lines (#261), for a map's decoration. Later shapes cover earlier ones.

#include "core/stamp_model.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace dnd::stamps {

struct Spot {
    float x, y;
};
using Path = std::vector<Spot>;

class Sheet {
public:
    using Shade = std::function<float(float x, float y)>; // how light a spot is, 1 as it comes

    Sheet(float wide, float tall, std::uint32_t seed) : w_(wide), h_(tall), seed_(seed) {}

    void fill(const Path& around, std::uint32_t color, bool main = false, Shade shade = nullptr);
    void line(const Path& along, float width, float taper = 0, float strong = 1);
    // Filled, with ink around it.
    void shape(const Path& around, std::uint32_t color, bool main, float width, Shade shade = nullptr);

    struct Part { // of the sheet, in pixels
        int x, y, w, h;
    };
    Model::Picture draw(float scale, bool parchment) const;
    Model::Picture draw(float scale, bool parchment, Part part) const;

private:
    struct Mark {
        Path at;
        std::uint32_t color;
        bool main;
        Shade shade;
        float width, taper, strong; // width 0: a filled shape
    };
    Path byHand(const Path& p) const;

    float w_, h_;
    std::uint32_t seed_;
    std::vector<Mark> marks_;
};

Path circle(Spot c, float r, int sides = 48);
// Part of a circle, from one angle to another (0 to the right, going clockwise).
Path arc(Spot c, float r, float from, float to, int steps = 12);
Path curve(const Path& through, int steps = 8); // smooth, through every point

} // namespace dnd::stamps
