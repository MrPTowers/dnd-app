#pragma once

namespace dnd {

struct TourRect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;

    float width() const { return x1 - x0; }
    float height() const { return y1 - y0; }
    bool overlaps(const TourRect& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
};

// Where the tour's bubble goes: beside what it's about (right, left, below, above; the first with room), kept on the
// screen. With room on no side it goes at the bottom, over it.
TourRect placeTourBubble(const TourRect& target, float width, float height, const TourRect& screen, float gap);

} // namespace dnd
