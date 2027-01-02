#pragma once

// Sea creatures as colored pen drawings (#548): hatched hide, heavy outlines, and a shadow that lies on the water from
// where each part of them comes out of it.

#include "core/stamp_drawn.h"
#include "core/stamp_ranges.h"

#include <functional>
#include <vector>

namespace dnd::stamps {

struct Body { // along a line, `r` thick; its back is to the left of the way it goes
    Path mid;
    std::vector<float> r;
    float low0 = 0, low1 = 0;            // the water's height where it starts and ends
    bool wet0 = false, wet1 = false;     // whether it goes into the water there
    float at(float t) const;             // how thick
    Spot back(float t, float off) const; // `off` in its thickness: 1 on its back, -1 on its belly
    float touches = -1, lowTouch = 0;    // where it lies on the water in between, if it does, and how high that is
    float low(float t) const;
};
Body bodyOf(const Path& through, const std::vector<float>& r, int per = 6);

struct Skin {
    PenColors c;
    Tone other{0, 0, 0}; // what it turns into along the way
    float turns = 0;     // how much of that, at most
    Tone belly{0, 0, 0};
    float bellyWide = 0; // of its thickness
    float pen = 1.5f;    // its outline
    float scales = 1;    // how many marks there are
    float rough = 1;     // how blotchy it is
};

class Beast {
public:
    explicit Beast(Drawn& d) : d_(d) {}
    // All of these are drawn by `finish`, in this order, over the shadows of them all.
    void body(const Body& b, const Skin& s, int salt);
    // A flat part with corners: `low` is the water's height below it, for its shadow.
    void plate(const Path& p, const PenColors& c, float low, int salt, float pen = 1.2f, Spot light = {-0.5f, -0.85f});
    void line(const Path& p, float wide, Tone t, float start = 0.3f, float end = 0.1f);
    void spot(const Path& p, Tone t); // no outline, no shadow
    void ripples(Spot at, float wide, int salt);
    void shadows(bool on) { shadows_ = on; }
    void finish(bool parchment);

private:
    void cast(const Path& p, const std::function<float(std::size_t)>& low);
    Drawn& d_;
    bool shadows_ = true;
    std::vector<Path> shade_;
    std::vector<std::function<void()>> parts_;
};

// Jagged fins along a back, from `a` to `b` of the way.
void fins(Beast& b, const Body& on, float from, float to, int many, float tall, float wide, float lean,
          const PenColors& c, int salt, float off = 0.8f);
// One fin of skin between spines, all along a back.
void web(Beast& b, const Body& on, float from, float to, int many, float tall, float lean, const PenColors& c,
         int salt);
// Cups along one side of an arm (-1 belly, 1 back), `big` of its thickness.
void cups(Beast& b, const Body& on, float from, float to, float side, const PenColors& c, int salt, float big = 0.3f);

} // namespace dnd::stamps
