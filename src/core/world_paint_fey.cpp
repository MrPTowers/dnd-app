// Terrains of the fey and the shadows, in both looks.
#include "core/world_paint_art.h"

namespace dnd::paint {

namespace {

using Mark = Piece::Mark;

// ---- Enchanted forest
Rgb enchantedForestGround(const Spot& s) { return s.base(0x3f7a6c, 0x528f7c, 0.08f); }

// ---- Cursed forest
Rgb deadForestGround(const Spot& s) { return s.base(0x57564f, 0x6b695f, 0.08f); }

// ---- Giant mushrooms
Rgb giantMushroomsGround(const Spot& s) { return s.base(0x5a5348, 0x6e6556, 0.08f); }

// ---- Crystal fields
Rgb crystalFieldsGround(const Spot& s) { return s.base(0x4b4a58, 0x5f5e6e, 0.08f); }

} // namespace

const Art kEnchantedForest = [] {
    Art a;
    a.ground = enchantedForestGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kDeadForest = [] {
    Art a;
    a.ground = deadForestGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kGiantMushrooms = [] {
    Art a;
    a.ground = giantMushroomsGround;
    a.tint = 0xc9c39a;
    return a;
}();
const Art kCrystalFields = [] {
    Art a;
    a.ground = crystalFieldsGround;
    a.tint = 0xc9c39a;
    return a;
}();

} // namespace dnd::paint
