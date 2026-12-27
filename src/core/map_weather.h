#pragma once

// The looks of a city map (#264): the same map in winter, in autumn or in the rain, and at night. The ground and the
// stamps are drawn for the season; rain and the night come over the finished picture, with the light of the windows and
// lamps as a layer of its own.

#include <cstdint>
#include <vector>

namespace dnd {

enum class Weather { Plain, Winter, Autumn, Rain };

// `rgba` is the finished picture without its names and numbers. `light` is the same size or empty: how brightly a spot
// shines (red) and how much light falls there straight from a window or a lamp (green).
// `unit`: pixels for one unit of a building's drawing, 1.5 feet.
void weatherOver(std::vector<std::uint8_t>& rgba, const std::vector<std::uint8_t>& light, int width, int height,
                 double unit, Weather weather, bool night, bool parchment, bool above);

} // namespace dnd
