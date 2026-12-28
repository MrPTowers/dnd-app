#pragma once

// A map's decoration that follows the map itself (#261): the scale bar and the border.

#include "core/stamp_sheet.h"

#include <string>

namespace dnd::stamps {

struct ScaleBar {
    double each = 0; // distance of one part, in the map's own unit; 0 when the map has no scale
    int parts = 0;
    double pixels = 0; // how long all of it is on the map
};
// The longest bar of round numbers that fits in `room` pixels.
ScaleBar scaleBarFor(double unitsPerPixel, double room);
// `length` in the sheet's units, without its ends. Numbers are written over it by the map's labels.
Sheet scaleBar(float length, int parts, std::uint32_t color, int style);

// Where text goes: the middle of a banner's band, and the free part of a scroll.
float bannerMiddle(int variant, float x);
struct Paper {
    float wide, tall;
};
Paper scrollPaper(int variant);

// The parchment behind a city map's list of numbers.
Sheet listPanel(float wide, float tall);

constexpr int kBorders = 3;
constexpr float kBorderWide = 7; // in the sheet's units
Sheet mapBorder(float wide, float tall, std::uint32_t color, int style);

} // namespace dnd::stamps
