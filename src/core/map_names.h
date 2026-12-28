#pragma once

// The names and numbers of a city map's buildings (#263): written by them, listed in a box on the picture, and what of
// it players don't get to see. The box is a stamp too, so it's moved and resized like one.

#include "core/map_labels.h"
#include "core/map_stamps.h"
#include "core/world_paint.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

inline constexpr const char* kNumberList = "numberlist"; // the box's stamp id; variant 0 has a panel, 1 only text
inline constexpr int kMostColumns = 4;
inline bool isNumberList(const MapStamp& s) { return s.id == kNumberList; }

std::string buildingName(const MapStamp& s); // its own, or what kind of building it is
// The numbered ones, in the order of their numbers.
std::vector<std::size_t> numbered(const std::vector<MapStamp>& all);
void giveNumber(std::vector<MapStamp>& all, std::size_t which, const WorldPaint& map); // the next one
// Numbers from 1 without gaps, those hidden from players last; and every list as large as what it lists, growing
// away from the corner of the map it's nearest to. To be called after every change.
void tidyNumbers(std::vector<MapStamp>& all, const WorldPaint& map);
// That corner of the list.
std::pair<double, double> listCorner(const MapStamp& list, const WorldPaint& map);
void moveNumber(std::vector<MapStamp>& all, int from, int to, const WorldPaint& map); // another place in the order

// The list for a map of that size, in its upper right corner.
MapStamp newNumberList(const std::vector<MapStamp>& all, const WorldPaint& map);

// What's written by a building and on it. `townUnit`: of the map (world_map_file.h).
std::vector<Letter> nameLetters(const MapStamp& s, double townUnit, PaintLook look);
double numberDisc(double townUnit); // half as wide as a number's disc on the picture
std::vector<Letter> listLetters(const MapStamp& list, const std::vector<MapStamp>& all, PaintLook look);

bool anyHidden(const std::vector<MapStamp>& all);
std::vector<MapStamp> forPlayers(std::vector<MapStamp> all,
                                 const WorldPaint& map); // without the hidden names and numbers

// The places that they make on the published map: the numbered ones, those with a name and a note, and those
// with a battle map, which players don't get to see in the note.
std::vector<MapPlace> buildingPlaces(const std::vector<MapStamp>& all);

} // namespace dnd
