#pragma once

// Places for the maps of a whole realm (#555), as models.

#include "core/stamp_model.h"

namespace dnd::stamps {

void walledTown(Model& m, std::uint32_t color, int variant);
void palisadeTown(Model& m, std::uint32_t color, int variant);
void spireCastle(Model& m, std::uint32_t color, int variant);
void darkCastle(Model& m, std::uint32_t color, int variant);
void bogVillage(Model& m, std::uint32_t color, int variant);
void hutVillage(Model& m, std::uint32_t color, int variant);
void openCrater(Model& m, std::uint32_t color, int variant);
void domedTown(Model& m, std::uint32_t color, int variant);
void loggingTown(Model& m, std::uint32_t color, int variant);
void paleTower(Model& m, std::uint32_t color, int variant);
// stamp_lost.cpp
void jungleRuins(Model& m, std::uint32_t color, int variant);
void lostCity(Model& m, std::uint32_t color, int variant);
void dragonBones(Model& m, std::uint32_t color, int variant);

} // namespace dnd::stamps
