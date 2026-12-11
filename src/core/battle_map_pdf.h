#pragma once

// A battle map printed at 1-inch squares (#336): tiled across Letter or A4 pages that are cut on the crop marks
// and taped together, with the grid lines, a label on each page (A1, A2, ... rows by letter, columns by number)
// and an assembly sheet first that shows how the pages fit. Tokens and fog aren't printed.

#include "core/battle_map.h"

#include <string>

namespace dnd {

struct MapPrintOptions {
    bool a4 = false;       // else US Letter
    double margin = 0.5;   // inches kept clear at each page edge (0.25 to 1)
    bool cropMarks = true; // short lines in the margin where to cut
};

// How the map falls on the pages. Each page holds whole squares, so cuts fall on grid lines.
struct MapPrintLayout {
    int cols = 0, rows = 0;             // pages across and down
    int tileCols = 0, tileRows = 0;     // squares on each page
    double mapWidth = 0, mapHeight = 0; // the map, in inches (= squares)
    double startX = 0, startY = 0;      // where the first page starts, in inches from the map's corner (<= 0)
    int pages() const { return cols * rows; }
};
MapPrintLayout mapPrintLayout(int imageWidth, int imageHeight, const BattleMap& map, const MapPrintOptions& options);

// A page's label: row letters (A..Z, AA...) and the column number, "B3".
std::string mapPageLabel(int row, int col);

// The PDF. `rgba` is the map picture (4 bytes a pixel, imageWidth x imageHeight); it's scaled down to at most
// 150 pixels an inch. Empty if the picture or the grid doesn't make sense.
std::string battleMapPdf(const BattleMap& map, int imageWidth, int imageHeight, const std::string& rgba,
                         const MapPrintOptions& options);

} // namespace dnd
