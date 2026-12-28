#pragma once

// Parts that the buildings of city maps share (#263). Inside the stamps' own files only.

#include "core/stamp_parts.h"
#include "core/stamps.h"

#include <vector>

namespace dnd::stamps {

inline constexpr Paint kGlass{Stuff::Dark, 0x3a2c20}, kDoor{Stuff::Wood, 0x5e3d25}, kCream{Stuff::Cloth, 0xe3d3ac},
    kWater{Stuff::Plain, 0x5d97ab}, kIron{Stuff::Plain, 0x4a4643};

enum Side { Front, Right, Back, Left };
// An opening on a wall that is `off` from the middle, seen from any side.
void hole(Model& m, Side side, float off, float along, float z, float w, float h, bool round, Paint p = kGlass);
void chimney(Model& m, float x, float y, float top, float wide = 2.2f);
void barrels(Model& m, float x, float y);
void post(Model& m, float x, float y, float h, float wide = 1.2f);
// A roof sloping down from a wall, toward +y: from `z0` at y0 to `z1` at y1.
void lean(Model& m, float x0, float x1, float y0, float z0, float y1, float z1, Paint p);
// A board on an arm, sticking out from a wall at (x, y) toward +y.
void sign(Model& m, float x, float y, float z, Paint p);
// A striped awning over a shop's front.
void awning(Model& m, float x0, float x1, float y, float z, Paint p);
void fence(Model& m, V from, V to);

void hip(Model& m, float x, float y, float z, float tall, Paint p); // a roof that slopes on all four sides
// A wooden wheel standing along y, its left side at `x` and its middle at `z`.
void wheel(Model& m, float x, float z, float r, float wide, int spokes, float turn);

struct Body {
    float wide, deep, tall, roof;
    bool gable = false; // its gable looks at the street, not its long side
    float upper = 0;    // another floor, a little wider and with beams
    Paint low = kPlaster;
    bool door = true;
};
// A house around `at`, its front to +y; returns how high its ridge is. The model stays placed at `at`.
float body(Model& m, V at, const Body& b, Paint roof, float turn = 0);

// The groups, each in its own file.
const std::vector<Stamp>& cityTrade();
const std::vector<Stamp>& cityRule();
const std::vector<Stamp>& cityHarbor();
const std::vector<Stamp>& cityOpen();

} // namespace dnd::stamps
