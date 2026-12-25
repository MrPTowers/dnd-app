#pragma once

// The map maker's stamps (#261): what there is to choose from, and how to draw each one.

#include "core/stamp_model.h"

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

    Model::Picture draw(float scale, bool parchment, std::uint32_t color, int variant) const;
};

const std::vector<Stamp>& places();
const std::vector<Stamp>& seaThings();
const std::vector<Stamp>& nature();
const std::vector<Stamp>& decoration();
const std::vector<Stamp>& pieces(); // small and simple, to build larger things from

} // namespace dnd::stamps
