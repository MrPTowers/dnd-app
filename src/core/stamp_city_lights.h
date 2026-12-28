#pragma once

// Street lights of city maps (#264): ordinary ones and magical ones. By day they stand there unlit.

#include "core/stamps.h"

namespace dnd::stamps {

// Lamp, torch, fire basket, floating light, crystals, rune stone, everburning flame. The color is that of its light.
const std::vector<Stamp>& cityLights();
inline constexpr std::uint32_t kFireLight = 0xffc866; // of fires, candles and lanterns
// A lantern beside each door of a building that's built.
void doorLanterns(Model& m, std::uint32_t light);

} // namespace dnd::stamps
