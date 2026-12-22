#include "test_framework.h"

#include "core/map_furniture.h"

#include <set>
#include <string>

namespace {
// How many pixels a drawing changed on a white canvas.
int inked(const dnd::Canvas& c) {
    int n = 0;
    for (std::size_t i = 0; i < c.px.size(); i += 4)
        if (c.px[i] != 255 || c.px[i + 1] != 255 || c.px[i + 2] != 255) ++n;
    return n;
}
} // namespace

TEST(map_furniture_catalog) {
    const auto& kinds = dnd::furnitureKinds();
    CHECK(kinds.size() >= 50);
    std::set<std::string> ids;
    for (const auto& k : kinds) {
        CHECK(ids.insert(k.id).second); // no two the same
        CHECK(k.w >= 1 && k.h >= 1 && k.w <= 3 && k.h <= 3);
        CHECK(dnd::furnitureKind(k.id) == &k);
        // Every kind is drawn, in both looks and every turn, inside its box.
        for (const bool ink : {true, false})
            for (int rot = 0; rot < 4; ++rot) {
                const int px = 40, bw = (rot % 2 ? k.h : k.w) * px, bh = (rot % 2 ? k.w : k.h) * px;
                dnd::Canvas c(bw + 2 * px, bh + 2 * px);
                CHECK(dnd::drawFurniture(c, k.id, px, px, bw, bh, rot, ink, 7));
                CHECK(inked(c) > 20);
                // Nothing drawn far outside the box (a pixel of soft edge allowed).
                int outside = 0;
                for (int y = 0; y < c.h; ++y)
                    for (int x = 0; x < c.w; ++x) {
                        const bool far = x < px - 3 || y < px - 3 || x >= px + bw + 3 || y >= px + bh + 3;
                        const std::uint8_t* p = &c.px[(static_cast<std::size_t>(y) * c.w + x) * 4];
                        if (far && (p[0] != 255 || p[1] != 255 || p[2] != 255)) ++outside;
                    }
                CHECK(outside == 0);
            }
    }
    CHECK(!dnd::furnitureKind("spaceship"));
    dnd::Canvas c(10, 10);
    CHECK(!dnd::drawFurniture(c, "spaceship", 0, 0, 10, 10, 0, true, 1));
    // Sensible defaults: a bookshelf blocks sight and movement, a table only movement, rubble-like things are
    // difficult terrain.
    CHECK(dnd::furnitureKind("bookshelf")->blocksSight && dnd::furnitureKind("bookshelf")->blocksMove);
    CHECK(dnd::furnitureKind("table")->blocksMove && !dnd::furnitureKind("table")->blocksSight);
    CHECK(dnd::furnitureKind("bonepile")->difficult && !dnd::furnitureKind("bonepile")->blocksMove);
}
