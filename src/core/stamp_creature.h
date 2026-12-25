#pragma once

// Creatures for stamps (#261), drawn from the side like in an old book of beasts: limbs that grow out of the body
// without seams, soft shade, and thin lines in a dark tone of the animal's own color.

#include "core/stamp_model.h"

namespace dnd::stamps {

struct Dab { // a spot of a limb: where, and how thick there
    float x, y, r;
};
using Limb = std::vector<Dab>; // a line of dabs, joined smoothly

struct Hide {
    std::uint32_t color = 0x808080;
    bool main = false;       // the stamp's main color
    std::uint32_t belly = 0; // a paler underside with plates, below the first limb's middle
    float dim = 1;           // darker for what is on the far side
    float line = 1;          // how thick its outline is; 0 for none
    float hair = 0;          // how strongly the brush shows
};

class Creature {
public:
    Creature(float w, float h, float scale, bool parchment, std::uint32_t seed); // units; y goes down

    // Limbs melted into one shape. Where it meets what is already drawn, at `roots`, it has no edge.
    void flesh(const std::vector<Limb>& limbs, float melt, const Hide& hide, const std::vector<Dab>& roots = {});
    // A wing's skin between two bones, scalloped at the far edge by `cut` (0..1).
    void web(const Limb& a, const Limb& b, float cut, const Hide& hide);
    void ink(const Limb& along, const Hide& hide, float strength = 1); // a line, as thick as its dabs
    // What is drawn so far goes into the water there: below that spot, `r` to either side, it only shows faintly.
    void sink(const Dab& at);
    Model::Picture finish() const;

private:
    struct Rgb {
        float r, g, b;
    };
    Rgb tone(const Hide& h, std::uint32_t color, float value) const; // a color in this light, for this look
    Rgb line(const Hide& h) const;
    void lay(std::size_t i, Rgb c, float a);

    int outW_, outH_, w_, h_;
    float k_;
    bool parchment_;
    std::uint32_t seed_;
    std::vector<float> rgba_; // premultiplied
};

// The points of a limb, close together along a smooth curve.
Limb smooth(const Limb& through, int steps = 8);

} // namespace dnd::stamps
