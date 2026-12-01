#pragma once

#include "core/rng.h"

#include <optional>
#include <string>

namespace dnd {

// Evaluates dice expressions as used by 5etools, e.g. "3d6", "6d6*100", "1d4-1", "2".
// Supports NdM, integer constants, '*', '+' and '-' (multiplication binds tighter).
// Returns std::nullopt for malformed expressions.
std::optional<int> rollDice(const std::string& expression, Rng& rng);

} // namespace dnd
