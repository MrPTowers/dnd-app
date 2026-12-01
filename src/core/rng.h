#pragma once

#include <cstdint>
#include <random>

namespace dnd {

// Thin wrapper over a Mersenne Twister so every generator shares one engine
// and tests can inject a fixed seed for deterministic results.
class Rng {
public:
    Rng() : engine_(std::random_device{}()) {}
    explicit Rng(std::uint32_t seed) : engine_(seed) {}

    // Uniform integer in [lo, hi] (inclusive).
    int uniform(int lo, int hi) {
        std::uniform_int_distribution<int> dist(lo, hi);
        return dist(engine_);
    }

    // Roll a single die with the given number of sides.
    int die(int sides) { return uniform(1, sides); }

    std::mt19937& engine() { return engine_; }

private:
    std::mt19937 engine_;
};

} // namespace dnd
