#pragma once

// The map maker (#260): a painted world map kept as data (where land is, and how much of each terrain covers it) and
// drawn from that in one of two looks. Everything is worked out from the data and the seed, so any piece of the
// picture can be drawn by itself and matches the rest.

#include "core/map_paths.h"
#include "core/map_weather.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dnd {

// New ones go at the end: a terrain's place decides its patterns, so moving one would redraw everybody's maps.
enum class Ground {
    Grass,
    Forest,
    Jungle,
    Savanna,
    Farmland,
    Swamp,
    Hills,
    Rock,
    Desert,
    Badlands,
    Tundra,
    Snow,
    Ice,
    Ashen,
    Wasteland,
    PineForest,
    MixedWoods,
    SnowyMountains,
    SnowyForest,
    AutumnForest,
    FlowerMeadow,
    Beach,
    Mangrove,
    SaltFlats,
    Steppe,
    EnchantedForest,
    DeadForest,
    GiantMushrooms,
    CrystalFields,
    OpenSea,
    Shallows,
    DeepOcean,
    CoralReef,
    KelpForest,
    RockyShoals,
    PackIce,
    CursedSea,
    GlowingSea,
    BoilingSea,
    Cobbles, // for city maps (#263)
    BeatenEarth,
    Gardens,
    LavaField, // the volcanic lands, with Ashen
    MoltenLava,
    BurntForest,
    SulfurSprings,
    OliveGrass, // muted, with nothing on them (#551)
    DarkMoss,
    JungleFloor,
    PaleSand,
    CopperSand,
    DryOchre,
    BlackRock,
    GraySea
};
inline constexpr int kGroundCount = 54;
inline constexpr double kLeastTownUnit = 0.3, kMostTownUnit = 12; // of a city map
struct GroundInfo {
    const char* key; // in the file
    const char* name;
    bool sea = false; // shows only on the sea; the others show only on land
};
const GroundInfo& groundInfo(Ground ground);

enum class PaintLook { Painted, Ink };
enum class CoastStyle { Glow, Ripples, Plain, Lines };

inline constexpr int kPaintCell = 4; // the data has one value for each 4 x 4 pixels

struct PaintRect {
    int x = 0, y = 0, w = 0, h = 0; // in pixels
    bool empty() const { return w <= 0 || h <= 0; }
    PaintRect joined(const PaintRect& o) const;
};

struct WorldPaint {
    int width = 0, height = 0; // of the picture, in pixels
    std::uint32_t seed = 1;
    PaintLook look = PaintLook::Painted;
    CoastStyle coast = CoastStyle::Glow;
    double rough = 0.5;  // the coast: 0 as drawn, 1 ragged
    double blend = 0.75; // how far terrains fade into each other: 0 sharp borders, 1 widest

    int cols = 0, rows = 0;
    std::vector<std::uint8_t> land; // 128 and over is land
    std::array<std::vector<std::uint8_t>, kGroundCount>
        covers; // empty until it's painted; bare land is grass, bare water open sea
    // How far terrains lie over each other see-through instead of each having its own patches (#550): where a brush
    // with less than full opacity went. Empty until then.
    std::vector<std::uint8_t> sheer;
    std::vector<MapPath> paths; // (#262)
    std::vector<MapRegion> regions;

    // A city map (#263): how many pixels one unit of a building's drawing is, 1.5 feet; 0 on a world map.
    double townUnit = 0;
    bool above = false;               // its buildings and walls are seen from straight above
    Weather weather = Weather::Plain; // drawn for this season; not kept in the file (#264)
};
// All sea. Sizes are kept between 64 and 8192 pixels.
WorldPaint newWorldPaint(int width, int height, std::uint32_t seed);
// Its layers by number: -1 the land, then a cover for each terrain, and last `sheer`.
inline constexpr int kSheerLayer = kGroundCount;
std::vector<std::uint8_t>& paintLayer(WorldPaint& map, int layer);
const std::vector<std::uint8_t>& paintLayer(const WorldPaint& map, int layer);

struct PaintBrush {
    double radius = 60;  // in pixels
    double softness = 1; // 0 a hard edge, 1 fades from the middle
    double strength = 1; // how much of the terrain one dab lays
    double opacity = 1;  // the most it ever covers what's below, however many dabs
    bool vary = false;   // mixes in the terrains that go with it (forest with clearings and hills)
};
// Each returns the part of the picture that has to be drawn again.
PaintRect paintLand(WorldPaint& map, double x, double y, double radius, bool sea = false);
PaintRect fillLand(WorldPaint& map, const std::vector<std::pair<double, double>>& outline, bool sea = false);
// Leaves land terrains alone when it paints a sea terrain, and the other way round.
PaintRect paintGround(WorldPaint& map, double x, double y, Ground ground, const PaintBrush& brush);

// What to draw again after paths or regions became others.
std::vector<PaintRect> pathsRedraw(const WorldPaint& map, const std::vector<MapPath>& was,
                                   const std::vector<MapRegion>& regionsWere);
// The nearest place a little out at sea, by the coast as it's drawn, within `reach` pixels; the place itself when it's
// out there already.
std::optional<std::pair<double, double>> seaNear(const WorldPaint& map, double x, double y, double reach);

// What shows at a place.
Ground groundAt(const WorldPaint& map, double x, double y);
// The color the painted land has around there, 0 on the sea (#548).
std::uint32_t landColor(const WorldPaint& map, double x, double y);
// A small picture of a terrain by itself, for a list of them. RGBA.
std::vector<std::uint8_t> groundSample(Ground ground, PaintLook look, int width, int height, bool above = false);

// One stroke's undo: only the blocks of data it changed are kept.
class PaintUndo {
public:
    // Before the first dab of a stroke, and after its last. `end` is false when nothing changed.
    void begin(const WorldPaint& map);
    bool end(const WorldPaint& map);
    PaintRect undo(WorldPaint& map);
    PaintRect redo(WorldPaint& map);
    bool canUndo() const { return !done_.empty(); }
    bool canRedo() const { return !undone_.empty(); }
    std::size_t bytes() const { return bytes_; }
    static constexpr std::size_t kMaxBytes = 128u << 20; // the oldest strokes go past this

private:
    struct Block {
        int layer = 0, col = 0, row = 0; // layer -1: land
        std::vector<std::uint8_t> before, after;
    };
    using Stroke = std::vector<Block>;
    static PaintRect apply(WorldPaint& map, const Stroke& stroke, bool after);
    static std::size_t sizeOf(const Stroke& stroke);
    WorldPaint start_;
    std::vector<Stroke> done_, undone_;
    std::size_t bytes_ = 0;
};

// A piece of the picture, RGBA. `threads`: 0 for one a core.
std::vector<std::uint8_t> drawWorldPaint(const WorldPaint& map, PaintRect piece, int threads = 0);

} // namespace dnd
