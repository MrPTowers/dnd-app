// The sea where it is dangerous, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- Rocky shoals
Rgb rockyShoalsGround(const Spot& s) { return s.base(0x3a6a80, 0x4b7d90, 0.08f); }

// ---- Pack ice
Rgb packIceGround(const Spot& s) { return s.base(0x3b6f8c, 0x4d829c, 0.08f); }

// ---- Stormy sea
Rgb stormySeaGround(const Spot& s) { return s.base(0x24465c, 0x30566c, 0.08f); }

// ---- Whirlpools
Rgb whirlpoolsGround(const Spot& s) { return s.base(0x27526e, 0x356a86, 0.08f); }

} // namespace

const Art kRockyShoals = [] {
    Art a;
    a.ground = rockyShoalsGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kPackIce = [] {
    Art a;
    a.ground = packIceGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kStormySea = [] {
    Art a;
    a.ground = stormySeaGround;
    a.tint = 0x9fb3ab;
    return a;
}();
const Art kWhirlpools = [] {
    Art a;
    a.ground = whirlpoolsGround;
    a.tint = 0x9fb3ab;
    return a;
}();

} // namespace dnd::paint
