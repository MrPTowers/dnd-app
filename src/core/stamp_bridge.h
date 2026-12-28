#pragma once

// The bridges a city map builds by itself where a street crosses water (#263), as solid as the stamps beside them.

#include "core/stamp_model.h"

namespace dnd::stamps {

struct StreetBridge {
    float dx = 1, dy = 0;       // the street's direction on the picture
    float reach = 10, half = 5; // to each end, and to each side of the street, in units
    bool stone = true;          // else of wood
    bool above = false, parchment = false;
    Weather weather = Weather::Plain;
};
// How far it may reach past its street on the picture, in units.
inline constexpr float kBridgeRoom = 16;
Model::Picture drawStreetBridge(const StreetBridge& b, float scale);

} // namespace dnd::stamps
