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
    void (*build)(Model&, std::uint32_t color, int variant) = nullptr;
    Model::Finish finish; // for its foot and its shade on the ground
};

const std::vector<Stamp>& places();

} // namespace dnd::stamps
