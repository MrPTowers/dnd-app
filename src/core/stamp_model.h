#pragma once

// Stamps as small solid models (#261): seen from above at a corner, then painted with brush and ink. The same model
// gives both looks: earthy paint, or sepia for a parchment map.

#include "core/map_weather.h"

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace dnd::stamps {

struct V {
    float x, y, z;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float f) { return {a.x * f, a.y * f, a.z * f}; }
float dot(V a, V b);
V cross(V a, V b);
V unit(V a);
using Line = std::vector<V>;

// A smooth line through the points.
Line bend(const Line& through, int steps = 8);

enum class Stuff { Plain, Stone, Plaster, Tiles, Thatch, Wood, Cloth, Rock, Skin, Web, Leaf, Dark, Water };

inline constexpr std::uint32_t kDoorWood = 0x5e3d25;
inline constexpr std::uint32_t kPane = 0x3a2c20; // a window, dark by day and lit at night (#264)

struct Paint {
    Stuff stuff = Stuff::Plain;
    std::uint32_t color = 0x808080;
    bool main = false; // the stamp's main color, which the user can change
    float glow = 0;    // how strongly it shines by itself, in its color (#264)
};

// x goes right and towards the viewer, y left and towards the viewer, z up. 100 units is about a stamp's width.
class Model {
public:
    struct Box {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    explicit Model(std::uint32_t seed) : seed_(seed) {}

    // What follows is placed there, turned by `turn` radians around the upright and resized.
    void at(V where, float turn = 0, float scale = 1);
    // What follows is one part, inked around its edge, until the next call.
    void part() { ++part_; }

    void face(const Line& flat, Paint p); // a flat shape with its corners in order; `u` runs along the first side
    void box(V corner, V size, Paint p);
    void block(V corner, V size, float in, Paint p); // narrower at the top by `in` on each side
    void gable(V corner, V size, float roof, float over, Paint wall, Paint top); // a house, its ridge along x
    void drum(V foot, float r0, float r1, float h, Paint p, int sides = 20, bool lid = true);
    void cone(V foot, float r, float h, Paint p, int sides = 20) { drum(foot, r, 0.01f, h, p, sides, false); }
    void teeth(V corner, V size, float w, float h, Paint p); // battlements around the top of a box
    void ringTeeth(V foot, float r, int n, float h, Paint p);
    void tube(const Line& along, const std::vector<float>& radius, Paint p, float flat = 1);
    void ball(V c, V r, Paint p, float rough = 0);
    // A sheet of rows of points, all the same length. `sharp` keeps each piece flat.
    void sheet(const std::vector<Line>& rows, Paint p, bool sharp = false);
    void ink(const Line& along, float width, float taper = 0.6f, std::uint32_t color = 0); // a pen stroke, hidden
                                                                                           // behind solid parts
    // Heat in what's below: up to 0.4 light falls on it, from there on it glows by itself, 1 the hottest.
    void glow(std::function<float(V)> heat, std::uint32_t color) { heat_ = std::move(heat), hot_ = color; }
    float chance(int n) const;
    struct Door {
        V top, out; // the middle of its upper edge, and which way it looks
    };
    std::vector<Door> doors() const;
    bool lit = false, fromAbove = false; // built for the night, or to be seen from straight above

    struct Picture {
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba; // not premultiplied
        float left = 0, top = 0;        // its top left corner, in units from the model's (0, 0, 0)
    };
    struct Finish {
        bool parchment = false;
        float melt = 0;     // the foot fades into the ground over this height
        float ground = 1;   // how strong the shade on the ground is
        float line = 1;     // how thick the ink is
        float deep = 0;     // in water: what lies below 0 still shows, fainter down to this depth
        float detail = 1;   // how many lines and flecks are on the surfaces: less for small, simple pieces
        float margin = 7;   // room around the model, for its shade on the ground
        bool above = false; // seen from straight above instead of at a corner (#263)
        float square = 0;   // nothing outside this far from the middle, so pieces that join have open ends; 0: no limit
        float turn = 0;     // the whole model around the upright, before it's looked at; the light stays where it is
        Weather weather = Weather::Plain;
        // Not the picture but its light, for the night: what shines, or what falls on the ground right beside that.
        enum class Light { No, Shining, Falling } light = Light::No;
        float windows = 0.72f; // how many are lit
        float squareTurn = 0;  // set while drawing: how far the square is turned
    };
    Picture draw(float scale, const Finish& f) const;
    Box bounds(const Finish& f) const; // what `draw` would fill, in units from the model's (0, 0, 0)
    Box plan() const;                  // the ground it stands on or over, x and y as the model's own
    // Where a place in the model is on the picture, in units from the model's (0, 0, 0): right and down.
    static std::pair<float, float> onPicture(V a, bool above);

private:
    struct Corner {
        V at, n;
        float u, v;
    };
    struct Tri {
        Corner c[3];
        Paint paint;
        int part;
    };
    struct Stroke {
        Line at;
        float width, taper;
        std::uint32_t color;
    };
    V place(V a) const;
    Model turned(float by) const;
    void tri(Corner a, Corner b, Corner c, Paint p, bool smooth);

    std::uint32_t seed_;
    int part_ = 1;
    V at_{0, 0, 0};
    float cos_ = 1, sin_ = 0, scale_ = 1;
    std::vector<Tri> tris_;
    std::vector<Stroke> strokes_;
    std::function<float(V)> heat_;
    std::uint32_t hot_ = 0;
};

} // namespace dnd::stamps
