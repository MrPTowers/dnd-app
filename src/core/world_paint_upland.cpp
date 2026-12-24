// Terrains of the heights and the north, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- Snowy mountains
Rgb snowyMountainsGround(const Spot& s) { return s.base(0xdfe5ec, 0xf2f5f8, 0.08f); }

// ---- Snowy forest
Rgb snowyForestGround(const Spot& s) { return s.base(0xdfe5ec, 0xf2f5f8, 0.08f); }

// ---- Autumn forest
Rgb autumnForestGround(const Spot& s) { return s.base(0x7d7a3c, 0x95904a, 0.08f); }

// ---- Rocky steppe
Rgb steppeGround(const Spot& s) { return s.base(0x9a9558, 0xb1aa6c, 0.08f); }

} // namespace

const Art kSnowyMountains = [] {
    Art a;
    a.ground = snowyMountainsGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kSnowyForest = [] {
    Art a;
    a.ground = snowyForestGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kAutumnForest = [] {
    Art a;
    a.ground = autumnForestGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kSteppe = [] {
    Art a;
    a.ground = steppeGround;
    a.tint = 0xc9c39a;
    return a;
}();

} // namespace dnd::paint
