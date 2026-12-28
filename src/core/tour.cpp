#include "core/tour.h"

#include <algorithm>
#include <initializer_list>

namespace dnd {

TourRect placeTourBubble(const TourRect& target, float width, float height, const TourRect& screen, float gap) {
    const auto onScreen = [&](float x, float y) {
        x = std::max(screen.x0 + gap, std::min(x, screen.x1 - gap - width));
        y = std::max(screen.y0 + gap, std::min(y, screen.y1 - gap - height));
        return TourRect{x, y, x + width, y + height};
    };
    const float midX = (target.x0 + target.x1 - width) * 0.5f, midY = (target.y0 + target.y1 - height) * 0.5f;
    for (const TourRect& r : {onScreen(target.x1 + gap, midY), onScreen(target.x0 - gap - width, midY),
                              onScreen(midX, target.y1 + gap), onScreen(midX, target.y0 - gap - height)})
        if (!r.overlaps(target)) return r;
    return onScreen(midX, screen.y1);
}

} // namespace dnd
