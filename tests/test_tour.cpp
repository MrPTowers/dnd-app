#include "core/tour.h"
#include "test_framework.h"

using dnd::TourRect;

TEST(tour_bubble_goes_beside_what_its_about_and_stays_on_the_screen) {
    const TourRect screen{0, 0, 1000, 700};
    // A sidebar: to its right. Buttons at the top right: under them, not past the edge.
    const TourRect side = dnd::placeTourBubble({0, 40, 200, 700}, 300, 150, screen, 10);
    CHECK(side.x0 == 210);
    const TourRect bar = dnd::placeTourBubble({300, 5, 995, 40}, 300, 150, screen, 10);
    CHECK(bar.y0 == 50);
    CHECK(bar.x1 <= 990);
    for (const TourRect& target : {TourRect{0, 0, 40, 30}, TourRect{960, 660, 1000, 700}, TourRect{400, 300, 600, 400},
                                   TourRect{0, 0, 1000, 700}, TourRect{0, 650, 1000, 700}}) {
        const TourRect r = dnd::placeTourBubble(target, 300, 150, screen, 10);
        CHECK(r.x0 >= 0 && r.y0 >= 0 && r.x1 <= 1000 && r.y1 <= 700);
        if (target.width() < 1000 || target.height() < 700) CHECK(!r.overlaps(target));
    }
}
