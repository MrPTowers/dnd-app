#pragma once

// What the sea's creatures share (#554).

#include "core/stamp_creature.h"

namespace dnd::stamps {

std::uint32_t blendColor(std::uint32_t a, std::uint32_t b, float t, float light = 1); // from a towards b

// Where something comes out of the water: what is below goes under, with rings around it.
void surface(Creature& c, bool parchment, float x, float y, float r);

// Suckers on one side of a limb (`side`: 1 or -1) from `from` to `to` (0..1).
void suckers(Creature& c, const Limb& limb, float side, float from, float to, const Hide& cup, const Hide& pit);

// Its shadow in the water under it: the picture mirrored below `sea`, flattened and slanted.
void shadowBelow(Model::Picture& p, float sea, float slant, bool parchment);

} // namespace dnd::stamps
