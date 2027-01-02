#pragma once

// Places for the maps of a whole realm (#555). All but the bones are pen drawings (#548).

#include "core/stamp_dress.h"

namespace dnd::stamps {

// stamp_pen_towns.cpp
Model::Picture walledTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture towerCity(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture palisadeTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture spireCastle(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture darkCastle(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture domedTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture paleTower(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
// stamp_pen_villages.cpp
Model::Picture hamlet(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture farmstead(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture bogVillage(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture hutVillage(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture loggingTown(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
Model::Picture openCrater(float scale, bool parchment, std::uint32_t color, int variant, const Dress& dress);
// stamp_lost.cpp
void dragonBones(Model& m, std::uint32_t color, int variant);

} // namespace dnd::stamps
