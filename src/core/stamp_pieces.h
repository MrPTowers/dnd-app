#pragma once

// Pieces share this between their files (#261).

#include "core/stamp_model.h"

namespace dnd::stamps {

void pieceHouse(Model& m, std::uint32_t color, int variant);
void pieceTower(Model& m, std::uint32_t color, int variant);
void pieceWall(Model& m, std::uint32_t color, int variant);
void pieceGate(Model& m, std::uint32_t color, int variant);
void pieceBridge(Model& m, std::uint32_t color, int variant);
void piecePier(Model& m, std::uint32_t color, int variant);

} // namespace dnd::stamps
