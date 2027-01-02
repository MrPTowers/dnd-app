#pragma once

// The map maker's stamps (#261): what there is to choose from, and how to draw each one.

#include "core/stamp_dress.h"

#include <string>
#include <vector>

namespace dnd::stamps {

struct Stamp {
    std::string id;      // in map files: never changes
    std::string name;    // in the list
    int variants = 1;    // different drawings of the same thing
    std::uint32_t color; // its main color to begin with
    // One of these two: a model, or something drawn flat.
    void (*build)(Model&, std::uint32_t color, int variant) = nullptr;
    Model::Finish finish; // a model's foot and its shade on the ground
    Model::Picture (*paint)(float scale, bool parchment, std::uint32_t color, int variant) = nullptr;
    // Or one whose bare spots show the ground it stands on (#548).
    Model::Picture (*onGround)(float scale, bool parchment, std::uint32_t color, int variant,
                               std::uint32_t ground) = nullptr;
    // Or one that takes the weather, and shines at night (#548).
    Model::Picture (*dressed)(float scale, bool parchment, std::uint32_t color, int variant,
                              const Dress& dress) = nullptr;

    // Only models can be seen from above or turned; `turn` is around the upright, in radians (#263).
    Model::Picture draw(float scale, bool parchment, std::uint32_t color, int variant, bool above = false,
                        float turn = 0, const Dress& dress = {}) const;
    Model::Box bounds(int variant, bool above, float turn) const; // a model's picture
    Model::Box plan(int variant) const;                           // the ground a model stands on
};

const std::vector<Stamp>& places();
const std::vector<Stamp>& seaThings();
const std::vector<Stamp>& nature();
const std::vector<Stamp>& decoration();
const std::vector<Stamp>& pieces(); // small and simple, to build larger things from

} // namespace dnd::stamps
