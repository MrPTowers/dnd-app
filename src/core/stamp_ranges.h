#pragma once

// Nature's stamps that are pen drawings (#548), by file.

#include "core/stamp_drawn.h"

namespace dnd::stamps {

// A peak with its ribs; what the mountains, crags and spires are made of.
struct Mount {
    float x, foot, high; // where its peak stands over, its foot's height on the picture, and how high it is
    float left, right;   // how far its foot reaches
    float lean = 0;      // where the ridge comes down, of its height
    int ribs = 6;
    float jag = 1;       // how broken its lines are
    float fade = 0.68f;  // from where on a rib its foot fades
    float flare = 1.28f; // how much flatter it gets toward its foot: 1 straight, 2 and more a spire on a wide foot
    float pen = 1;       // how thick its lines are
};
void mount(Drawn& d, const Mount& m, const PenColors& c, int salt);

// stamp_ranges.cpp
Model::Picture tawnyMountain(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture cragPeaks(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture canyonRocks(float scale, bool parchment, std::uint32_t color, int variant);
// stamp_desert.cpp
Model::Picture spires(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture rockArch(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture dunes(float scale, bool parchment, std::uint32_t color, int variant);
Model::Picture caveMouth(float scale, bool parchment, std::uint32_t color, int variant);

} // namespace dnd::stamps
