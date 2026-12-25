#pragma once

// What the sea's stamps share between their files (#261).

#include "core/stamp_model.h"

namespace dnd::stamps {

inline constexpr std::uint32_t kFoam = 0xeef5f0, kRipple = 0xc4dcda;

void sailingShip(Model& m, std::uint32_t color, int variant);
void warship(Model& m, std::uint32_t color, int variant);
void rowingBoat(Model& m, std::uint32_t color, int variant);
void shipwreck(Model& m, std::uint32_t color, int variant);

// Rings of foam on the water around something, in front of it.
void ripples(Model& m, V middle, float wide, float deep, int rings);

// `top` over `under`, its upper left corner there.
void over(Model::Picture& under, const Model::Picture& top, int left, int up);

Model::Picture whirlpool(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture storm(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture seaSerpent(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture kraken(float scale, bool parchment, std::uint32_t color, int variant);

} // namespace dnd::stamps
