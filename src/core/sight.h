#pragma once

// Line of sight and lighting on the battle map (#503): what a token can see, square by square, through walls and
// doors, in the map's ambient light, the map's lights, carried lights and darkvision.

#include "core/battle_map.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dnd {

struct SightSegment {
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
};
// What blocks sight, in squares: walls, closed doors, and secret doors (open or not: a secret door looks like wall
// until the DM reveals it).
std::vector<SightSegment> sightBlockers(const BattleMap& map);
// Whether the straight line from (x1, y1) to (x2, y2) crosses a blocker.
bool lineBlocked(const std::vector<SightSegment>& blockers, double x1, double y1, double x2, double y2);

// Who looks, in squares (the middle of their square), and how far they see in the dark, in feet.
struct SightViewer {
    double x = 0, y = 0;
    int darkvision = 0;
};
// A light at a point, in squares, with its bright and dim radii in feet.
struct SightLight {
    double x = 0, y = 0;
    int bright = 0, dim = 0;
};

// Light levels and what's seen, per square of the area (cols x rows from c0, r0), row by row.
enum SightLevel : std::uint8_t { kDark = 0, kDim = 1, kBright = 2 };
enum SeenLevel : std::uint8_t { kUnseen = 0, kSeenDarkvision = 1, kSeenDim = 2, kSeenBright = 3 };
struct SightGrid {
    int c0 = 0, r0 = 0, cols = 0, rows = 0;
    std::vector<std::uint8_t> light; // SightLevel
    std::vector<std::uint8_t> seen;  // SeenLevel: the best any viewer gets
    std::uint8_t lightAt(int col, int row) const { return at(light, col, row, kDark); }
    std::uint8_t seenAt(int col, int row) const { return at(seen, col, row, kUnseen); }

private:
    std::uint8_t at(const std::vector<std::uint8_t>& v, int col, int row, std::uint8_t outside) const {
        if (col < c0 || row < r0 || col >= c0 + cols || row >= r0 + rows) return outside;
        return v[static_cast<std::size_t>(row - r0) * static_cast<std::size_t>(cols) +
                 static_cast<std::size_t>(col - c0)];
    }
};
// The light in each square (the map's ambient light, its lit lights and `carried` ones, each stopped by walls) and
// what the viewers see of it: a square in sight in bright or dim light; in the dark, only within darkvision (grey).
// A viewer always sees their own square.
SightGrid computeSight(const BattleMap& map, int c0, int r0, int c1, int r1, const std::vector<SightViewer>& viewers,
                       const std::vector<SightLight>& carried);

// Adds what's seen in `g` to the map's explored cells (#504); true when something was new.
bool addExplored(BattleMap& map, const SightGrid& g);
// The seen levels as one digit per cell, row by row ("0" unseen ... "3" bright), for the pages.
std::string seenDigits(const SightGrid& g);

// The farthest a creature sees in the dark, in feet, from its senses ("Darkvision 60 ft.", "darkvision 120 ft.,
// passive Perception 10"; truesight and blindsight count too).
int darkvisionFeet(const std::string& senses);

} // namespace dnd
