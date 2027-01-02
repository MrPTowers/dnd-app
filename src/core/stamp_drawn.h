#pragma once

// Stamps drawn like a colored pen drawing (#548): faces with soft color and fine specks, lines in a dark tone of the
// thing's own color, and a foot that fades into the ground. In units, 100 is about a stamp's width; y goes down.

#include "core/stamp_dress.h"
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
    Drawn(float wide, float tall, float scale, std::uint32_t seed, const Dress& dress = {});

    using Brush = std::function<Ink(float x, float y)>;
    void fill(const Path& around, const Brush& brush);
    void fill(const Path& around, Tone tone) {
        fill(around, [tone](float, float) { return Ink{tone, 1}; });
    }
    // A pen line as wide as `width` in its middle. `start` and `end` are how wide it is at its ends, of that.
    void line(const Path& along, float width, Tone tone, float start = 1, float end = 0.15f, float strong = 1);
    // Shapes in one tone that doesn't get deeper where they overlap.
    void shade(const std::vector<Path>& all, Tone tone, float strong);
    // What is drawn so far fades: `solid` gives how much of it stays at a spot.
    void fade(const std::function<float(float x, float y)>& solid);

    // A spot in this weather: `up` is how much of it lies open to the sky (0..1), `light` how lit it is.
    Tone weathered(Tone t, float up, float light, float x, float y) const;
    void cap(const Path& edge, float width); // snow on top of something, in winter
    bool winter() const { return dress_.weather == Weather::Winter; }
    bool onlyLight() const { return dress_.light != Model::Finish::Light::No; }
    bool lit(int n) const { return chance(9000 + n) < dress_.windows; } // whether a window is, at night
    // Only in the picture of its light: something that shines, and what falls from it on the ground around `at`.
    void shine(const Path& around, Tone tone);
    void pool(Spot at, float reach, Tone tone, float strong);

    float chance(int n) const;                  // 0..1, the same each time
    float speck(float x, float y, int n) const; // 0..1, fine grains

    Model::Picture finish(bool parchment, std::uint32_t main) const;

private:
    void lay(std::size_t at, Tone tone, float solid);
    void scan(const Path& path, const std::function<void(int y, int from, int to)>& row) const;

    float k_;
    int w_, h_; // in fine spots, `kFine` to a pixel
    std::uint32_t seed_;
    Dress dress_;
    bool shining_ = false;
    std::vector<float> rgba_; // premultiplied
    std::vector<float> cover_;
};

} // namespace dnd::stamps
