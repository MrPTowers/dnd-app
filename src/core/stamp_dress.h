#pragma once

// How a stamp looks in one of a city map's looks (#264): its weather, and its light at night.

#include "core/stamp_model.h"

namespace dnd::stamps {

struct Dress {
    Weather weather = Weather::Plain;
    bool night = false; // what shines is lit
    Model::Finish::Light light = Model::Finish::Light::No;
    float windows = 0.72f;     // the share that's lit
    std::uint32_t lantern = 0; // at its doors, 0 for none
    bool bare = false;         // without the shade at its foot (#547)
    std::uint32_t ground = 0;  // what it stands on, 0 if that isn't known (#548)
};

} // namespace dnd::stamps
