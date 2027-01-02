#pragma once

// Stamps drawn like a colored pen drawing (#548): faces with soft color and fine specks, lines in a dark tone of the
// thing's own color, and a foot that fades into the ground. In units, 100 is about a stamp's width; y goes down.

#include "core/stamp_flat.h"
#include "core/stamp_sheet.h"

#include <functional>
#include <utility>
#include <vector>

namespace dnd::stamps {

struct Ink { // a spot's color and how solid it is
    Tone tone{0, 0, 0};
    float solid = 1;
};

// How far a spot is from a line, and how far along it (0..1) the nearest place is.
struct Near {
    float far = 1e9f, along = 0;
};
Near nearest(const Path& line, float x, float y);

Spot spotAlong(const Path& line, float t); // t: 0..1

// A thing's color in the light and the shade, and of the lines on it.
struct PenColors {
    Tone pale, main, dark, line;
};
PenColors penColors(std::uint32_t color, std::uint32_t light); // `light` is mixed into the lit side

class Drawn {
public:
    Drawn(float wide, float tall, float scale, std::uint32_t seed);

    using Brush = std::function<Ink(float x, float y)>;
    void fill(const Path& around, const Brush& brush);
    void fill(const Path& around, Tone tone) {
        fill(around, [tone](float, float) { return Ink{tone, 1}; });
    }
    // A pen line as wide as `width` in its middle. `start` and `end` are how wide it is at its ends, of that.
    void line(const Path& along, float width, Tone tone, float start = 1, float end = 0.15f, float strong = 1);
    // What is drawn so far fades: `solid` gives how much of it stays at a spot.
    void fade(const std::function<float(float x, float y)>& solid);

    float chance(int n) const;                  // 0..1, the same each time
    float speck(float x, float y, int n) const; // 0..1, fine grains

    Model::Picture finish(bool parchment, std::uint32_t main) const;

private:
    void lay(std::size_t at, Tone tone, float solid);

    float k_;
    int w_, h_; // in fine spots, `kFine` to a pixel
    std::uint32_t seed_;
    std::vector<float> rgba_; // premultiplied
    std::vector<float> cover_;
};

} // namespace dnd::stamps
