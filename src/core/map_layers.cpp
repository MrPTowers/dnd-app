#include "core/map_layers.h"

#include <algorithm>

namespace dnd {

const MapLayerInfo& mapLayer(MapLayer layer) {
    static const std::array<MapLayerInfo, kMapLayers> all = {{{"border", "Border"},
                                                              {"labels", "Labels"},
                                                              {"stamps", "Stamps"},
                                                              {"paths", "Paths"},
                                                              {"regions", "Regions"},
                                                              {"terrain", "Terrain"},
                                                              {"land", "Land"}}};
    return all[static_cast<std::size_t>(layer)];
}

bool LayerView::hidesPaint() const {
    return !shows(MapLayer::Paths) || !shows(MapLayer::Regions) || !shows(MapLayer::Terrain) || !shows(MapLayer::Land);
}

WorldPaint shownPaint(const WorldPaint& map, const LayerView& view) {
    WorldPaint out = map;
    if (!view.shows(MapLayer::Land)) std::fill(out.land.begin(), out.land.end(), std::uint8_t{0});
    if (!view.shows(MapLayer::Terrain))
        for (int layer = 0; layer <= kSheerLayer; ++layer) paintLayer(out, layer).clear();
    if (!view.shows(MapLayer::Paths)) out.paths.clear();
    if (!view.shows(MapLayer::Regions)) out.regions.clear();
    return out;
}

std::array<int, kHighestLayer + 1> stampNumbers(const std::vector<MapStamp>& stamps) {
    std::array<int, kHighestLayer + 1> out{};
    for (const MapStamp& s : stamps) ++out[static_cast<std::size_t>(std::clamp(s.layer, kLowestLayer, kHighestLayer))];
    return out;
}

} // namespace dnd
