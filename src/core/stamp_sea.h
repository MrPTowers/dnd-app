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

Model::Picture whirlpool(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture storm(float scale, bool parchment, std::uint32_t color, int variant);

// stamp_pen_ships.cpp (#556)
Model::Picture stripedBoat(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture ghostShip(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture wreckOnRocks(float scale, bool parchment, std::uint32_t color, int variant);
// stamp_open_sea.cpp (#556)
Model::Picture fogBank(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture seaRocks(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture iceberg(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture paleWhirlpool(float scale, bool parchment, std::uint32_t color, int variant);

} // namespace dnd::stamps
