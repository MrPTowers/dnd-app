#pragma once

// Furniture on generated maps (#517): the catalog of pieces (size, what they do in play by default) and their
// drawings in both looks, ink on parchment and painted color.

#include "core/map_canvas.h"

#include <string>
#include <vector>

namespace dnd {

struct FurnitureKind {
    const char* id;   // "bookshelf"
    const char* name; // "Bookshelf"
    int w, h;         // squares, unrotated
    // In play (#519), the defaults; each piece can change them.
    bool blocksMove, blocksSight, difficult;
};

// Every kind, in palette order.
const std::vector<FurnitureKind>& furnitureKinds();
const FurnitureKind* furnitureKind(const std::string& id); // nullptr when unknown

// Draws a piece whose box on the picture is (x, y, w, h) in pixels, already rotated `rot` quarter turns clockwise
// (so w and h are swapped for odd turns). False when `kind` isn't in the catalog.
bool drawFurniture(Canvas& c, const std::string& kind, double x, double y, double w, double h, int rot, bool ink,
                   std::uint32_t seed);

} // namespace dnd
