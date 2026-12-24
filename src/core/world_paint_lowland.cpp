// Terrains of the lowlands and coasts, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- Flower meadow
Rgb flowerMeadowGround(const Spot& s) { return s.base(0x779a4a, 0x95b35c, 0.08f); }

// ---- Beach and dunes
Rgb beachGround(const Spot& s) { return s.base(0xd3bf8a, 0xe4d3a2, 0.08f); }

// ---- Mangrove
Rgb mangroveGround(const Spot& s) { return s.base(0x4c6b48, 0x5f7f54, 0.08f); }

// ---- Salt flats
Rgb saltFlatsGround(const Spot& s) { return s.base(0xd9d6c8, 0xeeebdf, 0.08f); }

} // namespace

const Art kFlowerMeadow = [] {
    Art a;
    a.ground = flowerMeadowGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kBeach = [] {
    Art a;
    a.ground = beachGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kMangrove = [] {
    Art a;
    a.ground = mangroveGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kSaltFlats = [] {
    Art a;
    a.ground = saltFlatsGround;
    a.tint = 0xc9c39a;
    return a;
}();

} // namespace dnd::paint
