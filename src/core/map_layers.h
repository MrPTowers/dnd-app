#pragma once

// What of a map is hidden or locked while it's being made (#546). Publishing draws everything.

#include "core/map_stamps.h"
#include "core/world_paint.h"

#include <array>
#include <cstdint>

namespace dnd {

enum class MapLayer { Border, Labels, Stamps, Paths, Regions, Terrain, Land }; // from the top
inline constexpr int kMapLayers = 7;
struct MapLayerInfo {
    const char *key, *name;
};
const MapLayerInfo& mapLayer(MapLayer layer);

// A switch for each layer, and for each of the numbers that stamps have.
struct LayerSet {
    std::uint32_t layers = 0, numbers = 0; // bits
    bool has(MapLayer l) const { return (layers >> static_cast<int>(l) & 1) != 0; }
    bool has(int number) const { return (numbers >> number & 1) != 0; }
    void flip(MapLayer l) { layers ^= 1u << static_cast<int>(l); }
    void flip(int number) { numbers ^= 1u << number; }
    bool any() const { return layers != 0 || numbers != 0; }
    bool operator==(const LayerSet& o) const { return layers == o.layers && numbers == o.numbers; }
};

struct LayerView {
    LayerSet hidden, locked;

    bool shows(MapLayer l) const { return !hidden.has(l); }
    bool shows(const MapStamp& s) const { return shows(MapLayer::Stamps) && !hidden.has(s.layer); }
    // Nothing changes on what's locked, or on what can't be seen.
    bool free(MapLayer l) const { return shows(l) && !locked.has(l); }
    bool free(const MapStamp& s) const { return shows(s) && !locked.has(MapLayer::Stamps) && !locked.has(s.layer); }
    // Of what the painter draws: land, terrain, paths and regions.
    bool hidesPaint() const;
};

// The map as the painter shows it.
WorldPaint shownPaint(const WorldPaint& map, const LayerView& view);

// How many stamps have each number, from 1; [0] stays 0.
std::array<int, kHighestLayer + 1> stampNumbers(const std::vector<MapStamp>& stamps);

} // namespace dnd
