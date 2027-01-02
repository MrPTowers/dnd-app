#pragma once

// What the pen-drawn ships and towns are built of (#548): torn planks, masts, houses, towers, walls and rocks.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"

#include <vector>

namespace dnd::stamps {

PenColors inkOf(Tone main, Tone pale, Tone line);

class PenKit {
public:
    PenKit(Drawn& d, Tone line) : d_(d), line_(line) {}

    // A flat piece with an outline; `up` is how much of it lies open to the sky, for snow. `light` 0.5 is its own
    // color; its strokes run along `grain` (radians).
    void face(const Path& p, const PenColors& c, float light, float grain = 0.4f, float pen = 1.2f, float up = 0);
    void stroke(const Path& p, float wide, float start = 0.5f, float end = 0.2f, float strong = 1);
    // Boards between two lines that go the same way. `torn0` and `torn1`: how unevenly they end there, of their length.
    void boards(const Path& top, const Path& low, int many, const PenColors& c, float light, float torn0, float torn1);
    void pole(Spot a, Spot b, float wide, const PenColors& c);
    void rope(Spot a, Spot b, float sag);
    void rock(Spot foot, float wide, float high);
    void waves(Spot at, float wide, int many = 4); // dark ripples around something at a waterline

    struct House {
        float wide = 10, long_ = 15, high = 7, roof = 7;
        bool mirrored = false; // its gable to the right
        int windows = 2;
    };
    void house(Spot corner, const House& h, const PenColors& roof, const PenColors& wall); // `corner`: the nearest one
    struct Tower {
        float wide = 8, high = 24, roof = 10; // without a roof it has battlements
        bool flag = false, square = false;
        float lean = 0;
    };
    void tower(Spot foot, const Tower& t, const PenColors& roof, const PenColors& wall);
    void dome(Spot foot, float wide, float high, const PenColors& c, const PenColors& wall, float walls);
    void wall(Spot a, Spot b, float high, const PenColors& c, float light, bool stakes = false);
    bool window(Spot at, float wide, float high); // says whether it's lit
    bool pane(const Path& around, Tone tone);     // a window of any shape
    void gate(Spot at, float wide, float high);   // never lit
    void flame(const Path& around, const PenColors& c);
    void shade(Spot at, float wide, float tall, float strong = 0.45f); // on the ground

    int next() { return salt_ += 37; }
    Tone line() const { return line_; }

private:
    Drawn& d_;
    Tone line_;
    int salt_ = 1, panes_ = 0;
};

} // namespace dnd::stamps
