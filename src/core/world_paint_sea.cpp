// The sea: shallow, deep and overgrown, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- Shallows
Rgb shallowsGround(const Spot& s) { return s.base(0x4f9ea8, 0x7cc0b8, 0.08f); }

// ---- Deep ocean
Rgb deepOceanGround(const Spot& s) { return s.base(0x1c3e58, 0x24496a, 0.08f); }

// ---- Coral reef
Rgb coralReefGround(const Spot& s) { return s.base(0x4f97a0, 0x6fb0ac, 0.08f); }

// ---- Kelp forest
Rgb kelpForestGround(const Spot& s) { return s.base(0x2b5a5a, 0x37695f, 0.08f); }

} // namespace

const Art kShallows = [] {
    Art a;
    a.ground = shallowsGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kDeepOcean = [] {
    Art a;
    a.ground = deepOceanGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kCoralReef = [] {
    Art a;
    a.ground = coralReefGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kKelpForest = [] {
    Art a;
    a.ground = kelpForestGround;
    a.tint = 0x9fb3ab;
    return a;
}();

} // namespace dnd::paint
