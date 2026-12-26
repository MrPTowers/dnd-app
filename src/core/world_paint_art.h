#pragma once

// How a terrain is drawn, for the terrains from the first after `MixedWoods` on: each describes itself in one `Art`,
// in the file with its group. The seventeen before them are drawn by `Piece` itself.

#include "core/world_paint_piece.h"

namespace dnd::paint {

struct Art {
    // Painted. The color of its ground or water at a pixel.
    Rgb (*ground)(const Spot&) = nullptr;
    // How it gives way at a border: gets its smooth amount there and the weight it would have, returns the weight to
    // use. The highest weights at a place are what shows.
    float (*border)(const Piece&, float amount, float w, float x, float y) = nullptr;
    // A little picture standing on (k.x, k.y), and how far apart those are and how many of the spots have one.
    void (*mark)(const Piece&, Canvas&, const Piece::Mark&) = nullptr;
    std::pair<float, float> spacing{0.0f, 0.0f};

    // On parchment: its tint, a texture (0..1 ink) and pen drawings.
    std::uint32_t tint = 0;
    float (*texture)(std::uint32_t seed, float x, float y) = nullptr;
    void (*ink)(const Piece&, Canvas&, const Piece::Mark&) = nullptr;
    std::pair<float, float> inkSpacing{0.0f, 0.0f};

    float room = 14;     // pixels its pictures stay away from the coast
    bool glades = false; // a wood, with openings here and there
    bool beach = true;   // land: the coast's thin beach shows on it
};
// The border of the sea's terrains. Against the open sea they win: the water itself changes there, by `Spot::sea`, in
// their ground's color. Against each other they share as usual.
float seaBorder(const Piece& p, float amount, float w, float x, float y);

// Deep water with long swells in it, one side of each in the light, and a wave on it: a long back rising to a crest.
Rgb swellWater(const Spot& s, std::uint32_t dark, std::uint32_t light);
struct WaveColors {
    std::uint32_t trough, back, crest;
};
void swellWave(const Piece& p, Canvas& c, const WaveColors& colors, float x, float y, float length, float high,
               float strong, std::uint32_t h);

extern const Art kSnowyMountains;
extern const Art kSnowyForest;
extern const Art kAutumnForest;
extern const Art kFlowerMeadow;
extern const Art kBeach;
extern const Art kMangrove;
extern const Art kSaltFlats;
extern const Art kSteppe;
extern const Art kEnchantedForest;
extern const Art kDeadForest;
extern const Art kGiantMushrooms;
extern const Art kCrystalFields;
extern const Art kShallows;
extern const Art kDeepOcean;
extern const Art kCoralReef;
extern const Art kKelpForest;
extern const Art kRockyShoals;
extern const Art kPackIce;
extern const Art kCursedSea;
extern const Art kGlowingSea;
extern const Art kBoilingSea;
extern const Art kCobbles;
extern const Art kBeatenEarth;
extern const Art kGardens;

// Nothing for the first seventeen terrains and for the open sea.
const Art* artOf(Ground ground);

} // namespace dnd::paint
