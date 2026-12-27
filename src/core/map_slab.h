#pragma once

// A generated map as TaleSpire slabs (#511): floors, walls, doors and furniture built from TaleSpire's own pieces,
// split into parts that fit one paste.

#include "core/map_generator.h"
#include "core/talespire.h"

#include <string>
#include <vector>

namespace dnd {

// A TaleSpire tile or prop (map_slab_pieces.inc, from TaleSpire's own index).
struct SlabAsset {
    const char* key;   // the app's name for it: "dungeon_floor1"
    const char* id;    // TaleSpire's
    double sx, sy, sz; // its size in squares, y up
    // TaleSpire places a tile by the lowest corner of its box, a prop by its pivot: the middle of its base from there.
    bool prop;
    double ox, oy, oz;
};
const std::vector<SlabAsset>& slabAssets();
int slabAsset(const std::string& key); // its index, or -1

struct SlabPlacement {
    int asset = 0;
    double x = 0, y = 0, z = 0; // the lowest corner of its box once turned; z runs up the map
    int rot = 0;                // 15 degree steps clockwise from above, 0-23
};

inline constexpr std::size_t kSlabMaxBytes = 30720; // TaleSpire's limit for one paste, before base64

// The slab's data (format 2, before compression), moved so its lowest corner is at 0.
std::string slabBytes(const std::vector<SlabPlacement>& pieces);
// What TaleSpire pastes: the data gzipped, in base64. `packed`: how many bytes count towards the limit.
std::string slabCode(const std::vector<SlabPlacement>& pieces, std::size_t* packed = nullptr);

struct MapSlabPart {
    int column = 0, row = 0;        // in the grid of parts, from the top left
    int x = 0, y = 0, w = 0, h = 0; // the squares of the map it covers (walls can stand one outside it: -1)
    std::vector<SlabPlacement> pieces;
    std::string code;
};
struct MapSlab {
    int columns = 0, rows = 0;
    std::vector<MapSlabPart> parts;   // row by row; empty ones left out
    std::vector<std::string> skipped; // furniture with no piece like it: "Bathtub x2"
    std::vector<std::string> secrets; // secret doors, built as wall: "Between room 3 and room 4 (12 across, 7 down)"
};
// `limit`: the most bytes in a part (smaller in tests).
MapSlab buildMapSlab(const GeneratedMap& map, std::size_t limit = kSlabMaxBytes);
// Its entry for the Slab library, named after the map: the code or the numbered parts with where each goes, what was
// left out and the secret doors.
Slab mapSlabEntry(const MapSlab& slab, const std::string& mapName, MapType type);

} // namespace dnd
