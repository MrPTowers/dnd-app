#pragma once

// What nature's stamps share between their files (#261).

#include "core/stamp_model.h"

namespace dnd::stamps {

void mountain(Model& m, std::uint32_t color, int variant);
void greatPeak(Model& m, std::uint32_t color, int variant);
void volcano(Model& m, std::uint32_t color, int variant);
void hill(Model& m, std::uint32_t color, int variant);
void crater(Model& m, std::uint32_t color, int variant);

} // namespace dnd::stamps
