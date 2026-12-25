#pragma once

// The pen that draws the map maker's stamps (#261). Each stamp is one drawing in both looks: on a painted map its
// shapes have color, shade and light; in ink they are paper with an outline, and shade becomes hatching.

#include "core/world_paint_piece.h"

#include <cstdint>
#include <vector>

namespace dnd::stamps {

struct P {
    float x, y;
};
using Path = std::vector<P>;

// A smooth line through the points, closed into a loop or open.
Path curve(const Path& through, bool closed = false);
Path box(float x, float y, float w, float h);
Path oval(float x, float y, float rx, float ry);
Path operator+(Path a, const Path& b); // one after the other
Path reversed(Path p);
Path mirrored(Path p, float x); // at the upright line there
Path moved(Path p, float dx, float dy, float scale = 1);
// A band along a line, `from` wide at its start and `to` at its end.
Path ribbon(const Path& along, float from, float to);

class Pen {
public:
    // A drawing `w` x `h` units large, `scale` pixels a unit.
    Pen(float w, float h, float scale, bool ink, std::uint32_t seed);

    bool ink() const { return ink_; }
    float chance(int n) const { return paint::unitOf(paint::hashOf(seed_, n, 77)); } // 0..1, the same every time

    // A closed shape: its color and an outline (0 = none). What follows (shade, light, grain) stays inside it.
    // In the stamp's main color, `main` gives parchment a wash of it.
    void shape(const Path& p, std::uint32_t color, float outline = 1.0f, bool main = false);
    void hole(const Path& p);                        // a door, a window, a cave: dark in both looks
    void inside(const Path& p);                      // what follows stays in this shape, without drawing it
    void shade(const Path& p, float amount = 0.35f); // in ink: hatching
    void light(const Path& p, float amount = 0.3f);  // painted only
    void tone(const Path& p, std::uint32_t color, float amount = 1, bool main = false); // a colored part
    void grain(float amount, float size);                                               // painted only: uneven color
    void fade(float y0, float y1, float amount); // painted only: darker towards y1

    // A pen stroke, thinner at its ends by `taper` (0..1). In ink it's always ink.
    void line(const Path& p, float width, std::uint32_t color = kPen, float taper = 0, bool clipped = false);
    void shadow(float x, float y, float rx, float ry, float amount = 0.35f); // on the ground, painted only
    // The bottom melts into the ground, from y0 to y1.
    void melt(float y0, float y1);

    std::vector<std::uint8_t> finish() const; // RGBA, not premultiplied
    int width() const { return outW_; }
    int height() const { return outH_; }

    static constexpr std::uint32_t kPen = 0x2b221c;
    float wash = 0.3f; // how strong the main color is on parchment

private:
    using Mask = std::vector<float>;
    struct Span {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0; // the part of a mask that isn't empty
    };
    Span cover(const Path& p, Mask& out) const;
    void lay(std::size_t i, std::uint32_t color, float a);

    static constexpr int kFine = 3; // samples across a pixel
    int outW_, outH_, w_, h_;
    float k_; // samples a unit
    bool ink_;
    std::uint32_t seed_;
    std::vector<float> rgba_; // premultiplied
    Mask clip_;
};

} // namespace dnd::stamps
