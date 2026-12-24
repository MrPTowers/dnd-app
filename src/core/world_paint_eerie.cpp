// The sea where it is strange, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- Ship graveyard
Rgb shipGraveyardGround(const Spot& s) { return s.base(0x3a5a5e, 0x496a6a, 0.08f); }

// ---- Cursed sea
Rgb cursedSeaGround(const Spot& s) { return s.base(0x1f3a36, 0x2a4a42, 0.08f); }

// ---- Glowing sea
Rgb glowingSeaGround(const Spot& s) { return s.base(0x16384e, 0x1f4a60, 0.08f); }

// ---- Boiling sea
Rgb boilingSeaGround(const Spot& s) { return s.base(0x35545e, 0x466872, 0.08f); }

} // namespace

const Art kShipGraveyard = [] {
    Art a;
    a.ground = shipGraveyardGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kCursedSea = [] {
    Art a;
    a.ground = cursedSeaGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kGlowingSea = [] {
    Art a;
    a.ground = glowingSeaGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kBoilingSea = [] {
    Art a;
    a.ground = boilingSeaGround;
    a.tint = 0x9fb3ab;
    return a;
}();

} // namespace dnd::paint
