#pragma once

// Sea creatures and a dragon (#554) as colored pen drawings (#548).

#include "core/stamp_model.h"

namespace dnd::stamps {

// stamp_serpents.cpp
Model::Picture hornedSerpent(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture finnedSerpent(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture greatSerpent(float scale, bool parchment, std::uint32_t color, int variant);
// stamp_arms.cpp
Model::Picture octopus(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture tentacles(float scale, bool parchment, std::uint32_t color, int variant);
// stamp_dragons.cpp
Model::Picture flyingDragon(float scale, bool parchment, std::uint32_t color, int variant);

} // namespace dnd::stamps
